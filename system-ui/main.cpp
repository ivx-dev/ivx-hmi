// IVX System UI, host SITL: ivx-system-ui [--sitl] (<app.so> <backend> <manifest.json>)...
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
    if (args.size() % 3) {
        std::fprintf(stderr, "usage: ivx-system-ui [--sitl] (<app.so> <backend> <manifest.json>)...\n");
        return 2;
    }
    ivx::ui::Shell shell;
    for (int i = 0; i < args.size(); i += 3)
        if (!shell.discover(args[i], args[i + 1], args[i + 2]))
            std::fprintf(stderr, "refused feature %s\n", qPrintable(args[i + 2]));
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
