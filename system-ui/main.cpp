// IVX System UI, host SITL:
//   ivx-system-ui [--sitl] [--persona component.json] (<app.so> <backend> <manifest.json>)...
// --sitl feeds each radio-provider feature a fixed sample (a labelled provider fixture).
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
    if (args.size() % 3) {
        std::fprintf(stderr, "usage: ivx-system-ui [--sitl] [--persona component.json] (<app.so> <backend> <manifest.json>)...\n");
        return 2;
    }
    ivx::ui::Shell shell;
    for (int i = 0; i < args.size(); i += 3)
        if (!shell.discover(args[i], args[i + 1], args[i + 2]))
            std::fprintf(stderr, "refused feature %s\n", qPrintable(args[i + 2]));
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
