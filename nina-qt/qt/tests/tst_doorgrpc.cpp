// tst_doorgrpc: DoorLook with its gRPC link (DoorLook::grpc), on a door that is not there when it starts and is made a
// moment later, as in a car: her view is started with her core and asks before her core has made her pages' door
// (bugs.md #3: on bugfix, 28 December 2026, her view asked 0.18 s before the door was made and never reached it, so
// the look the person chose in Settings was never heard). A plain local server stands for the door: what is asked of
// it is not read here, only that the link comes to it.
#include "doorlook.h"
#include <QFile>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

class TstDoorGrpc : public QObject {
  Q_OBJECT
private slots:
  void aDoorMadeAfterHerStartIsReached() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("pages.sock");
    DoorLook look(DoorLook::grpc("unix:" + path, this), this);
    look.start(); // no door yet: her first ask meets no socket
    QTest::qWait(1000);
    QLocalServer door;
    door.setSocketOptions(QLocalServer::UserAccessOption);
    QVERIFY2(door.listen(path), qPrintable(door.errorString()));
    QSignalSpy came(&door, &QLocalServer::newConnection);
    QVERIFY2(came.wait(8000), "her view never came to a door made after her start");
  }
  void aDoorThatRefusedHerIsReachedWhenMadeAgain() { // her core restarted: the old door's socket left, refusing, then replaced
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("pages.sock");
    const int stale = ::socket(AF_UNIX, SOCK_STREAM, 0); // bound, never listening: a connection to it is refused
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    qstrncpy(a.sun_path, QFile::encodeName(path).constData(), sizeof a.sun_path);
    QVERIFY(::bind(stale, reinterpret_cast<sockaddr *>(&a), sizeof a) == 0);
    DoorLook look(DoorLook::grpc("unix:" + path, this), this);
    look.start();
    QTest::qWait(1000);
    ::close(stale);
    QFile::remove(path);
    QLocalServer door;
    QVERIFY2(door.listen(path), qPrintable(door.errorString()));
    QSignalSpy came(&door, &QLocalServer::newConnection);
    QVERIFY2(came.wait(12000), "her view never came back to a door that refused her once");
  }
  void aDoorThatNeverAnswersIsLetGoAndReachedAgain() { // the guest's case: her ask met a door that said nothing back
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("pages.sock");
    QLocalServer door; // takes her, never speaks HTTP/2
    QVERIFY2(door.listen(path), qPrintable(door.errorString()));
    QSignalSpy came(&door, &QLocalServer::newConnection);
    DoorLook look(DoorLook::grpc("unix:" + path, this), this);
    look.start();
    QVERIFY(came.wait(3000));
    QVERIFY2(came.size() >= 2 || came.wait(DoorLook::AnswerMs + 3000), "she waited for ever on a door that said nothing");
  }
  void aDoorThereAtHerStartIsReached() { // the control: the same link, its door there first
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("pages.sock");
    QLocalServer door;
    QVERIFY2(door.listen(path), qPrintable(door.errorString()));
    QSignalSpy came(&door, &QLocalServer::newConnection);
    DoorLook look(DoorLook::grpc("unix:" + path, this), this);
    look.start();
    QVERIFY(came.wait(3000));
  }
};

QTEST_GUILESS_MAIN(TstDoorGrpc)
#include "tst_doorgrpc.moc"
