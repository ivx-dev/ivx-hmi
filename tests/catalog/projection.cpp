// The catalog's Projection: a phone's picture from a frame socket, only in a full face and only of its generation; the
// touches on it, scaled and stamped. A stand-in frame source plays the bridge (the Android Auto plugin's bridge/FRAMES.md).
#include "FrameSource.h"
#include "Registry.h"
#include <QDir>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSocketNotifier>
#include <QTest>
#include <cstdio>
#include <dirent.h>
#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define CHECK(condition) do { if (!(condition)) { \
    qCritical() << "Failed at" << __LINE__ << #condition; return 1; \
} } while (false)

struct Model : QObject {
    Q_OBJECT
    Q_PROPERTY(bool available MEMBER available NOTIFY changed)
    Q_PROPERTY(QString link MEMBER link NOTIFY changed)
    Q_PROPERTY(quint64 revision MEMBER revision NOTIFY changed)
public:
    bool available = true;
    QString link = "up";
    quint64 revision = 1;
    Q_INVOKABLE bool call(const QString&, const QVariantMap&, const QJSValue&) { return false; }
signals:
    void changed();
};

static int descriptors() {   // QDir's filters leave out a memfd's link
    int n = 0;
    if (DIR* d = opendir("/proc/self/fd")) {
        while (readdir(d)) ++n;
        closedir(d);
    }
    return n;
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    ivx::Registry core;  // brings the module
    QQmlEngine engine;
    QQuickWindow window;
    window.setColor("#0b0d10");
    window.resize(1300, 940);
    Model model;
    const auto given = QVariant::fromValue<QObject*>(&model);
    const std::string run = qEnvironmentVariable("RUN", QDir::tempPath()).toStdString();
    Source source(run + "/frames.sock");

    // A plugin's full face, and its card, each with a Projection on the same socket
    QQmlComponent around(&engine);
    around.loadFromModule("IVX.Catalog", "Frame");
    struct Kept : std::vector<std::unique_ptr<QObject>> {   // a frame goes before its content
        ~Kept() { while (!empty()) pop_back(); }
    } keep;
    const auto face = [&](const char* kind, QPointF at, QSizeF size, const char* body) -> QQuickItem* {
        QQmlComponent content(&engine);
        content.setData(QByteArray("import IVX.Catalog\nContent {\n") + body + "\n}", QUrl());
        auto* made = qobject_cast<QQuickItem*>(content.createWithInitialProperties({{"model", given}}));
        if (!made) qCritical() << content.errorString();
        keep.emplace_back(made);
        auto* frame = qobject_cast<QQuickItem*>(around.createWithInitialProperties({{"plugin", "aa"}, {"title", "Android Auto"}, {"icon", "phone"},
                                                                                   {"kind", kind}, {"model", given}, {"content", QVariant::fromValue(made)},
                                                                                   {"headless", true}, {"edge", true}}));
        if (!frame) qCritical() << around.errorString();
        keep.emplace_back(frame);
        frame->setParentItem(window.contentItem());
        frame->setPosition(at);
        frame->setSize(size);
        return frame;
    };
    const QByteArray socket = QByteArray::fromStdString(source.path);
    auto* full = face("full", {10, 10}, {1280, 520},
                      "Projection { objectName: 'full'; width: parent.width; height: 400; socket: '" + socket + "'; generation: 1 }");
    auto* card = face("card", {10, 560}, {632, 200},
                      "line: 'Phone'\nProjection { objectName: 'card'; width: parent.width; height: 120; socket: '" + socket + "'; generation: 1 }");
    window.show();
    CHECK(QTest::qWaitForWindowExposed(&window));
    const auto find = [&](QQuickItem* in, const QString& name) {
        std::function<QQuickItem*(QQuickItem*)> look = [&](QQuickItem* at) -> QQuickItem* {
            if (at->objectName() == name) return at;
            for (auto* child : at->childItems())
                if (auto* found = look(child)) return found;
            return nullptr;
        };
        return look(in);
    };
    auto *projection = find(full, "full"), *surface = find(full, "full.surface"), *small = find(card, "card.surface");
    CHECK(projection && surface && small);
    const auto colourAt = [&](QQuickItem* item, QPointF at) { return window.grabWindow().pixel(item->mapToScene(at).toPoint()) & 0xffffff; };
    const auto middle = [&](QQuickItem* item) { return QPointF(item->width() / 2, item->height() / 2); };
    const auto shot = [&](const char* name) {
        QTest::qWait(100);
        if (const auto out = qEnvironmentVariable("OUT"); !out.isEmpty()) window.grabWindow().save(out + "/projection-" + name + ".png");
    };

    CHECK(QTest::qWaitFor([&] { return source.view >= 0; }, 2000));
    QTest::qWait(600);
    CHECK(source.accepted == 1);   // the card never connected
    CHECK(source.frame(1, 0xd03020));
    CHECK(QTest::qWaitFor([&] { return projection->property("showing").toBool(); }, 2000));
    CHECK(colourAt(surface, middle(surface)) == 0xd03020);
    CHECK(projection->property("picture").toSize() == QSize(1280, 400));
    CHECK(!small->property("showing").toBool() && !small->property("connected").toBool());
    CHECK(source.picture(1));
    shot("full");
    std::puts("PASS PR-01 the frames of its generation are shown in a full face; the card does not connect (AA-T01)");

    // A full face that becomes a card: within a tick, nothing shown and the socket closed
    full->setProperty("kind", "card");
    CHECK(QTest::qWaitFor([&] { return !surface->property("connected").toBool(); }, 1000));
    CHECK(!projection->property("showing").toBool() && colourAt(surface, middle(surface)) != 0xd03020);
    int was = source.accepted;
    full->setProperty("kind", "full");
    CHECK(QTest::qWaitFor([&] { return source.accepted == was + 1; }, 1000));
    // A plugin's simple face is no full face either
    full->setProperty("simple", true);
    CHECK(QTest::qWaitFor([&] { return !surface->property("connected").toBool(); }, 1000));
    was = source.accepted;
    full->setProperty("simple", false);
    CHECK(QTest::qWaitFor([&] { return source.accepted == was + 1; }, 1000));
    std::puts("PASS PR-02 never in a card or a simple face: a face that becomes one closes its socket and shows nothing");

    // A new session: the old picture goes at once, frames of the old generation are not shown, the new ones are
    CHECK(source.frame(1, 0xd03020) && QTest::qWaitFor([&] { return projection->property("showing").toBool(); }, 1000));
    projection->setProperty("generation", 2);
    CHECK(!projection->property("showing").toBool());
    const int droppedBefore = surface->property("dropped").toInt();
    CHECK(source.frame(1, 0x20d030));
    CHECK(QTest::qWaitFor([&] { return surface->property("dropped").toInt() == droppedBefore + 1; }, 1000));
    QTest::qWait(100);
    CHECK(!projection->property("showing").toBool() && colourAt(surface, middle(surface)) != 0x20d030);
    CHECK(source.frame(2, 0x3050e0) && QTest::qWaitFor([&] { return projection->property("showing").toBool(); }, 1000));
    CHECK(colourAt(surface, middle(surface)) == 0x3050e0);
    projection->setProperty("generation", 0);
    CHECK(source.frame(0, 0x20d030));
    QTest::qWait(200);
    CHECK(!projection->property("showing").toBool());   // no session: nothing, even of "generation 0"
    projection->setProperty("generation", 2);
    std::puts("PASS PR-03 frames of another generation are not shown, and the old picture goes with its session (CON-T08)");

    // Touches: in the item's units across the picture, stamped with the generation shown; none beside it or while nothing shows
    projection->setProperty("height", 520);   // the picture, 1280 by 400, now has 60 above and below it
    CHECK(source.frame(2, 0x3050e0) && QTest::qWaitFor([&] { return projection->property("showing").toBool(); }, 1000));
    QTest::qWait(100);
    CHECK(surface->size() == QSizeF(1280, 520));   // the whole face: the numbers below are of it
    const QRectF drawn = surface->mapRectToScene(QRectF(0, 60, 1280, 400));
    CHECK(colourAt(surface, {640, 30}) != 0x3050e0 && colourAt(surface, {640, 70}) == 0x3050e0);   // fitted, not stretched
    CHECK(source.picture(2));
    shot("fitted");
    std::unique_ptr<QPointingDevice> screen(QTest::createTouchDevice());
    source.touches.clear();
    const QPoint a = (drawn.topLeft() + QPointF(320, 100)).toPoint(), b = (drawn.topLeft() + QPointF(960, 300)).toPoint();
    QTest::touchEvent(&window, screen.get()).press(0, a);
    QTest::touchEvent(&window, screen.get()).stationary(0).press(1, b);
    QTest::touchEvent(&window, screen.get()).move(0, a + QPoint(10, 0)).stationary(1);
    QTest::touchEvent(&window, screen.get()).stationary(0).release(1, b);
    QTest::touchEvent(&window, screen.get()).release(0, a + QPoint(10, 0));
    CHECK(QTest::qWaitFor([&] { return source.touches.size() >= 5; }, 1000));
    const auto said = [&](size_t i) {
        const auto& t = source.touches[i];
        return QString("%1 %2 %3,%4 g%5").arg(t["action"].toString()).arg(t["pointer"].toInt()).arg(t["x"].toInt()).arg(t["y"].toInt()).arg(t["generation"].toInt());
    };
    // y: (100 + 60 - 60) of 400 drawn, in 520 of the item's height
    CHECK(said(0) == "down 0 320,130 g2");
    CHECK(said(1) == "pointer_down 1 960,390 g2");
    CHECK(said(2) == "move 0 330,130 g2");
    CHECK(said(3) == "pointer_up 1 960,390 g2");
    CHECK(said(4) == "up 0 330,130 g2" && source.touches.size() == 5);
    source.touches.clear();
    const QPoint beside = surface->mapToScene(QPointF(640, 20)).toPoint();
    QTest::touchEvent(&window, screen.get()).press(0, beside);
    QTest::touchEvent(&window, screen.get()).release(0, beside);
    QTest::mouseClick(&window, Qt::LeftButton, {}, (drawn.topLeft() + QPointF(640, 200)).toPoint());
    CHECK(QTest::qWaitFor([&] { return source.touches.size() >= 2; }, 1000));
    CHECK(said(0) == "down 0 640,260 g2" && said(1) == "up 0 640,260 g2" && source.touches.size() == 2);   // the mouse is finger 0
    source.touches.clear();
    projection->setProperty("generation", 3);   // nothing shows
    QTest::touchEvent(&window, screen.get()).press(0, a);
    QTest::touchEvent(&window, screen.get()).release(0, a);
    QTest::qWait(200);
    CHECK(source.touches.empty());
    projection->setProperty("generation", 2);
    projection->setProperty("height", 400);
    std::puts("PASS PR-04 touches are scaled to the item across the picture and stamped with the generation shown; none beside it or while nothing shows");

    // The socket closed mid-session, by the bridge and by the view: the next frames come again
    CHECK(source.frame(2, 0x3050e0) && QTest::qWaitFor([&] { return projection->property("showing").toBool(); }, 1000));
    source.drop();
    CHECK(QTest::qWaitFor([&] { return !surface->property("connected").toBool(); }, 1000));
    CHECK(!projection->property("showing").toBool());
    CHECK(QTest::qWaitFor([&] { return source.view >= 0; }, 2000));   // tried again (drop() left none)
    CHECK(source.frame(2, 0xe0c020) && QTest::qWaitFor([&] { return projection->property("showing").toBool(); }, 1000));
    CHECK(colourAt(surface, middle(surface)) == 0xe0c020);
    const int accepted = source.accepted;
    projection->setProperty("socket", "");
    CHECK(QTest::qWaitFor([&] { return source.view < 0 || !surface->property("connected").toBool(); }, 1000));
    CHECK(!projection->property("showing").toBool());
    projection->setProperty("socket", QString::fromStdString(source.path));
    CHECK(QTest::qWaitFor([&] { return source.accepted == accepted + 1 && source.view >= 0; }, 2000));
    CHECK(source.frame(2, 0x30c0c0) && QTest::qWaitFor([&] { return projection->property("showing").toBool(); }, 1000));
    CHECK(colourAt(surface, middle(surface)) == 0x30c0c0);
    std::puts("PASS PR-05 a socket closed mid-session, by either side, is opened again and the next frames are shown");

    // What it cannot take is dropped, and the socket stays; NV12 and a lent buffer are shown; no descriptor is kept
    int dropped = surface->property("dropped").toInt();
    CHECK(source.frame(2, 0x20d030, 1280, 400, "BGRx", "memfd", 4096));   // says more than it has
    CHECK(source.frame(2, 0x20d030, 1280, 400, "YUY2"));
    CHECK(source.frame(2, 0x20d030, 1280, 400, "BGRx", "shm"));
    CHECK(source.frame(2, 0x20d030, 0, 400));
    CHECK(QTest::qWaitFor([&] { return surface->property("dropped").toInt() == dropped + 4; }, 1000));
    CHECK(surface->property("connected").toBool() && colourAt(surface, middle(surface)) == 0x30c0c0);
    CHECK(source.frame(2, 0x2080e0, 1280, 400, "NV12"));
    const auto near = [](QRgb a, QRgb b) { return std::abs(qRed(a) - qRed(b)) <= 6 && std::abs(qGreen(a) - qGreen(b)) <= 6 && std::abs(qBlue(a) - qBlue(b)) <= 6; };
    if (!QTest::qWaitFor([&] { return near(colourAt(surface, middle(surface)), 0x2080e0); }, 1000))
        qCritical() << "NV12 shown as" << Qt::hex << colourAt(surface, middle(surface));
    CHECK(near(colourAt(surface, middle(surface)), 0x2080e0));   // within YUV's rounding
    CHECK(source.frame(2, 0xc04080, 1280, 400, "BGRx", "dmabuf"));   // a memfd in its place: the copy is what is checked here
    CHECK(QTest::qWaitFor([&] { return colourAt(surface, middle(surface)) == 0xc04080; }, 1000));
    const int open = descriptors();
    for (int i = 0; i < 40; ++i) source.frame(2, i % 2 ? 0x3050e0 : 0xd03020), QTest::qWait(10);
    QTest::qWait(200);
    CHECK(surface->property("taken").toInt() > 40 && descriptors() <= open);
    std::puts("PASS PR-06 a frame it cannot take is dropped and the socket stays; NV12 and a lent buffer are shown; no descriptor is kept");

    CHECK(source.picture(2));
    // The crop: only the video less its margins is shown, at its own size; in NV12 too; a crop beyond the picture is dropped
    const auto onlyBlue = [&] {
        return near(colourAt(surface, {640, 3}), 0x2050d0) && near(colourAt(surface, {640, surface->height() - 3}), 0x2050d0);
    };
    CHECK(source.banded(2, 0x2050d0) && QTest::qWaitFor([&] { return projection->property("picture").toSize() == QSize(1280, 400); }, 1000));
    CHECK(QTest::qWaitFor(onlyBlue, 1000));
    CHECK(source.frame(2, 0x30c0c0) && QTest::qWaitFor([&] { return projection->property("picture").toSize() == QSize(1280, 400) && colourAt(surface, middle(surface)) == 0x30c0c0; }, 1000));
    CHECK(source.banded(2, 0x2050d0, {0, 160, 1280, 400}, true) && QTest::qWaitFor(onlyBlue, 1000));   // NV12
    dropped = surface->property("dropped").toInt();
    CHECK(source.banded(2, 0x2050d0, {0, 400, 1280, 400}));   // beyond the picture's 720 rows
    CHECK(source.banded(2, 0x2050d0, {0, 161, 1280, 400}, true));   // NV12 on an odd row
    CHECK(QTest::qWaitFor([&] { return surface->property("dropped").toInt() == dropped + 2; }, 1000));
    std::puts("PASS PR-07 only the frame's crop is shown, at its own size, in BGRx and NV12; a crop beyond the picture is dropped");

    shot("full-and-card");
    return 0;
}

#include "projection.moc"
