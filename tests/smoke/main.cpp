// Starts the QML module, sets one value from C++ and reports what QML shows.
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QTimer>
#include <cstdio>

int main(int argc, char* argv[]) {
  QGuiApplication app(argc, argv);
  QQmlApplicationEngine engine;
  engine.rootContext()->setContextProperty("nativeStatus", QStringLiteral("native C++ to QML"));
  engine.loadFromModule("IVX.Smoke", "Main");
  if (engine.rootObjects().isEmpty()) return 1;
  QObject* root = engine.rootObjects().first();
  QTimer::singleShot(0, &app, [&] {
    std::printf("{\"qt\":\"%s\",\"shown\":\"%s\",\"width\":%d,\"height\":%d}\n", qVersion(),
                qPrintable(root->property("shown").toString()), root->property("width").toInt(),
                root->property("height").toInt());
    app.quit();
  });
  return app.exec();
}
