// ivx-audiod-fixture: the same port on the simulated backend, for tests that run
// outside systemd. NOT the product: a client says who it is, in its first packet
//   {"op": "Hello", "client": "web-radio"}    ("Nina" is Nina herself)
// and one whose first packet is anything else is the System UI. It refuses the
// product's directory, and it is never packaged.
//
//   ivx-audiod-fixture --socket PATH --plugins DIR --services DIR [--node] [--heard-from-standin FILE]
//                      [--audio-capture FILE] [--call-state DIR]
//
// --node: also the port for plugins that are Theia nodes, at the product's own
// address. Only in a network namespace of the test's own.
//
// Prints "listening". Commands on stdin, each answered with "done":
//   play UNIT      a sound of this service appears in the graph
//   stop UNIT      it goes
//   prompt [MS]    a navigation prompt that ducks the others (4000)
//   call [MS]      one that does not: the others pause
//   end            the prompt or call is over
//   take           another media source takes over for good
//   endmedia       what the media role plays ends, as Nina asks it for the person (her sound_stop)
//   hold MS        it does nothing else for so long, then prints "held"
//   mic on|off     a microphone is there, or is unplugged (--audio-capture FILE)
//   ring, hangup   a telephone rings; the call is over
//   volume         prints "volume UNIT GAIN" for each sound, 0 while muted
//   card none|there|bare   no phone's Bluetooth card (at the start), one, one without the hands-free profile; a call's
//                  route set on it prints "route car" or "route handset"
//   callnodes none|some|unknown   whether the graph has a call's microphone (some, at the start)
//   (a call's mute, as the service sets it, prints "callmute on" or "callmute off" when it changes: "on" at the start,
//   as a call's microphone is born muted)
//
// --call-state DIR: where a call's mute outlives the process (the product's /run/ivx is refused).
#ifdef IVX_AUDIO_NODE
#include "NodePort.h"
#endif
#include "Port.h"
#include "Wire.h"
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QThread>
#include <cstdio>
#include <iostream>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

using namespace ivx::audio;

namespace {

std::optional<Caller> introduced(int fd, const QSet<QString>& plugins) {
    pollfd ready{fd, POLLIN, 0};
    if (::poll(&ready, 1, 2000) != 1) return std::nullopt;
    char buffer[wire::MaxRequest];
    const auto size = ::recv(fd, buffer, sizeof buffer, MSG_PEEK);
    if (size <= 0) return std::nullopt;
    const auto first = QJsonDocument::fromJson(QByteArray(buffer, size)).object();
    if (first["op"].toString() != "Hello") return callerOf("ivx-system-ui.service", plugins);
    (void)::recv(fd, buffer, sizeof buffer, 0);
    if (first["client"].toString() == "Nina") return callerOf("nina-car-core.service", plugins);
    return callerOf("nina-plugin@" + first["client"].toString() + ".service", plugins);
}

// A client inside the service: the navigation prompt, the other source.
struct Inner {
    AudioService& service;
    ClientId id;
    Registered stream;
    Response lease;

    Inner(AudioService& s, uint64_t pid, const char* app) : service(s), id{pid, app} {
        stream = s.policy().registerStream(id, app);
        s.simulated()->addStream({0, pid, app, "", stream.token, true, 1.0, false});
    }
    void ask(FocusMode mode, Millis ms) {
        lease = service.policy().request(id, stream.stream, stream.token, service.policy().epoch(), mode, ms);
    }
    void end() { service.policy().release(id, lease.lease, lease.token, service.policy().epoch()); }
};

}  // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCommandLineParser options;
    options.addOptions({{"socket", "", "path"}, {"plugins", "", "dir"}, {"services", "", "dir"}, {"node", ""}, {"audio-capture", "", "file"}, {"heard-from-standin", "", "file"}, {"call-state", "", "dir"}});
    options.process(app);
    const auto path = options.value("socket");
    const auto directory = QFileInfo(path).dir().canonicalPath();
    if (directory.isEmpty() || directory == "/run/ivx" || directory.startsWith("/run/ivx/")) {
        std::fprintf(stderr, "the fixture does not serve %s\n", qPrintable(path));
        return 2;
    }
    const auto callState = options.value("call-state");
    if (callState.startsWith("/run/ivx")) {
        std::fprintf(stderr, "the fixture does not keep its state in %s\n", qPrintable(callState));
        return 2;
    }
    const auto installed = readInstalled({options.value("plugins")}, options.value("services"));
    for (const auto& problem : installed.problems) std::fprintf(stderr, "not used: %s\n", qPrintable(problem));
    AudioService service("simulated", installed.config, 0,
                         [](const QString& line) { std::fprintf(stderr, "%s\n", qPrintable(line)); });
    std::unique_ptr<CaptureService> capture;
    if (options.isSet("audio-capture"))
        capture = std::make_unique<CaptureService>(installed.config, options.value("audio-capture"),
                                                   [&](const QString& line) { service.note(line); }, true);
    Port port(service, [&](int fd) { return introduced(fd, installed.plugins); }, capture.get());
    QString error;
    if (!port.listen(path, &error)) {
        std::fprintf(stderr, "%s\n", qPrintable(error));
        return 1;
    }

#ifdef IVX_AUDIO_NODE
    // The phone's Bluetooth card, as the service sets it (CallCard.h): what is asked is printed, nothing else is done.
    struct StandInCard : CallCard {
        enum { None, There, Bare } card = None;
        Outcome route(bool car) override {
            if (card == None) return Outcome::NoCard;
            if (card == Bare && car) return Outcome::Failed;
            std::printf("route %s\n", car ? "car" : "handset");
            std::fflush(stdout);
            return Outcome::Done;
        }
    } card;
    // A call's mute, as the service sets it (CallMute.h): printed, nothing else is done.
    struct StandInMute : CallMute {
        Presence nodes = Presence::Some;  // the canceller's source is there from the start
        Presence present() override { return nodes; }
        Outcome mute(bool on) override {
            std::printf("callmute %s\n", on ? "on" : "off");
            std::fflush(stdout);
            return Outcome::Done;
        }
    } mute;
    NodePort node(service, installed.ids, options.value("heard-from-standin").toStdString());
    node.capture(capture.get());
    node.callCard(&card);
    node.callMute(&mute, callState.toStdString());
    if (options.isSet("node") && !node.listen(&error)) {
        std::fprintf(stderr, "%s\n", qPrintable(error));
        return 1;
    }
#endif

    // Ids no connection of the port has.
    Inner prompt(service, 1ull << 40, "navigation"), other(service, 1ull << 41, "mediaplayer");
    std::map<QString, uint64_t> sounds;
    std::string buffered;
    QSocketNotifier input(STDIN_FILENO, QSocketNotifier::Read);
    QObject::connect(&input, &QSocketNotifier::activated, &app, [&] {
        char chunk[512];
        const auto size = ::read(STDIN_FILENO, chunk, sizeof chunk);
        if (size <= 0) return app.quit();
        buffered.append(chunk, size_t(size));
        for (size_t end; (end = buffered.find('\n')) != std::string::npos; buffered.erase(0, end + 1)) {
            const auto words = QString::fromStdString(buffered.substr(0, end)).split(' ');
            const auto what = words.first(), argument = words.value(1);
            const auto ms = argument.isEmpty() ? Millis(4000) : Millis(argument.toUInt());
            // A sound is its unit, or UNIT ROLE with the media.role it names: then it is UNIT/ROLE in `volume`.
            const auto sound = words.size() > 2 ? argument + "/" + words[2] : argument;
            if (what == "play" && !sounds.count(sound)) {
                StreamInfo info;
                info.running = true;
                info.unit = argument.toStdString();
                if (words.size() > 2) info.mediaRole = words[2].toStdString();
                sounds[sound] = service.simulated()->addStream(info);
            } else if (what == "stop" && sounds.count(sound)) {
                service.simulated()->removeStream(sounds[sound]);
                sounds.erase(sound);
            } else if (what == "prompt") {
                prompt.ask(FocusMode::GainTransientMayDuck, ms);
            } else if (what == "call") {
                prompt.ask(FocusMode::GainTransient, ms);
            } else if (what == "end") {
                prompt.end();
            } else if (what == "take") {
                other.ask(FocusMode::Gain, 0);
            } else if (what == "endmedia") {
                service.policy().endMedia();
            } else if (capture && (what == "mic" || what == "ring" || what == "hangup")) {
                if (what == "mic") capture->capture().device(argument == "on");
                else capture->capture().call(what == "ring" ? CallPhase::Ringing : CallPhase::None, "a call");
                capture->settle();
#ifdef IVX_AUDIO_NODE
            } else if (what == "card") {
                card.card = argument == "there" ? StandInCard::There : argument == "bare" ? StandInCard::Bare : StandInCard::None;
            } else if (what == "callnodes") {
                mute.nodes = argument == "none" ? CallMute::Presence::None : argument == "unknown" ? CallMute::Presence::Unknown : CallMute::Presence::Some;
#endif
            } else if (what == "hold") {
                QThread::msleep(ms);
                std::puts("held");
            } else if (what == "volume") {
                for (const auto& [unit, node] : sounds) {
                    const auto& sim = *service.simulated();
                    const bool muted = sim.value(node, Property::StreamMute) > 0.5;
                    std::printf("volume %s %.4f\n", qPrintable(unit), muted ? 0.0 : sim.value(node, Property::StreamGain));
                }
            } else {
                std::fprintf(stderr, "no such command: %s\n", qPrintable(words.join(' ')));
                return app.exit(3);
            }
            std::puts("done");
            std::fflush(stdout);
        }
    });
    std::puts("listening");
    std::fflush(stdout);
    return app.exec();
}
