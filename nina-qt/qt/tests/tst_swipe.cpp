// The swipe that moves a border of the car's screen (gesture/Swipe.h), as the car's shell and her window have it: two
// fingers, or Ctrl and a drag of the mouse. A machine that is behind gives few of the frames between, or late ones.
#include "Swipe.h"
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>

using Steps = QList<QPair<int, int>>;

static int stale = 0; // Qt's word for a movement that comes after its fingers were told gone
static void heard(QtMsgType, const QMessageLogContext &, const QString &text) {
  if (text.contains("not in activePoints")) ++stale;
  else fprintf(stderr, "%s\n", qPrintable(text));
}

// what lies under the fingers
class Under : public QQuickItem {
public:
  int pressed = 0, moved = 0, released = 0, gone = 0, clicks = 0;
  Under(QQuickItem *parent) : QQuickItem(parent) {
    setSize(parent->size());
    setAcceptTouchEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton);
  }
  void touchEvent(QTouchEvent *e) override {
    if (e->type() == QEvent::TouchBegin) ++pressed;
    else if (e->type() == QEvent::TouchEnd) ++released;
    else if (e->type() == QEvent::TouchCancel) ++gone;
    else ++moved;
    e->accept();
  }
  void touchUngrabEvent() override {}
  void mousePressEvent(QMouseEvent *e) override { ++clicks; e->accept(); }
};

class Window : public QQuickWindow {
public:
  Steps steps;
  ivx::Swipe swipe{this, [this](QPointF p) { return p.x() < width() / 2 ? 0 : p.x() < width() * 0.9 ? 1 : -1; }, [this](int w, int way) { steps << qMakePair(w, way); }};
  bool event(QEvent *e) override { return swipe.takes(e) || QQuickWindow::event(e); }
};

class TstSwipe : public QObject {
  Q_OBJECT
  std::unique_ptr<QPointingDevice> screen{QTest::createTouchDevice()};
  std::unique_ptr<Window> w;
  Under *under = nullptr;

  // two fingers from a and b, by so much, in so many frames between; the last movement may come with the lifting only
  void swipe(QPoint a, QPoint b, QPoint wayA, QPoint wayB, int frames, bool lastWithLift = false, int pause = 0) {
    QTest::touchEvent(w.get(), screen.get()).press(0, a).press(1, b);
    for (int i = 1; i <= frames; ++i) {
      if (lastWithLift && i == frames) break;
      QTest::touchEvent(w.get(), screen.get()).move(0, a + wayA * i / frames).move(1, b + wayB * i / frames);
      if (pause) QTest::qWait(pause);
    }
    QTest::touchEvent(w.get(), screen.get()).release(0, a + wayA).release(1, b + wayB);
  }
  const Steps right{{0, 1}}, left{{0, -1}}, none;

private slots:
  void init() {
    stale = 0;
    w = std::make_unique<Window>();
    w->resize(1280, 400);
    under = new Under(w->contentItem());
    under->setSize({1280, 400});
    w->show();
    QVERIFY(QTest::qWaitForWindowExposed(w.get()));
  }

  void fewAndLateFrames_data() {
    QTest::addColumn<int>("frames");
    QTest::addColumn<bool>("lastWithLift");
    QTest::addColumn<int>("pause");
    for (int frames : {1, 2, 3, 13})
      for (bool lift : {false, true})
        for (int pause : {0, 20, 120}) {
          if (pause == 120 && frames == 13) continue; // no swipe takes so long
          QTest::addRow("%d frames%s, %d ms apart", frames, lift ? ", the last as they are lifted" : "", pause) << frames << lift << pause;
        }
  }
  void fewAndLateFrames() {
    QFETCH(int, frames);
    QFETCH(bool, lastWithLift);
    QFETCH(int, pause);
    for (int i = 0; i < 6; ++i) { // one right after the other: each is seen, none twice
      swipe({200, 130}, {200, 270}, {140, 5}, {130, 0}, frames, lastWithLift, pause);
      QCOMPARE(w->steps, right);
      w->steps.clear();
      swipe({300, 130}, {300, 270}, {-140, 5}, {-130, 0}, frames, lastWithLift, pause);
      QCOMPARE(w->steps, left);
      w->steps.clear();
    }
    QTest::qWait(60); // a frame: what Qt holds back comes now
    QCOMPARE(under->pressed, 12);
    QCOMPARE(under->gone, 24); // whatever they had touched is told, of each finger, and gets no lifting of theirs
    QCOMPARE(under->released, 0);
  }

  // Between two frames Qt holds the movement back: told gone after it, not before.
  void noMovementAfterGone_data() {
    QTest::addColumn<int>("pause");
    QTest::newRow("frames between") << 16;
    QTest::newRow("no frame from the first finger to the last") << 0;
  }
  void noMovementAfterGone() {
    QFETCH(int, pause);
    const auto before = qInstallMessageHandler(heard);
    for (int i = 0; i < 5; ++i) swipe({200, 130}, {200, 270}, {140, 5}, {130, 0}, 13, false, pause);
    QTest::qWait(60);
    qInstallMessageHandler(before);
    QCOMPARE(w->steps.size(), 5);
    QCOMPARE(under->gone, 10);
    QCOMPARE(stale, 0);
  }

  // What was under a swipe is let go of at once, and takes the next press: it would stay pressed for good if it saw a finger
  // after it was told gone.
  void theNextPressIsTaken_data() { fewAndLateFrames_data(); }
  void theNextPressIsTaken() {
    QFETCH(int, frames);
    QFETCH(bool, lastWithLift);
    QFETCH(int, pause);
    QQmlEngine engine;
    QQmlComponent c(&engine);
    c.setData("import QtQuick\nMouseArea { width: 1280; height: 400; property int clicks: 0; property int lost: 0; onClicked: ++clicks; onCanceled: ++lost }", {});
    std::unique_ptr<QObject> made(c.create());
    auto *area = qobject_cast<QQuickItem *>(made.get());
    QVERIFY(area);
    area->setParentItem(w->contentItem());
    for (int i = 1; i <= 4; ++i) {
      swipe({200, 130}, {200, 270}, {140, 5}, {130, 0}, frames, lastWithLift, pause);
      QVERIFY(!area->property("pressed").toBool());
      QCOMPARE(area->property("lost").toInt(), i);
      QTest::mouseClick(w.get(), Qt::LeftButton, {}, {200, 200});
      QCOMPARE(area->property("clicks").toInt(), i);
    }
    QCOMPARE(under->clicks, 0);
  }

  void saidWhenTheLastIsLifted() {
    const QPoint a(200, 130), b(200, 270), way(120, 0);
    QTest::touchEvent(w.get(), screen.get()).press(0, a);
    QTest::touchEvent(w.get(), screen.get()).press(1, b).stationary(0);
    QTest::touchEvent(w.get(), screen.get()).move(0, a + way).move(1, b + way);
    QTest::touchEvent(w.get(), screen.get()).release(0, a + way).stationary(1);
    QCOMPARE(w->steps, none);
    QTest::touchEvent(w.get(), screen.get()).release(1, b + way);
    QCOMPARE(w->steps, right);
  }

  void whatIsNone() {
    swipe({200, 150}, {260, 150}, {-120, 0}, {120, 0}, 4); // a zoom
    swipe({200, 150}, {260, 150}, {60, 100}, {60, 100}, 4); // down
    swipe({200, 150}, {200, 250}, {40, 0}, {40, 0}, 4); // not far enough
    swipe({600, 150}, {700, 150}, {120, 0}, {120, 0}, 4); // over two windows
    swipe({1200, 150}, {1200, 250}, {-120, 0}, {-120, 0}, 4); // over none
    QTest::touchEvent(w.get(), screen.get()).press(0, QPoint(200, 150)); // one finger
    QTest::touchEvent(w.get(), screen.get()).move(0, QPoint(400, 150));
    QTest::touchEvent(w.get(), screen.get()).release(0, QPoint(400, 150));
    const QPoint way(120, 0); // three
    QTest::touchEvent(w.get(), screen.get()).press(0, QPoint(200, 100)).press(1, QPoint(200, 200)).press(2, QPoint(200, 300));
    QTest::touchEvent(w.get(), screen.get()).move(0, QPoint(200, 100) + way).move(1, QPoint(200, 200) + way).move(2, QPoint(200, 300) + way);
    QTest::touchEvent(w.get(), screen.get()).release(0, QPoint(200, 100) + way).release(1, QPoint(200, 200) + way).release(2, QPoint(200, 300) + way);
    QTest::qWait(40);
    QCOMPARE(w->steps, none);
    QCOMPARE(under->gone, 0);
    QCOMPARE(under->released, 7);
    swipe({200, 130}, {200, 270}, {140, 5}, {130, 0}, 4); // and the next is seen
    QCOMPARE(w->steps, right);
  }

  void ctrlAndADrag() {
    const auto drag = [&](QPoint from, QPoint to, Qt::KeyboardModifiers held, int frames) {
      QTest::mousePress(w.get(), Qt::LeftButton, held, from);
      for (int i = 1; i <= frames; ++i) {
        const QPoint at = from + (to - from) * i / frames;
        QMouseEvent move(QEvent::MouseMove, at, w->mapToGlobal(at), Qt::NoButton, Qt::LeftButton, held);
        QCoreApplication::sendEvent(w.get(), &move);
      }
      QTest::mouseRelease(w.get(), Qt::LeftButton, held, to);
    };
    for (int frames : {0, 1, 12}) { // 0: only its press and its release came
      drag({200, 130}, {300, 140}, Qt::ControlModifier, frames);
      drag({800, 130}, {700, 140}, Qt::ControlModifier, frames);
      QCOMPARE(w->steps, (Steps{{0, 1}, {1, -1}}));
      w->steps.clear();
    }
    QCOMPARE(under->clicks, 0); // it clicks nothing on its way
    drag({200, 130}, {205, 130}, Qt::ControlModifier, 1);
    drag({200, 130}, {220, 300}, Qt::ControlModifier, 4);
    QCOMPARE(w->steps, none);
    drag({200, 130}, {400, 130}, Qt::NoModifier, 4); // the mouse's own
    drag({200, 130}, {400, 130}, Qt::ControlModifier | Qt::ShiftModifier, 4);
    QCOMPARE(w->steps, none);
    QCOMPARE(under->clicks, 2);
  }
};

int main(int argc, char **argv) {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  QGuiApplication app(argc, argv);
  TstSwipe t;
  return QTest::qExec(&t, argc, argv);
}
#include "tst_swipe.moc"
