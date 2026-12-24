// The audio port, packet by packet: port_check IVX-AUDIOD-FIXTURE IVX-AUDIOD
#include "Fixture.h"
#include "Port.h"
#include <QCoreApplication>
#include <cstdio>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    CHECK(argc == 3);
    const QString root = qEnvironmentVariable("RUN");
    CHECK(installAudio(root));

    // ---- Who a unit is, and what is installed.
    {
        using ivx::audio::Caller;
        const QSet<QString> plugins{"web-radio", "system-ui"};
        const auto who = [&](const char* unit) { return ivx::audio::callerOf(unit, plugins); };
        CHECK(who("ivx-system-ui.service") == (Caller{"system-ui", true}));
        CHECK(who("nina-plugin@web-radio.service") == (Caller{"web-radio", false}));
        CHECK(who("nina-plugin@system-ui.service") == (Caller{"system-ui", false}));  // a name gives no rights
        CHECK(who("nina-car-core.service") == (Caller{"Nina", false}));
        for (const char* unit : {"nina-car-core@1.service", "nina-plugin@Nina.service", "", "mpd.service", "nina-plugin@other.service", "nina-plugin@.service",
                                 "nina-plugin@web-radio.service.d", "xnina-plugin@web-radio.service",
                                 "ivx-system-ui.service\n", "ivx-system-ui@1.service"})
            CHECK(!who(unit));
        // The second root: a plugin of its own, and one whose name is the image's.
        const QByteArray asks = "\ntargets: [ivx]\nneeds: [audio-focus/1]\n"
                                "system: {services: [{name: mpd, provided_by: image, audio: {role: Music}}]}\n";
        CHECK(write(root + "/installed/added/plugin.yaml", "name: added" + asks));
        CHECK(write(root + "/installed/silent/plugin.yaml", "name: silent" + asks));
        const auto installed = ivx::audio::readInstalled({root + "/plugins", root + "/installed"}, root + "/services");
        CHECK(installed.config.validate().empty());
        CHECK(installed.plugins == QSet<QString>({"web-radio", "jukebox", "talker", "films", "headless", "added"}));
        CHECK(installed.config.services.size() == 4);
        CHECK(installed.config.services.at("nina").clients == std::set<std::string>({"Nina"}));
        CHECK(installed.config.services.at("mpd").clients == std::set<std::string>({"web-radio", "jukebox", "added"}));
        CHECK(installed.problems.size() == 5);  // mimic, that would be Nina, odd's role, twin's unit, wrong's role, silent's name
        CHECK(installed.problems.last() == QString("plugin silent: ") + ivx::Shadowed);
    }
    std::puts("PASS a caller is its unit; the installed plugins and the table decide who may ask");

    // ---- The product: this process is no known unit, whatever it says.
    {
        Service real(argv[2], root);
        real.launch();
        CHECK(QTest::qWaitFor([&] { return QFile::exists(real.socket); }, 10000));
        for (const char* claim : {"web-radio", ""}) {
            Client c(real.socket, claim);
            const auto first = c.next();
            CHECK(first["event"] == "Refused" && first["reason"] == "UnknownApp");
            CHECK(c.next().contains("closed"));
        }
        real.process->terminate();
        CHECK(real.process->waitForFinished(5000) && real.process->exitCode() == 0);
        CHECK(!QFile::exists(real.socket));
    }
    std::puts("PASS ivx-audiod refuses a caller by its unit, a claimed name changes nothing; it stops cleanly");

    // ---- The fixture never serves the product's socket.
    {
        QProcess p;
        p.start(argv[1], {"--socket", "/run/ivx/audio.sock"});
        CHECK(p.waitForFinished(5000) && p.exitCode() == 2);
    }

    Service service(argv[1], root);
    CHECK(service.start());
    CHECK(QTest::qWaitFor([&] { return service.errors.count("not used:") == 4; }, 3000));
    service.tell("play mpd.service");
    CHECK(service.heard("mpd.service", 0));  // nobody has asked for it

    // ---- Registration, request, grant.
    auto radio = std::make_unique<Client>(service.socket, "web-radio");
    const auto hello = radio->next();
    CHECK(hello["event"] == "Hello" && hello["version"] == 1 && hello["client"] == "web-radio");
    CHECK(hello["epoch"].toString().toULongLong() != 0);
    CHECK(radio->reason({{"op", "RequestFocus"}, {"stream", "mpd"}, {"mode", "GAIN"}}) == "UnknownStream");
    CHECK(radio->reason({{"op", "RegisterStream"}, {"stream", "speech"}}) == "UnknownStream");  // not in its manifest
    CHECK(radio->reason({{"op", "RegisterStream"}, {"stream", "nothing"}}) == "UnknownStream");
    CHECK(radio->ask({{"op", "RegisterStream"}, {"stream", "mpd"}})["role"] == "Music");
    CHECK(radio->ask({{"op", "RegisterStream"}, {"stream", "mpd"}})["role"] == "Music");  // said twice: the same
    const QJsonObject gain{{"op", "RequestFocus"}, {"stream", "mpd"}, {"mode", "GAIN"}};
    auto reply = radio->ask(gain);
    CHECK(radio->events.empty());  // the answer comes before what it causes
    CHECK(reply["reason"] == "None" && reply["state"] == "Pending" && !reply.contains("token"));
    auto lease = reply["lease"];
    CHECK(radio->told("Pending", "None", "None") && radio->told("Active", "Granted", "None"));
    CHECK(service.heard("mpd.service", 1));
    CHECK(radio->reason({{"op", "RenewFocus"}, {"lease", lease}}) == "None");
    CHECK(radio->reason({{"op", "RenewFocus"}, {"lease", 12345}}) == "UnknownLease");
    std::puts("PASS register, request, granted by an event after the answer, renewed; the sound is heard");

    // ---- Ducked, paused, resumed, stopped by the person, taken over.
    service.tell("prompt");
    CHECK(radio->told("Active", "LossTransientCanDuck", "None") && service.heard("mpd.service", 0.25));
    service.tell("end");
    CHECK(radio->told("Active", "Restored", "None", true) && service.heard("mpd.service", 1));
    service.tell("call");
    CHECK(radio->told("Suspended", "LossTransient", "None") && service.heard("mpd.service", 0));  // it did not pause
    service.tell("end");
    CHECK(radio->told("Pending", "None", "None") && radio->told("Active", "Restored", "None", true));
    service.tell("call");
    CHECK(radio->told("Suspended", "LossTransient", "None"));
    CHECK(radio->reason({{"op", "ReportPlaybackIntent"}, {"stream", "mpd"}, {"intent", "Paused"}}) == "None");
    service.tell("end");
    CHECK(radio->told("Pending", "None", "None") && radio->told("Active", "Restored", "None", false));
    CHECK(radio->reason({{"op", "ReportPlaybackIntent"}, {"stream", "mpd"}, {"intent", "Stopped"}}) == "None");
    CHECK(radio->reason({{"op", "ReleaseFocus"}, {"lease", lease}}) == "None" && radio->told("Released", "None", "Released"));
    CHECK(radio->reason({{"op", "ReleaseFocus"}, {"lease", lease}}) == "None" && radio->quiet());
    CHECK(service.heard("mpd.service", 0));
    CHECK(radio->reason({{"op", "ReportPlaybackIntent"}, {"stream", "mpd"}, {"intent", "Playing"}}) == "None");
    lease = radio->ask(gain)["lease"];
    CHECK(radio->told("Pending", "None", "None") && radio->told("Active", "Granted", "None"));
    std::puts("PASS ducked, paused, resumed as the person's intent says, released twice");

    // ---- Two clients at once, each with its own.
    {
        service.tell("play speech.service");
        Client talker(service.socket, "talker"), jukebox(service.socket, "jukebox");
        CHECK(talker.next()["client"] == "talker" && jukebox.next()["client"] == "jukebox");
        CHECK(jukebox.reason({{"op", "RegisterStream"}, {"stream", "mpd"}}) == "InUse");
        CHECK(jukebox.reason(gain) == "UnknownStream");
        CHECK(jukebox.reason({{"op", "ReleaseFocus"}, {"lease", lease}}) == "UnknownLease");  // another's
        CHECK(jukebox.reason({{"op", "AudioControlIntent"}, {"gain", 1.0},
                              {"binding", QJsonObject{{"id", "systemui.master"}, {"revision", 1}}}}) == "Denied");
        CHECK(jukebox.reason({{"op", "ActivityContextChanged"}, {"activity", "x"}}) == "Denied");
        const auto nothing = jukebox.ask({{"op", "GetSnapshot"}});
        CHECK(nothing["streams"].toArray().isEmpty() && nothing["leases"].toArray().isEmpty() && !nothing.contains("snapshot"));
        CHECK(talker.ask({{"op", "RegisterStream"}, {"stream", "speech"}})["role"] == "Navigation");
        CHECK(talker.ask({{"op", "RequestFocus"}, {"stream", "speech"}, {"mode", "GAIN_TRANSIENT_MAY_DUCK"},
                          {"durationMs", 5000}})["state"] == "Pending");
        CHECK(talker.told("Pending", "None", "None") && talker.told("Active", "Granted", "None"));
        CHECK(radio->told("Active", "LossTransientCanDuck", "None") && jukebox.quiet());
        CHECK(service.heard("mpd.service", 0.25) && service.heard("speech.service", 1));
        const auto own = radio->ask({{"op", "GetSnapshot"}});
        CHECK(own["streams"].toArray().size() == 1 && own["leases"].toArray().size() == 1);
        CHECK(own["leases"].toArray()[0].toObject()["lease"] == lease);
        // It dies while it speaks: its lease ends, the radio is itself again.
        talker.close();
        CHECK(radio->told("Active", "Restored", "None", true));
        CHECK(service.heard("mpd.service", 1) && service.heard("speech.service", 0));
        // The radio dies: silence, and its service is free for the other plugin.
        radio->close();
        CHECK(service.heard("mpd.service", 0));
        CHECK(jukebox.reason({{"op", "RegisterStream"}, {"stream", "mpd"}}) == "None");
        CHECK(jukebox.ask(gain)["state"] == "Pending" && service.heard("mpd.service", 1));
    }
    CHECK(service.heard("mpd.service", 0));
    std::puts("PASS two clients: neither touches the other's; one that dies loses its leases and its service");

    // ---- Nina speaks over the radio, and only she does.
    {
        radio = std::make_unique<Client>(service.socket, "web-radio");
        CHECK(radio->next()["event"] == "Hello" && radio->ask({{"op", "RegisterStream"}, {"stream", "mpd"}})["role"] == "Music");
        CHECK(radio->ask(gain)["state"] == "Pending" && radio->told("Pending", "None", "None") && radio->told("Active", "Granted", "None"));
        Client mimic(service.socket, "mimic"), jukebox(service.socket, "jukebox"), nina(service.socket, "Nina");
        CHECK(mimic.next()["event"] == "Refused" && jukebox.next()["event"] == "Hello" && nina.next()["client"] == "Nina");
        CHECK(jukebox.reason({{"op", "RegisterStream"}, {"stream", "nina"}}) == "UnknownStream");
        CHECK(nina.reason({{"op", "RegisterStream"}, {"stream", "mpd"}}) == "UnknownStream");
        CHECK(nina.reason({{"op", "ActivityContextChanged"}, {"activity", "x"}}) == "Denied");
        service.tell("play nina-car-core.service");
        CHECK(service.heard("nina-car-core.service", 0));  // not before she asks
        CHECK(nina.ask({{"op", "RegisterStream"}, {"stream", "nina"}})["role"] == "Assistant");
        const auto turn = nina.ask({{"op", "RequestFocus"}, {"stream", "nina"}, {"mode", "GAIN_TRANSIENT_MAY_DUCK"}, {"durationMs", 15000}});
        CHECK(turn["state"] == "Pending" && nina.told("Pending", "None", "None") && nina.told("Active", "Granted", "None"));
        CHECK(radio->told("Active", "LossTransientCanDuck", "None"));
        CHECK(service.heard("mpd.service", 0.15) && service.heard("nina-car-core.service", 1));
        CHECK(nina.reason({{"op", "ReleaseFocus"}, {"lease", turn["lease"]}}) == "None");
        CHECK(radio->told("Active", "Restored", "None", true) && service.heard("mpd.service", 1));
        radio->close();
        CHECK(service.heard("mpd.service", 0));
    }
    std::puts("PASS Nina speaks over the radio, which goes down and comes back; no plugin has her voice");

    // ---- A client that starts again takes over from its own old connection.
    {
        Client old(service.socket, "web-radio");
        CHECK(old.next()["event"] == "Hello" && old.ask({{"op", "RegisterStream"}, {"stream", "mpd"}})["role"] == "Music");
        CHECK(old.ask(gain)["state"] == "Pending" && service.heard("mpd.service", 1));
        radio = std::make_unique<Client>(service.socket, "web-radio");
        CHECK(radio->next()["event"] == "Hello" && service.heard("mpd.service", 0));
        CHECK(old.told("Pending", "None", "None") && old.told("Active", "Granted", "None") && old.next().contains("closed"));
        CHECK(radio->ask({{"op", "RegisterStream"}, {"stream", "mpd"}})["role"] == "Music");
        CHECK(radio->ask(gain)["state"] == "Pending" && service.heard("mpd.service", 1));
        CHECK(radio->told("Pending", "None", "None") && radio->told("Active", "Granted", "None"));
        service.tell("take");
        CHECK(radio->told("Revoked", "Loss", "Preempted") && service.heard("mpd.service", 0));
        CHECK(radio->ask(gain)["state"] == "Pending" && service.heard("mpd.service", 1));
        CHECK(radio->told("Pending", "None", "None") && radio->told("Active", "Granted", "None"));
    }
    std::puts("PASS a restarted client takes over; another source takes the place of the radio, and the radio its");

    // ---- What a client can get wrong.
    {
        Client c(service.socket, "jukebox");
        CHECK(c.next()["event"] == "Hello");
        CHECK(c.reason({}) == "InvalidValue" && c.reason({{"op", 7}}) == "InvalidValue");
        CHECK(c.reason({{"op", "RenewFocus"}, {"lease", "x"}}) == "UnknownLease");
        CHECK(c.reason({{"op", "RenewFocus"}, {"lease", -1}}) == "UnknownLease");
        CHECK(radio->reason({{"op", "ReportPlaybackIntent"}, {"stream", "mpd"}, {"intent", "playing"}}) == "InvalidValue");
        CHECK(radio->reason({{"op", "RequestFocus"}, {"stream", "mpd"}, {"mode", "gain"}}) == "InvalidValue");
        for (const QJsonValue& ms : {QJsonValue(-1), QJsonValue(1e300), QJsonValue(20000), QJsonValue("5"), QJsonValue(1.5)})
            CHECK(radio->reason({{"op", "RequestFocus"}, {"stream", "mpd"}, {"mode", "GAIN_TRANSIENT"}, {"durationMs", ms}}) == "InvalidValue");
        c.raw("[1]");
        CHECK(c.next().contains("closed"));
        Client large(service.socket, "jukebox");
        CHECK(large.next()["event"] == "Hello");
        large.raw("{\"op\": \"" + QByteArray(5000, 'x') + "\"}");
        CHECK(large.next().contains("closed"));
        CHECK(QTest::qWaitFor([&] { return service.errors.contains("a packet too large"); }, 3000));
        CHECK(radio->quiet() && service.heard("mpd.service", 1));
    }
    {   // One that does not read is let go; the others and the sound go on.
        Client deaf(service.socket, "jukebox");
        CHECK(deaf.next()["event"] == "Hello");
        const int small = 4096;
        ::setsockopt(deaf.fd, SOL_SOCKET, SO_SNDBUF, &small, sizeof small);
        for (int i = 0; i < 5000 && !service.errors.contains("does not read"); ++i) {
            const QByteArray ask = "{\"op\": \"GetSnapshot\"}";
            (void)::send(deaf.fd, ask.constData(), size_t(ask.size()), MSG_NOSIGNAL | MSG_DONTWAIT);
            if (i % 20 == 0) QTest::qWait(1);
        }
        CHECK(QTest::qWaitFor([&] { return service.errors.contains("port.gone jukebox") &&
                                           service.errors.contains("does not read"); }, 3000));
        CHECK(radio->reason({{"op", "GetSnapshot"}}) == "None" && service.heard("mpd.service", 1));
    }
    std::puts("PASS wrong values are answered, wrong packets and a client that does not read are let go");
    return 0;
}
