// DoorLook (PageHost's car mode, doorlook.h) with a door faked in process: what it asks of the door, which events it
// takes, and its reconnects. The gRPC link itself is the pages' one (pagehost.cpp's), here not reached.
#include "doorlook.h"
#include <QSignalSpy>
#include <QTest>

// a door that keeps what is asked of it and answers as the test says
struct FakeDoor {
  QList<QByteArray> calls;            // "path body" of each call
  int listens = 0, stopped = 0;       // streams begun, streams let go
  DoorLook::Link::Answer answer;      // the last call's, not yet answered
  DoorLook::Link::Each each;          // the open stream's
  std::function<void()> ended;
  DoorLook::Link link() {
    DoorLook::Link l;
    l.call = [this](const QByteArray &path, const QByteArray &body, DoorLook::Link::Answer a) {
      calls << path + " " + body;
      answer = std::move(a);
    };
    l.listen = [this](DoorLook::Link::Each e, std::function<void()> end) -> std::shared_ptr<void> {
      ++listens;
      each = std::move(e);
      ended = std::move(end);
      return std::shared_ptr<void>(new int(0), [this](void *p) { ++stopped; delete static_cast<int *>(p); });
    };
    return l;
  }
};

class TstDoorLook : public QObject {
  Q_OBJECT
private slots:
  // At its start: the stream, then the state; the state's words taken. It asks nothing else of the door, ever: one
  // path, one body (the car's door carries her settings page for this alone).
  // the car's screen by the System UI's rule (Appearance.h), for her picture's edge: light and dark hold; auto, or not
  // yet told, follows day or night; dark until that is heard
  void theScreenIsTheSystemUisDayOrNight() {
    QCOMPARE(DoorLook::screenMode("light", "night"), QString("day"));
    QCOMPARE(DoorLook::screenMode("light", ""), QString("day"));
    QCOMPARE(DoorLook::screenMode("dark", "day"), QString("night"));
    QCOMPARE(DoorLook::screenMode("auto", "day"), QString("day"));
    QCOMPARE(DoorLook::screenMode("auto", "night"), QString("night"));
    QCOMPARE(DoorLook::screenMode("auto", ""), QString("night"));
    QCOMPARE(DoorLook::screenMode("", "day"), QString("day"));
    QCOMPARE(DoorLook::screenMode("", ""), QString("night"));
  }
  void itAsksTheStateAndNothingElse() {
    FakeDoor door;
    DoorLook look(door.link());
    QSignalSpy looked(&look, &DoorLook::lookChanged), sensed(&look, &DoorLook::daynightChanged);
    look.start();
    QCOMPARE(door.listens, 1);
    QCOMPARE(door.calls, QList<QByteArray>{"/api/appearance {\"do\":\"state\"}"});
    door.answer(true, R"({"choice":"light","daynight":""})");
    QCOMPARE(look.choice(), QByteArray("light"));
    QCOMPARE(look.daynight(), QByteArray()); // none heard: none said
    QCOMPARE(looked.count(), 1);
    QCOMPARE(sensed.count(), 0);
    door.each("ev", R"({"ev":"appearance","t":1,"choice":"light","daynight":"day"})");
    QCOMPARE(look.daynight(), QByteArray("day"));
    QCOMPARE(sensed.count(), 1);
    QCOMPARE(looked.count(), 1); // the same choice: not told again
    QCOMPARE(door.calls.size(), 1);
  }

  // Of her settings page's stream only "appearance" is hers here: another kind, another name, a word not theirs,
  // a body that is no JSON change nothing. CONTROL: an appearance event does.
  void itTakesOnlyAppearance() {
    FakeDoor door;
    DoorLook look(door.link());
    QSignalSpy looked(&look, &DoorLook::lookChanged), sensed(&look, &DoorLook::daynightChanged);
    look.start();
    door.each("ev", R"({"ev":"settings","choice":"dark","daynight":"night"})");
    door.each("state", R"({"ev":"appearance","choice":"dark","daynight":"night"})");
    door.each("ev", R"({"ev":"appearance","choice":"dim","daynight":"dusk"})");
    door.each("ev", "not json");
    QCOMPARE(looked.count() + sensed.count(), 0);
    QCOMPARE(look.choice(), QByteArray());
    door.each("ev", R"({"ev":"appearance","choice":"dark","daynight":"night"})");
    QCOMPARE(look.choice(), QByteArray("dark"));
    QCOMPARE(look.daynight(), QByteArray("night"));
  }

  // Its stream ended (her core restarted): the look is kept, it connects again after 0.5 s, doubling to 10 s while
  // nothing comes, back to 0.5 s once something does; each connection asks the state again.
  void itConnectsAgainAndKeepsTheLook() {
    FakeDoor door;
    DoorLook look(door.link());
    look.start();
    door.answer(true, R"({"choice":"dark","daynight":"night"})");
    door.ended();
    QCOMPARE(look.choice(), QByteArray("dark")); // kept
    QCOMPARE(look.daynight(), QByteArray("night"));
    QCOMPARE(door.listens, 1);
    QTRY_COMPARE_WITH_TIMEOUT(door.listens, 2, DoorLook::FirstMs + 400);
    QCOMPARE(door.stopped, 1); // the old stream let go
    QCOMPARE(door.calls.size(), 2);
    QCOMPARE(door.calls.last(), QByteArray("/api/appearance {\"do\":\"state\"}"));
    door.answer(false, {}); // no core yet
    door.ended();
    QCOMPARE(look.waitMs(), 4 * DoorLook::FirstMs); // 0.5 s, then 1 s waiting now, 2 s the next
    QTest::qWait(DoorLook::FirstMs + 100);
    QCOMPARE(door.listens, 2); // not yet: it waits 1 s now
    QTRY_COMPARE_WITH_TIMEOUT(door.listens, 3, 2 * DoorLook::FirstMs);
    door.answer(true, R"({"choice":"auto","daynight":"day"})");
    QCOMPARE(look.waitMs(), DoorLook::FirstMs); // something came
    QCOMPARE(look.choice(), QByteArray("auto"));
    QCOMPARE(look.daynight(), QByteArray("day"));
    for (int i = 0; i < 8; ++i) door.ended(); // the wait stops at 10 s
    QCOMPARE(look.waitMs(), DoorLook::MostMs);
  }
  // bugs.md #3 (bugfix, 28 December 2026): asked at her start, before her core's door was there, nothing came back and
  // nothing ended (her panel's port, beside it, said "no answer in 5 s"), so she never asked again: the look the person
  // chose in Settings was never heard. An ask unanswered for AnswerMs is a link that is not there: it connects again.
  void itConnectsAgainWhenItsAskIsNeverAnswered() {
    FakeDoor door;
    DoorLook look(door.link());
    look.start();
    QCOMPARE(door.listens, 1);
    QTest::qWait(DoorLook::AnswerMs - 500);
    QCOMPARE(door.listens, 1); // not before its time
    QTRY_COMPARE_WITH_TIMEOUT(door.listens, 2, 500 + DoorLook::FirstMs + 400);
    QCOMPARE(door.stopped, 1); // the silent stream let go
    QCOMPARE(door.calls.size(), 2);
    auto late = door.answer;
    door.answer(true, R"({"choice":"light","daynight":"day"})"); // this connection's
    QCOMPARE(look.choice(), QByteArray("light"));
    QTest::qWait(DoorLook::AnswerMs + 200);
    QCOMPARE(door.listens, 2); // answered: the link is there, its stream's end alone brings it again
  }
  void anAnswerOfAnOldConnectionIsNotTaken() { // one let go answers late: its look may be older than the next one's
    FakeDoor door;
    DoorLook look(door.link());
    look.start();
    auto first = door.answer;
    QTRY_COMPARE_WITH_TIMEOUT(door.listens, 2, DoorLook::AnswerMs + DoorLook::FirstMs + 400);
    door.answer(true, R"({"choice":"dark","daynight":"night"})");
    first(true, R"({"choice":"light","daynight":"day"})");
    QCOMPARE(look.choice(), QByteArray("dark"));
  }
};

QTEST_GUILESS_MAIN(TstDoorLook)
#include "tst_doorlook.moc"
