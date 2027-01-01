// tst_rings: her rings (rings.frag), drawn once into a texture that face.frag reads, are never stale and never black
// (revisor, 1 Jan 2027): another persona and back, another size, day and night, hidden and shown, and none at all.
// On a GPU only (offscreen, Qt's RHI): the software renderer runs no shader, and QtQuickTest's grabImage draws
// nothing there (white); QQuickView::grabWindow, as nina-car --shot, does. ctest's "rings", NINA_QT_GPU_TESTS.
// The texture is read through ShaderEffect's default shader, which draws its `source`, on a square beside her.
#include "fakeport.h"
#include "icons.h"
#include "presenter.h"
#include <QFile>
#include <QJsonDocument>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlExtensionPlugin>
#include <QQuickItem>
#include <QQuickView>
#include <QSGRendererInterface>
#include <QTest>
#include <algorithm>
#include <cmath>

#ifndef NINA_QT_SHARED_MODULE
Q_IMPORT_QML_PLUGIN(NinaPlugin)
#endif

namespace {
QJsonObject fixture(const char *name) {
  QFile f(QStringLiteral(FIXTURES) + "/" + name);
  return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject{};
}
constexpr int Side = 60, Step = 3;  // the texture read on a square of 60, every 3rd pixel
struct Rings {
  QSizeF size;
  QList<QColor> px;
};
}  // namespace

class TestRings : public QObject {
  Q_OBJECT
  FakePort *fake = nullptr;
  Presenter *presenter = nullptr;
  QQuickView *view = nullptr;
  QQuickItem *face = nullptr, *viewer = nullptr;

  QObject *child(const char *name) const { return face->findChild<QObject *>(name); }
  void frames() {  // a few frames drawn
    for (int i = 0; i < 4; ++i) {
      view->update();
      QTest::qWait(60);
    }
  }
  void ready() {
    QTRY_VERIFY_WITH_TIMEOUT(child("face")->property("status").toInt() == 1, 5000);  // Image.Ready
    QTRY_VERIFY_WITH_TIMEOUT(!face->property("swapping").toBool() && face->property("fade").toDouble() == 1, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(child("face-gl")->property("on").toBool(), 5000);
    viewer->setProperty("source", QVariant::fromValue(child("face-rings")));
    frames();
  }
  Rings rings() {
    const QImage img = view->grabWindow();
    const QPointF at = viewer->mapToScene(QPointF(0, 0));
    Rings r{qobject_cast<QQuickItem *>(child("face-gl"))->size(), {}};
    for (int y = 0; y < Side; y += Step)
      for (int x = 0; x < Side; x += Step) r.px.append(img.pixelColor(int(at.x()) + x, int(at.y()) + y));
    return r;
  }
  static double far(const Rings &a, const Rings &b) {
    double m = 0;
    for (qsizetype i = 0; i < a.px.size(); ++i)
      m = std::max({m, double(std::abs(a.px[i].redF() - b.px[i].redF())), double(std::abs(a.px[i].greenF() - b.px[i].greenF())),
                    double(std::abs(a.px[i].blueF() - b.px[i].blueF()))});
    return m;
  }
  static void drawn(const Rings &r, const QString &what) {  // her inside, the room outside
    const int n = Side / Step;
    const QColor mid = r.px[(n / 2) * n + n / 2], corner = r.px[0];
    QVERIFY2(mid.redF() > 0.9, qPrintable(what + ": her middle is her, " + QString::number(mid.redF())));
    QVERIFY2(corner.redF() < 0.1, qPrintable(what + ": the corner is not, " + QString::number(corner.redF())));
  }
  void look(const QString &artwork) {
    fake->push(QJsonObject{{"mood", QJsonObject{{"artwork", artwork}, {"mood", "bright"}, {"override", "bright"}}}});
    QTRY_COMPARE_WITH_TIMEOUT(presenter->property("look").toString(), artwork, 3000);
    QTRY_COMPARE_WITH_TIMEOUT(face->property("persona").toString(), artwork, 5000);
  }
  // a patch of her hair, away from her eyes and mouth: its mean brightness
  double patch() {
    const QImage img = view->grabWindow();
    double s = 0;
    int n = 0;
    const int x0 = int(face->width() * 0.5) - 10, y0 = int(face->height() * 0.2);
    for (int y = y0; y < y0 + 20; y += 2)
      for (int x = x0; x < x0 + 20; x += 2) {
        const QColor c = img.pixelColor(x, y);
        s += (c.redF() + c.greenF() + c.blueF()) / 3;
        ++n;
      }
    return s / n;
  }

private slots:
  void initTestCase() {
    fake = new FakePort(this);
    fake->setState(fixture("state.protojson.json"));
    fake->write(fixture("ascreen.protojson.json"), false);
    presenter = new Presenter(fake, QUrl::fromLocalFile(QString::fromUtf8(NINA_ASSETS_DIR) + "/"), this);
    Presenter::setInstance(presenter);
    presenter->start();
    view = new QQuickView;
    view->engine()->addImageProvider("icon", new Icons(QString::fromUtf8(NINA_ASSETS_DIR)));
    view->setColor(Qt::black);
    view->resize(820, 500);
    QQmlComponent c(view->engine());
    c.setData(R"(import QtQuick
import Nina
Item {
    width: 820; height: 500
    FaceView { objectName: "fv"; width: 370; height: 400; car: true; told: true; firstMs: 0; fadeMs: 30; holdMs: 0 }
    ShaderEffect { objectName: "viewer"; x: 440; width: 60; height: 60; property var source: null }
})", QUrl());
    auto *root = qobject_cast<QQuickItem *>(c.create());
    QVERIFY2(root, qPrintable(c.errorString()));
    view->setContent(QUrl(), &c, root);
    face = root->findChild<QQuickItem *>("fv");
    viewer = root->findChild<QQuickItem *>("viewer");
    view->show();
    QVERIFY(QTest::qWaitForWindowExposed(view));
    frames();
    if (view->rendererInterface()->graphicsApi() == QSGRendererInterface::Software) QSKIP("no GPU: the software renderer runs no shader");
  }
  void cleanupTestCase() { delete view; }

  void anotherPersonaAndBack() {
    ready();
    const QString mine = face->property("persona").toString();
    QString other;
    for (const QVariant &p : face->property("personas").toList())
      if (p.toString() != mine) { other = p.toString(); break; }
    const Rings a = rings();
    drawn(a, mine);
    look(other);
    ready();
    const Rings b = rings();
    drawn(b, other);
    QVERIFY2(far(a, b) > 0.2, qPrintable(QString("another persona, other rings: %1").arg(far(a, b))));
    look(mine);
    ready();
    const Rings c = rings();
    QVERIFY2(far(a, c) < 0.02, qPrintable(QString("hers again, her rings: %1").arg(far(a, c))));
  }

  void sizeAndDayAndNight() {
    ready();
    const Rings a = rings();
    const struct { int w, h; const char *what; } sizes[] = {{370, 200, "folded"}, {800, 480, "a full page"}, {370, 400, "her quarter again"}};
    for (const auto &s : sizes) {
      face->setSize(QSizeF(s.w, s.h));
      ready();
      const Rings r = rings();
      QCOMPARE(r.size, qobject_cast<QQuickItem *>(child("face-rings"))->property("sourceItem").value<QQuickItem *>()->size());
      drawn(r, s.what);
      if (QSizeF(s.w, s.h) != QSizeF(370, 400))  // drawn again for it: her film is cut otherwise, her rings lie otherwise
        QVERIFY2(far(a, r) > 0.05, qPrintable(QString("%1: its own rings, %2").arg(s.what).arg(far(a, r))));
    }
    QVERIFY2(far(a, rings()) < 0.02, "the same size again: the same rings");
    const QString was = presenter->screenMode();
    presenter->setScreenMode(face->property("day").toBool() ? "night" : "day");
    ready();
    QVERIFY2(far(a, rings()) < 0.02, "day or night: no colour in the rings");
    presenter->setScreenMode(was);
  }

  void hiddenAndShown() {
    ready();
    const Rings a = rings();
    view->hide();
    QTest::qWait(200);
    view->show();
    QVERIFY(QTest::qWaitForWindowExposed(view));
    face->setVisible(false);
    frames();
    face->setVisible(true);
    ready();
    const Rings b = rings();
    drawn(b, "shown again");
    QVERIFY2(far(a, b) < 0.02, qPrintable(QString("the same rings: %1").arg(far(a, b))));
  }

  // none (not drawn yet, or lost with the graphics): her without rim, glow and shadow, never black, never her rim over
  // all of her
  void noRingsIsHerWithoutThem() {
    ready();
    QObject *map = child("face-rings");
    const QVariant source = map->property("sourceItem");
    const double with = patch();
    map->setProperty("sourceItem", QVariant::fromValue<QQuickItem *>(nullptr));
    frames();
    const double without = patch();
    map->setProperty("sourceItem", source);
    QVERIFY2(without > 0.02, qPrintable(QString("not black: %1").arg(without)));
    QVERIFY2(std::abs(without - with) < 0.05, qPrintable(QString("her as with her rings, no rim over her: %1 against %2").arg(without).arg(with)));
  }
};

QTEST_MAIN(TestRings)
#include "tst_rings.moc"
