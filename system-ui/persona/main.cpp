// ivx-persona: the reference window host of contract ivx.persona/1 (see
// PersonaComponent.h). It shows one QML persona item in its own frameless
// window and follows the System UI's place lines on stdin. A persona component
// may ship its own host instead (Nina's nina-car does); this one serves any QML
// persona and the System UI tests.
//   ivx-persona --app-id ID (--qml FILE | --module URI --type NAME)
#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQuickView>
#include <QSocketNotifier>
#include <QTimer>
#include <cstdio>
#include <unistd.h>

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QCommandLineParser cl;
    cl.addOption({"app-id", "the window's app id (Wayland xdg app_id)", "id"});
    cl.addOption({"qml", "the persona item, a QML file", "file"});
    cl.addOption({"module", "the persona item's QML module", "uri"});
    cl.addOption({"type", "the persona item's type in the module", "name"});
    cl.process(app);
    const auto appId = cl.value("app-id");
    if (appId.isEmpty() || (cl.value("qml").isEmpty() == cl.value("module").isEmpty())) return 2;
    QGuiApplication::setDesktopFileName(appId);  // Qt's Wayland app_id; agl-shell places by it

    QQuickView view;
    view.setFlags(Qt::Window | Qt::FramelessWindowHint);
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.setColor(Qt::black);
    view.setTitle(appId);
    if (cl.isSet("qml")) view.setSource(QUrl::fromLocalFile(cl.value("qml")));
    else view.loadFromModule(cl.value("module"), cl.value("type"));
    if (view.status() != QQuickView::Ready) return 1;

    // A place is applied once a frame shows it (or the window is hidden). A
    // Wayland client cannot see its global position: it says nopos and sends "-".
    const bool nopos = QGuiApplication::platformName().startsWith("wayland");
    quint64 pending = 0;
    auto report = [&] {
        if (!pending) return;
        const auto g = view.geometry();
        const auto x = nopos ? QByteArray("-") : QByteArray::number(g.x());
        const auto y = nopos ? QByteArray("-") : QByteArray::number(g.y());
        std::printf("applied %llu %s %s %d %d %d\n", static_cast<unsigned long long>(pending), x.constData(),
                    y.constData(), g.width(), g.height(), view.isVisible() ? 1 : 0);
        std::fflush(stdout);
        pending = 0;
    };
    QObject::connect(&view, &QQuickWindow::frameSwapped, &app, report);

    QSocketNotifier input(STDIN_FILENO, QSocketNotifier::Read);
    QByteArray buffer;
    QObject::connect(&input, &QSocketNotifier::activated, &app, [&] {
        char chunk[512];
        const auto n = ::read(STDIN_FILENO, chunk, sizeof chunk);
        if (n <= 0) return app.quit();  // the System UI closed stdin: stop
        buffer.append(chunk, n);
        while (buffer.contains('\n')) {
            const auto line = buffer.left(buffer.indexOf('\n'));
            buffer.remove(0, line.size() + 1);
            const auto p = line.split(' ');
            if (p.size() != 7 || p[0] != "place") continue;
            const quint64 revision = p[1].toULongLong();
            const QRect rect(p[2].toInt(), p[3].toInt(), p[4].toInt(), p[5].toInt());
            if (p[6] == "1" && !rect.isEmpty()) {
                view.setGeometry(rect);
                view.show();
                pending = revision;
                view.update();
            } else {
                pending = revision;
                view.hide();
                report();  // no frame comes for a hidden window
            }
        }
        if (buffer.size() > 4096) app.quit();
    });
    std::printf("ivx.persona/1 ready %s%s\n", qPrintable(appId), nopos ? " nopos" : "");
    std::fflush(stdout);
    return app.exec();
}
