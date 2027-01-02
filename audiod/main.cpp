// ivx-audiod: the car's audio service. The policy core on the live graph, and the
// port its clients speak (README.md).
//
//   ivx-audiod [--socket PATH] [--plugins DIR] [--services DIR] [--heard-from-standin FILE]
//              [--audio-capture [--capture-state FILE]] [--call-state DIR] [--array FILE [--array-state FILE] [--array-directions]]
#include "IvxLog.h"
#ifdef IVX_AUDIO_NODE
#include "NodePort.h"
#endif
#include "Port.h"
#include "Respeaker.h"
#include "Unit.h"
#include "Wire.h"
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QFile>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <memory>
#include <poll.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <unistd.h>

#ifndef SO_PEERPIDFD
#define SO_PEERPIDFD 77  // Linux 6.5
#endif

namespace {

// Whose the process is that connected (Unit.h), from the kernel. A pid can be given to
// another process once its own has ended; the pidfd says that it had not.
QString peerUnit(int fd) {
    ucred peer{};
    socklen_t size = sizeof peer;
    if (::getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &peer, &size) != 0 || peer.pid <= 0) return {};
    const auto unit = QString::fromStdString(ivx::audio::ownerOfProcess(uint64_t(peer.pid), uint32_t(peer.uid)));
    int process = -1;
    size = sizeof process;
    if (::getsockopt(fd, SOL_SOCKET, SO_PEERPIDFD, &process, &size) != 0)
        return errno == ENOPROTOOPT ? unit : QString();  // an older kernel, or a process already gone
    pollfd ended{process, POLLIN, 0};
    const bool alive = ::poll(&ended, 1, 0) == 0;
    ::close(process);
    return alive ? unit : QString();
}

}  // namespace

int main(int argc, char** argv) {
    // Its log through Theia's logger, Qt's messages with it (log/IvxLog.h; the owner, 28 December 2026)
    ivx::log::start("audiod");
    QCoreApplication app(argc, argv);
    QCommandLineParser options;
    options.addOptions({{"socket", "The port.", "path", ivx::audio::wire::Socket},
                        {"plugins", "The image's plugins.", "dir", ivx::ImagePlugins},
                        {"installed", "Installed plugins, where the image allows them.", "dir", ivx::InstalledPlugins},
                        {"platform", "What the image says of itself.", "file", ivx::DeviceFile},
                        {"services", "The platform's table.", "dir", "/etc/ivx/services.d"},
                        {"audio-capture", "Decide who may hear the microphone. Off in every image."},
                        {"capture-state", "Where the microphone's mute outlives this process.", "file", "/var/lib/ivx/audio-capture.json"},
                        {"call-state", "Where a call's mute outlives this process: the port's folder, kept over a restart.", "dir", "/run/ivx"},
                        {"heard-from-standin", "In the emulator: the file that says which seat a turn is heard from.", "file"},
                        {"array", "The ReSpeaker array's values, set each time it appears (Respeaker.h); no file: none.", "file",
                         "/etc/ivx/target.d/respeaker.env"},
                        {"array-state", "Where the array's state is written for her core: held, not held, gone.", "file",
                         "/run/ivx/respeaker.json"},
                        {"array-directions", "Ask the array where a voice comes from, for her core's question about a turn. Off in every image."}});
    options.process(app);

    // Before any thread starts, so that none of them takes the signal.
    sigset_t stop;
    sigemptyset(&stop);
    sigaddset(&stop, SIGTERM);
    sigaddset(&stop, SIGINT);
    sigprocmask(SIG_BLOCK, &stop, nullptr);

    const auto installed = ivx::audio::readInstalled(
        ivx::pluginRoots(options.value("plugins"), options.value("installed"), ivx::readDevice(options.value("platform"))), options.value("services"));
    for (const auto& problem : installed.problems) ivx::log::say(ivx::log::Warn, "not used: %s", qPrintable(problem));
    ivx::audio::AudioService service("pipewire", installed.config, 0,
                                     [](const QString& line) { ivx::log::say(ivx::log::Info, "%s", qPrintable(line)); });
    std::unique_ptr<ivx::audio::CaptureService> capture;
    if (options.isSet("audio-capture"))
        capture = std::make_unique<ivx::audio::CaptureService>(installed.config, options.value("capture-state"),
                                                              [&](const QString& line) { service.note(line); });
    // The ReSpeaker array forgets its values at every power-up and replug: they are set each time it appears. Where the
    // board's file is not there (the VM, a PC) nothing is looked for and nothing said.
    // The looks are on a thread of their own (Watch: a transfer takes ~16 ms on the Pi), their lines handed to this one.
    std::unique_ptr<ivx::audio::respeaker::Usb> usb;
    std::unique_ptr<ivx::audio::respeaker::Array> array;
    std::unique_ptr<ivx::audio::respeaker::StateFile> stateFile;
    std::unique_ptr<ivx::audio::respeaker::Directions> directions;
    std::unique_ptr<ivx::audio::respeaker::Watch> watch;  // after what it uses: it is stopped before they go
    const auto sayHere = [&app](ivx::log::Level level, const std::string& line) {
        QMetaObject::invokeMethod(&app, [level, line] { ivx::log::say(level, "%s", line.c_str()); }, Qt::QueuedConnection);
    };
    if (QFile file(options.value("array")); file.open(QIODevice::ReadOnly)) {
        const auto values = ivx::audio::respeaker::readConfig(file.readAll().toStdString());
        for (const auto& problem : values.problems)
            ivx::log::say(ivx::log::Warn, "not used: %s: %s", qPrintable(options.value("array")), problem.c_str());
        usb = ivx::audio::respeaker::linuxUsb();
        array = std::make_unique<ivx::audio::respeaker::Array>(
            *usb, values.values,
            [sayHere](auto level, const std::string& line) {
                sayHere(level == ivx::audio::respeaker::Array::Level::Error ? ivx::log::Error : ivx::log::Info, line);
            },
            values.problems);
        // Her core takes the board's levels only while this says "held" (nina-car -array-state): "not held" first, before
        // the first look, so an earlier audiod's "held" is never believed; then the state after each look that changes it.
        stateFile = std::make_unique<ivx::audio::respeaker::StateFile>(
            options.value("array-state").toStdString(), [sayHere](const std::string& line) { sayHere(ivx::log::Error, line); });
        stateFile->put(ivx::audio::respeaker::NotHeld);
        if (options.isSet("array-directions")) directions = std::make_unique<ivx::audio::respeaker::Directions>(*usb);
        watch = std::make_unique<ivx::audio::respeaker::Watch>(*array, *stateFile, ivx::audio::respeaker::Array::TickMs, directions.get());
        watch->start();
    } else {
        ::unlink(options.value("array-state").toLocal8Bit().constData());  // no board's file: no state, the shipped levels
    }
    ivx::audio::Port port(service, [&](int fd) { return ivx::audio::callerOf(peerUnit(fd), installed.plugins); }, capture.get());

    QSocketNotifier stopped(::signalfd(-1, &stop, SFD_CLOEXEC | SFD_NONBLOCK), QSocketNotifier::Read);
    QObject::connect(&stopped, &QSocketNotifier::activated, &app, &QCoreApplication::quit);

    QString error;
    if (!port.listen(options.value("socket"), &error)) {
        ivx::log::say(ivx::log::Error, "%s", qPrintable(error));
        return 1;
    }
#ifdef IVX_AUDIO_NODE
    // Beside the socket: without it the car still has its sound.
    ivx::audio::NodePort node(service, installed.ids, options.value("heard-from-standin").toStdString());
    if (directions)
        node.directions([from = directions.get()](uint64_t begins, uint64_t ends) {
            std::vector<ivx::audio::Heard::Reading> readings;
            for (const auto& r : from->between(begins, ends)) readings.push_back({uint32_t(ends - r.at), r.degrees});
            return readings;
        });
    node.capture(capture.get());  // a ring or a call ends hearing; without --audio-capture there is nobody to tell
    node.callCard(service.pipewire());  // where a call is heard: the phone's Bluetooth card, on PipeWire
    node.callMute(service.pipewire(), options.value("call-state").toStdString());  // a call's mute, on the car's side
    if (!node.listen(&error)) ivx::log::say(ivx::log::Warn, "no port for plugin nodes: %s", qPrintable(error));
#endif
    return app.exec();
}
