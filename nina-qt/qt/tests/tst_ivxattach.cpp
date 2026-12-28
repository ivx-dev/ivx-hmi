// IvxControl attached (--ivx-attach; PLT-SUP step 2): Theia's supervisor starts her and she connects to the System UI.
// In process, her window offscreen; a QLocalServer stands for the System UI. She is never shown before a place of this
// connection; a connection closed without a word hides her, and she connects again by herself and starts from nothing
// (her ready line, then her kept state, look and day or night after its "speaks"); its bye ends her, exit 1.
#include "ivxcontrol.h"
#include <QLocalServer>
#include <QLocalSocket>
#include <QQuickWindow>
#include <QTest>
#include <unistd.h>

class TstIvxAttach : public QObject {
  Q_OBJECT
  QString path_;
  QLocalServer server_;
  QLocalSocket *her_ = nullptr; // the System UI's end of her connection
  QList<QByteArray> got_;       // what she said on it

  bool listen() {
    QLocalServer::removeServer(path_);
    return server_.listen(path_);
  }
  bool accept(int ms = 3000) { // her next connection (the loop runs meanwhile: her retries are in this thread)
    if (!QTest::qWaitFor([this] { return server_.hasPendingConnections(); }, ms)) return false;
    her_ = server_.nextPendingConnection();
    got_.clear();
    connect(her_, &QLocalSocket::readyRead, this, [this, s = her_] {
      while (s->canReadLine()) got_ << s->readLine().trimmed();
    });
    return true;
  }
  bool heard(const QByteArray &line, int ms = 3000) {
    if (QTest::qWaitFor([&] { return got_.contains(line); }, ms)) return true;
    qWarning() << "not heard:" << line << "; heard:" << got_;
    return false;
  }
  void say(const QByteArray &line) {
    her_->write(line + "\n");
    her_->flush();
  }

private slots:
  void init() {
    path_ = QString("/tmp/nina-attach-%1-%2.sock").arg(::getpid()).arg(QTest::currentTestFunction());
    got_.clear();
    her_ = nullptr;
  }
  void cleanup() {
    server_.close();
    QLocalServer::removeServer(path_);
  }

  // D: her ready line on the connection, a place shown and applied; the System UI gone: hidden, connected again by
  // herself, her ready line again, and what she keeps said again only after the new connection's "speaks".
  void connectsPlacesAndComesBackByHerself() {
    QVERIFY(listen());
    QQuickWindow w;
    int stopped = -1;
    IvxControl c(&w, path_, [&stopped](int code) { stopped = code; }, false);
    c.ready("ivx-nina");
    c.state("hearing");
    c.look("dark");
    c.daynight("night");
    QVERIFY(accept());
    QVERIFY(heard("ivx.persona/1 ready ivx-nina"));
    QVERIFY(!got_.contains("state hearing")); // not before "speaks 2"
    say("speaks 2");
    say("speaks 3");
    say("speaks 4");
    QVERIFY(heard("state hearing") && heard("look dark") && heard("daynight night"));
    say("place 1 910 64 370 336 1");
    QVERIFY(heard("applied 1 910 64 370 336 1"));
    QVERIFY(w.isVisible() && c.asks());
    her_->abort(); // the System UI ended
    QVERIFY(QTest::qWaitFor([&] { return !w.isVisible(); }, 2000)); // gone for the compositor
    QVERIFY(!c.asks());
    QCOMPARE(stopped, -1); // a lost System UI ends nothing
    QVERIFY(accept(3000)); // she came again by herself
    QVERIFY(heard("ivx.persona/1 ready ivx-nina"));
    QTest::qWait(200);
    QVERIFY(!got_.contains("state hearing") && !w.isVisible()); // from nothing: neither said nor shown before it is asked
    say("speaks 2");
    say("speaks 4");
    QVERIFY(heard("state hearing") && heard("look dark") && heard("daynight night"));
    say("place 2 910 64 370 336 1");
    QVERIFY(heard("applied 2 910 64 370 336 1") && w.isVisible());
    QCOMPARE(stopped, -1);
  }

  // G: the System UI's "pointer" (a bench with a mouse; her supervisor gives her not its IVX_POINTER) is told once per
  // line, and nothing else is taken for it; she says nothing back and stays placed (the owner, 28 December 2026: on the
  // Pi the arrow vanished over her window)
  void pointerIsTheSystemUisWord() {
    QVERIFY(listen());
    QQuickWindow w;
    int stopped = -1, told = 0;
    IvxControl c(&w, path_, [&stopped](int code) { stopped = code; }, false);
    connect(&c, &IvxControl::pointer, this, [&told] { ++told; });
    c.ready("ivx-nina");
    QVERIFY(accept());
    QVERIFY(heard("ivx.persona/1 ready ivx-nina"));
    say("speaks 2");
    say("pointers");
    say("pointer 1");
    say("place 1 910 64 370 336 1");
    QVERIFY(heard("applied 1 910 64 370 336 1"));
    QCOMPARE(told, 0); // not its word
    say("pointer");
    say("place 2 910 64 370 336 1");
    QVERIFY(heard("applied 2 910 64 370 336 1") && w.isVisible());
    QCOMPARE(told, 1);
    QCOMPARE(stopped, -1);
  }

  // E: the System UI's bye ends her, exit 1 (her supervisor starts her again), and she does not connect again.
  void byeEndsHer() {
    QVERIFY(listen());
    QQuickWindow w;
    int stopped = -1;
    IvxControl c(&w, path_, [&stopped](int code) { stopped = code; }, false);
    c.ready("ivx-nina");
    QVERIFY(accept());
    QVERIFY(heard("ivx.persona/1 ready ivx-nina"));
    say("bye placement 3 not answered in 2000 ms");
    QVERIFY(QTest::qWaitFor([&] { return stopped == 1; }, 2000));
    her_->abort();
    QTest::qWait(1200); // longer than her first retry
    QVERIFY(!server_.hasPendingConnections());
  }

  // F: no System UI at her start: she keeps trying, unseen, and joins it when it comes; only its place shows her.
  void noSystemUiYetSheWaitsUnseen() {
    QQuickWindow w;
    int stopped = -1;
    IvxControl c(&w, path_, [&stopped](int code) { stopped = code; }, false);
    c.ready("ivx-nina");
    QTest::qWait(700); // a few tries against nothing
    QVERIFY(!w.isVisible() && !c.linked() && stopped == -1);
    QVERIFY(listen());
    QVERIFY(accept(6000)); // her retries are at most 4 s apart
    QVERIFY(heard("ivx.persona/1 ready ivx-nina"));
    QTest::qWait(200);
    QVERIFY(!w.isVisible());
    say("place 1 0 0 370 400 0"); // hidden: applied at once, still unseen
    QVERIFY(heard("applied 1 0 0 370 400 0") && !w.isVisible());
  }
};

QTEST_MAIN(TstIvxAttach)
#include "tst_ivxattach.moc"
