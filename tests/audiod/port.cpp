// The audio port, packet by packet: port_check IVX-AUDIOD-FIXTURE IVX-AUDIOD
#include "Fixture.h"
#include "Port.h"
#include <QCoreApplication>
#include <QTemporaryDir>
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
        // The same as children of Theia's supervisor, by the user each runs as.
        CHECK(who("user:nina") == (Caller{"Nina", false}) && who("user:ivx-web-radio") == (Caller{"web-radio", false}));
        CHECK(who("user:ivx-system-ui") == (Caller{"system-ui", false}));
        for (const char* user : {"user:", "user:ivx-", "user:web-radio", "user:ivx-other", "user:ivx-web-radio.engine", "user:nina2", "user:root", "user:theia", "user:ivx-web-radio\n", "xuser:nina"})
            CHECK(!who(user));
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
        CHECK(installed.plugins == QSet<QString>({"web-radio", "jukebox", "talker", "films", "headless", "added", "projector", "dialer"}));
        CHECK(installed.config.services.size() == 7);  // projection's two roles are a part each, told apart by media.role
        CHECK(installed.config.services.at("phone").clients == std::set<std::string>({"dialer"}));  // a node's part, no socket
        for (const auto& [name, role, ours] : {std::tuple{"projection/Call", "Call", "call"}, {"projection/Music", "Music", "media"}}) {
            const auto& part = installed.config.services.at(name);
            CHECK(part.unit == "projection.service" && part.role == ours && part.mediaRole == role &&
                  part.clients == std::set<std::string>({"projector"}));
        }
        CHECK(!installed.config.services.count("projection"));
        CHECK(installed.config.services.at("nina").clients == std::set<std::string>({"Nina"}));
        CHECK(installed.config.services.at("mpd").clients == std::set<std::string>({"web-radio", "jukebox", "added"}));
        CHECK(installed.problems.size() == 5);  // mimic, that would be Nina, odd's role, twin's unit, wrong's role, silent's name
        CHECK(installed.problems.last() == QString("plugin silent: ") + ivx::Shadowed);
    }
    std::puts("PASS a caller is its unit; the installed plugins and the table decide who may ask");

    // ---- VAL-IT28 (wrong peer; malformed packets are "What a client can get wrong" below).
    // ---- The product: this process is no known unit, whatever it says.
    {
        Service real(argv[2], root);
        real.launch();
        CHECK(real.comes([&] { return QFile::exists(real.socket); }));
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
        CHECK(p.waitForFinished(StartLimit) && p.exitCode() == 2);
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
    CHECK(radio->ask({{"op", "RegisterStream"}, {"stream", "mpd"}, {"role", "Music"}})["role"] == "Music");  // its only role, named
    CHECK(radio->reason({{"op", "RegisterStream"}, {"stream", "mpd"}, {"role", "Call"}}) == "UnknownStream");
    {   // A part with several roles: the role is named, or there is no telling which.
        Client projector(service.socket, "projector");
        CHECK(projector.next()["event"] == "Hello");
        CHECK(projector.reason({{"op", "RegisterStream"}, {"stream", "projection"}}) == "UnknownStream");
        CHECK(projector.ask({{"op", "RegisterStream"}, {"stream", "projection"}, {"role", "Call"}})["role"] == "Call");
        CHECK(projector.reason({{"op", "RegisterStream"}, {"stream", "projection"}, {"role", "Alarm"}}) == "UnknownStream");
        CHECK(projector.ask({{"op", "RequestFocus"}, {"stream", "projection"}, {"role", "Call"}, {"mode", "GAIN"}})["state"] == "Pending");
    }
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

    // ---- Nina stops what plays (her sound_stop), and only she may: the radio is told LOSS for the person's intent.
    {
        radio = std::make_unique<Client>(service.socket, "web-radio");
        CHECK(radio->next()["event"] == "Hello" && radio->ask({{"op", "RegisterStream"}, {"stream", "mpd"}})["role"] == "Music");
        Client nina(service.socket, "Nina"), jukebox(service.socket, "jukebox");
        CHECK(nina.next()["client"] == "Nina" && jukebox.next()["event"] == "Hello");
        const QJsonObject end{{"op", "EndMedia"}};
        CHECK(nina.ask(end)["ended"] == 0);  // nothing plays
        CHECK(radio->ask(gain)["state"] == "Pending" && radio->told("Pending", "None", "None") && radio->told("Active", "Granted", "None"));
        CHECK(service.heard("mpd.service", 1));
        CHECK(jukebox.reason(end) == "Denied" && radio->reason(end) == "Denied" && service.heard("mpd.service", 1));
        const auto stop = nina.ask(end);
        CHECK(stop["reason"] == "None" && stop["ended"] == 1);
        CHECK(radio->told("Revoked", "Loss", "UserIntent") && service.heard("mpd.service", 0));
        CHECK(nina.ask(end)["ended"] == 0);
        radio->close();
    }
    std::puts("PASS Nina stops what plays and the radio is told so for good; a plugin may not ask it");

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

    {   // Who may hear the microphone, with --audio-capture. Without it nothing of this is known here.
        const auto said = [](Client& c, const QJsonObject& what) {
            const auto e = c.events.empty() ? c.next() : c.events.front();
            if (!c.events.empty()) c.events.erase(c.events.begin());
            for (auto i = what.begin(); i != what.end(); ++i) if (e[i.key()] != i.value()) { std::fprintf(stderr, "says %s, not %s\n", QJsonDocument(e).toJson(QJsonDocument::Compact).constData(), QJsonDocument(what).toJson(QJsonDocument::Compact).constData()); return false; }
            return true;
        };
        const auto changed = [&](Client& c, const QJsonValue& route, const char* state, const char* why = nullptr) {
            QJsonObject e{{"event", "CaptureStateChanged"}, {"stream", "nina"}, {"route", route}, {"state", state}};
            if (why) e["reason"] = why;
            return said(c, e);
        };
        const QJsonObject voice{{"op", "RegisterStream"}, {"stream", "nina"}}, ask{{"op", "RequestCapture"}, {"stream", "nina"}, {"purpose", "Wake"}};
        const auto tap = QJsonObject{{"op", "AssistantActivated"}, {"stream", "nina"}};
        const auto mute = [](bool on) { return QJsonObject{{"op", "MicrophoneMute"}, {"mute", on}}; };
        const auto meet = [&](const Service& s, const QString& name) {
            auto c = std::make_unique<Client>(s.socket, name);
            if (c->next()["event"] != "Hello") qFatal("no Hello for %s", qPrintable(name));
            return c;
        };
        {
            Client nina(service.socket, "Nina");
            CHECK(nina.next()["event"] == "Hello" && nina.reason(voice) == "None" && nina.reason(ask) == "InvalidValue");
        }
        QTemporaryDir other;
        CHECK(installAudio(other.path()));
        const auto kept = other.path() + "/capture.json";
        Service hearing(argv[1], other.path(), {"--audio-capture", kept});
        CHECK(hearing.start());
        hearing.tell("mic on");
        const auto ui = std::make_unique<Client>(hearing.socket);
        CHECK(ui->reason({{"op", "GetSnapshot"}}) == "None");
        const auto capture = [&] { return ui->ask({{"op", "GetSnapshot"}})["capture"].toObject(); };
        CHECK(capture()["device"] == true && capture()["hearing"].toArray().isEmpty());
        auto nina = meet(hearing, "Nina");
        CHECK(nina->reason(ask) == "UnknownStream" && nina->reason(voice) == "None");
        const auto asked = [&] {
            const auto a = nina->ask(ask);
            if (a["reason"] != "None" || a["state"] != "Opening") qCritical() << "refused:" << a;  // asked is not granted
            return a["route"];
        };
        auto route = asked();
        CHECK(changed(*nina, route, "Granted"));
        CHECK(QTest::qWaitFor([&] { return capture()["hearing"].toArray() == QJsonArray{"nina"}; }, 2000));
        CHECK(nina->reason({{"op", "RequestCapture"}, {"stream", "nina"}, {"purpose", "Recording"}}) == "NotAllowed");
        CHECK(nina->reason({{"op", "RequestCapture"}, {"stream", "nina"}, {"purpose", "wake"}}) == "InvalidValue");
        CHECK(nina->reason(tap) == "Denied" && nina->reason(mute(true)) == "Denied");  // the person's, not hers
        const auto radio = meet(hearing, "web-radio");
        CHECK(radio->reason({{"op", "RegisterStream"}, {"stream", "mpd"}}) == "None" && radio->reason(ask) == "UnknownStream");
        CHECK(radio->reason({{"op", "RequestCapture"}, {"stream", "mpd"}, {"purpose", "Recording"}}) == "UnknownApp");
        CHECK(radio->reason({{"op", "ReleaseCapture"}, {"route", route}}) == "None" && nina->quiet());
        CHECK(nina->reason({{"op", "ReleaseCapture"}, {"route", route}}) == "None" && changed(*nina, route, "Ended", "Released"));
        std::puts("PASS Nina asks for the microphone and hears when told so; a plugin and she herself decide nothing of it");

        route = asked();
        CHECK(changed(*nina, route, "Granted") && ui->reason(mute(true)) == "None" && changed(*nina, route, "Ended", "TakenByMute"));
        CHECK(nina->reason(ask) == "Muted" && ui->reason(tap) == "Muted" && nina->quiet());
        CHECK(ui->reason(mute(false)) == "None" && nina->reason(ask) == "NotActivated");
        nina->close();
        nina = meet(hearing, "Nina");
        CHECK(nina->reason(voice) == "None" && nina->reason(ask) == "NotActivated");  // her restart is no way round
        hearing.kill();
        CHECK(hearing.start());
        hearing.tell("mic on");
        nina = meet(hearing, "Nina");
        CHECK(nina->reason(voice) == "None" && nina->reason(ask) == "NotActivated");  // nor the service's
        const auto again = std::make_unique<Client>(hearing.socket);  // it is known by its first packet
        CHECK(again->reason(tap) == "None" && said(*nina, {{"event", "AssistantActivated"}, {"stream", "nina"}}));
        route = asked();
        CHECK(changed(*nina, route, "Granted"));
        hearing.tell("ring");
        CHECK(changed(*nina, route, "Ended", "TakenByCall") && nina->reason(ask) == "InCall");
        hearing.tell("hangup");
        CHECK(said(*nina, {{"event", "CallOver"}, {"stream", "nina"}}));  // over: she asks again, and hears for her name
        route = asked();
        CHECK(changed(*nina, route, "Granted"));
        hearing.kill();  // a call that is over is kept over a restart: she hears for her name at once
        CHECK(hearing.start());
        hearing.tell("mic on");
        nina = meet(hearing, "Nina");
        CHECK(nina->reason(voice) == "None");
        route = asked();
        CHECK(changed(*nina, route, "Granted"));
        hearing.tell("ring");
        CHECK(changed(*nina, route, "Ended", "TakenByCall"));
        hearing.kill();  // the service dies in the middle of a call: nothing says that it is over
        CHECK(hearing.start());
        hearing.tell("mic on");
        nina = meet(hearing, "Nina");
        CHECK(nina->reason(voice) == "None" && nina->reason(ask) == "NotActivated");
        hearing.kill();
        CHECK(write(kept, "{"));
        CHECK(hearing.start() && hearing.errors.contains("cannot be read"));
        hearing.tell("mic on");
        nina = meet(hearing, "Nina");
        CHECK(nina->reason(voice) == "None" && nina->reason(ask) == "NotActivated");
        std::puts("PASS muted, she hears again only when turned to; a call over gives her name back; whoever restarts meanwhile");
    }
    return 0;
}
