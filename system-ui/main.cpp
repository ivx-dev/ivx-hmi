// IVX System UI, host SITL:
//   ivx-system-ui [--sitl] [--persona component.json] [--plugins DIR] [--services DIR] [--sockets DIR]
//                 (<app.so> <backend> <manifest.json>)...
// --sitl feeds each radio-provider feature a fixed sample (a labelled provider fixture).
// Installed plugins (IVX-HMI 19) are read from the image's directory; the three
// options move it, the platform's table and the plugin hosts' sockets.
#include "Shell.h"
#include <QGuiApplication>
#include <QTimer>
#include <QtQml/qqmlextensionplugin.h>
#include <cstdio>

Q_IMPORT_QML_PLUGIN(IVX_SystemUIPlugin)

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    auto args = app.arguments().mid(1);
    const bool sitl = args.removeAll("--sitl") > 0;
    QString personaManifest;
    if (const int at = args.indexOf("--persona"); at >= 0 && at + 1 < args.size()) {
        personaManifest = args[at + 1];
        args.remove(at, 2);
    }
    auto directory = [&](const char* option, const QString& standard) {
        const int at = args.indexOf(option);
        if (at < 0 || at + 1 >= args.size()) return standard;
        const auto value = args[at + 1];
        args.remove(at, 2);
        return value;
    };
    const auto plugins = directory("--plugins", "/usr/share/ivx/plugins");
    const auto services = directory("--services", "/etc/ivx/services.d");
    const auto sockets = directory("--sockets", "/run/nina-plugins");
    if (args.size() % 3) {
        std::fprintf(stderr, "usage: ivx-system-ui [--sitl] [--persona component.json] [--plugins DIR] [--services DIR] [--sockets DIR] (<app.so> <backend> <manifest.json>)...\n");
        return 2;
    }
    ivx::ui::Shell shell;
    for (int i = 0; i < args.size(); i += 3)
        if (!shell.discover(args[i], args[i + 1], args[i + 2]))
            std::fprintf(stderr, "refused feature %s\n", qPrintable(args[i + 2]));
    // A plugin that plays gets its focus from ivx-audiod; without it there is none to offer.
    QStringList facilities{"ivx-view/1"};
    if (qEnvironmentVariable("IVX_AUDIO_BACKEND") == "service") facilities << "audio-focus/1";
    const auto platform = [&] { return ivx::readPlatform(services, facilities); };
    for (const auto& refused : platform().refused)
        std::fprintf(stderr, "platform table: not used: %s\n", qPrintable(refused));
    for (const auto& found : shell.core.discoverPlugins(plugins, sockets, platform))
        if (found.outcome != ivx::PluginRead::Loaded)
            std::fprintf(stderr, "plugin %s %s: %s\n", qPrintable(found.name),
                         found.outcome == ivx::PluginRead::Skipped ? "skipped" : "refused", qPrintable(found.reason));
    if (!personaManifest.isEmpty()) {
        QString error;
        if (!shell.usePersona(personaManifest, &error))  // degraded, not the shell-only mode
            std::fprintf(stderr, "persona component invalid, running without it: %s\n", qPrintable(error));
    }
    if (!shell.load()) return 1;
    QTimer fixture;
    uint64_t sequence = 0;
    if (sitl) {
        QObject::connect(&fixture, &QTimer::timeout, [&] {
            ++sequence;
            int n = 0;
            for (const auto& id : shell.radios.keys())
                shell.inject(id, sequence, 100900000 + 600000 * n++);
        });
        fixture.start(1000);
    }
    return app.exec();
}
