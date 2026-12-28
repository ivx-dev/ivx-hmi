// tst_pagehost: PageHost (a desktop's Nina Qt with a car's core, pagehost.h) and her pages' door when her core is not
// there: a door that takes her and never answers (asked before her core made it, bugs.md #3: nothing answered, nothing
// ended), and a door that ends her stream (her core restarted). A plain local server stands for the door: what is asked
// of it is not read here, only that a call is answered once and that she comes to the door again.
#include "pagehost.h"
#include <QLocalServer>
#include <QLocalSocket>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <optional>

class TstPageHost : public QObject {
  Q_OBJECT
private slots:
  void aCallNeverAnsweredIsAnsweredNoneAndTheDoorIsReachedAgain() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("pages.sock");
    QLocalServer door; // takes her, never speaks HTTP/2
    QVERIFY2(door.listen(path), qPrintable(door.errorString()));
    QSignalSpy came(&door, &QLocalServer::newConnection);
    PageHost host(dir.path(), "unix:" + path);
    host.ready("settings");
    std::optional<QJsonObject> said;
    host.call("settings", "/api/appearance", R"({"do":"state"})", [&said](const QJsonObject &o) { said = o; });
    QTRY_VERIFY_WITH_TIMEOUT(said.has_value(), PageHost::AnswerMs + 2000);
    QCOMPARE(said->value("came").toBool(true), false);
    const qsizetype before = came.size();
    QTRY_VERIFY_WITH_TIMEOUT(came.size() > before, PageHost::FirstMs + 3000); // a channel of its own, the page listening again
  }
  void aStreamEndedIsListenedToAgain() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("pages.sock");
    QLocalServer door;
    QVERIFY2(door.listen(path), qPrintable(door.errorString()));
    int n = 0;
    connect(&door, &QLocalServer::newConnection, &door, [&door, &n] {
      while (QLocalSocket *s = door.nextPendingConnection()) {
        ++n;
        if (n == 1) QTimer::singleShot(300, s, [s] { s->abort(); }); // her core gone: the first connection ends
      }
    });
    PageHost host(dir.path(), "unix:" + path);
    host.ready("settings");
    QTRY_COMPARE_WITH_TIMEOUT(n, 1, 3000);
    QTRY_VERIFY_WITH_TIMEOUT(n >= 2, 300 + PageHost::FirstMs + 3000);
  }
};

QTEST_GUILESS_MAIN(TstPageHost)
#include "tst_pagehost.moc"
