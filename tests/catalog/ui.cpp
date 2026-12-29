// The catalog's elements and the frame: what each shows and says. SHEET.qml has every one.
#include "FrameSource.h"
#include "Registry.h"
#include <QDir>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>
#include <cstdio>

#define CHECK(condition) do { if (!(condition)) { \
    qCritical() << "Failed at" << __LINE__ << #condition; return 1; \
} } while (false)

struct Model : QObject {
    Q_OBJECT
    Q_PROPERTY(bool available MEMBER available NOTIFY changed)
    Q_PROPERTY(QString link MEMBER link NOTIFY changed)
public:
    bool available = true;
    QString link = "up";
    bool typing = true;
    Q_PROPERTY(bool typing MEMBER typing NOTIFY changed)
    quint64 revision = 1;
    // What SettingsView.h answers for a plugin with a setting of each kind.
    QVariantMap values{{"unit", "KM"}, {"loud", false}, {"far", 40}, {"place", "Bern"}, {"feed", ""}};
    QVariantMap last;
    QString wrong;
    bool answers = true;
    Q_PROPERTY(quint64 revision MEMBER revision NOTIFY changed)
    Q_INVOKABLE bool call(const QString& operation, const QVariantMap& arguments, const QJSValue& answer) {
        last = arguments;
        if (operation == "settings_set" && wrong.isEmpty())
            for (const auto& key : arguments.keys()) values[key] = arguments[key];
        const QVariantMap kinds{{"unit", QVariantMap{{"kind", "choice"}, {"options", QStringList{"KM", "MILES"}}}},
                                {"loud", QVariantMap{{"kind", "toggle"}}},
                                {"far", QVariantMap{{"kind", "number"}, {"min", 0}, {"max", 100}, {"step", 0}, {"default", 10}}},
                                {"place", QVariantMap{{"kind", "text"}}}, {"feed", QVariantMap{{"kind", "url"}}}};
        QVariantMap all;
        for (const auto& key : kinds.keys()) {
            auto one = kinds[key].toMap();
            one["value"] = values[key];
            all[key] = one;
        }
        const QVariantMap reply{{"settings", all}, {"set_back", QStringList{"place"}}, {"done", wrong.isEmpty()}, {"wrong", wrong}};
        QTimer::singleShot(0, this, [this, answer, reply] {
            answer.call({answers, qjsEngine(this) ? qjsEngine(this)->toScriptValue(reply) : QJSValue()});
        });
        return true;
    }
signals:
    void changed();
};

static QStringList warnings;

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    CHECK(argc == 2);
    ivx::Registry core;  // brings the module
    qInstallMessageHandler([](QtMsgType type, const QMessageLogContext&, const QString& text) {
        if (type != QtDebugMsg && type != QtInfoMsg) warnings << text;
        std::fprintf(stderr, "%s\n", qPrintable(text));
    });
    QQmlEngine engine;
    QQuickWindow window;
    window.setColor("#0b0d10");
    window.resize(960, 1000);
    Model model;
    QQmlComponent sheet(&engine, QUrl::fromLocalFile(QFileInfo(argv[1]).absoluteFilePath())), around(&engine);
    around.loadFromModule("IVX.Catalog", "Frame");
    const auto given = QVariant::fromValue<QObject*>(&model);
    Source frames(qEnvironmentVariable("RUN", QDir::tempPath()).toStdString() + "/sheet-frames.sock");
    std::unique_ptr<QObject> made(sheet.createWithInitialProperties({{"model", given}, {"frames", QString::fromStdString(frames.path)}}));
    auto* content = qobject_cast<QQuickItem*>(made.get());
    if (!content) qCritical() << sheet.errorString();
    CHECK(content);
    const QStringList scene{"qrc:/qt/qml/IVX/Catalog/scenes/music/1.webp", "qrc:/qt/qml/IVX/Catalog/scenes/music/2.webp"};
    std::unique_ptr<QObject> framed(around.createWithInitialProperties({{"plugin", "x"}, {"title", "Every <i>element</i>"}, {"icon", "none such"}, {"kind", "full"},
                                                                      {"model", given}, {"content", QVariant::fromValue(content)}, {"scene", scene}}));
    auto* frame = qobject_cast<QQuickItem*>(framed.get());
    if (!frame) qCritical() << around.errorString();
    CHECK(frame);
    frame->setParentItem(window.contentItem());
    frame->setPosition({10, 10});
    frame->setSize({940, 980});
    window.show();
    CHECK(QTest::qWaitForWindowExposed(&window));

    const auto item = [&](const char* name) {
        auto* in = content->findChild<QQuickItem*>(name);
        return in ? in : frame->findChild<QQuickItem*>(name);
    };
    const auto visual = [&](const QString& name, QQuickItem* in = nullptr) {  // a Repeater's items are nobody's QObject children
        std::function<QQuickItem*(QQuickItem*)> look = [&](QQuickItem* at) -> QQuickItem* {
            if (at->objectName() == name) return at;
            for (auto* child : at->childItems())
                if (auto* found = look(child)) return found;
            return nullptr;
        };
        return look(in ? in : frame);
    };
    const auto click = [&](const QString& name, qreal part = 0.5) {
        auto* at = visual(name);
        if (!at) qFatal("no %s", qPrintable(name));
        content->setProperty("last", "");
        QTest::mouseClick(&window, Qt::LeftButton, {}, at->mapToScene(QPointF(at->width() * part, at->height() / 2)).toPoint());
        return content->property("last").toString();
    };
    const auto shot = [&](const char* name) {
        QTest::qWait(100);
        if (const auto out = qEnvironmentVariable("OUT"); !out.isEmpty()) window.grabWindow().save(out + "/catalog-" + name + ".png");
    };
    QTest::qWait(100);
    shot("sheet");
    {   // Day and night (ivx-docs IVX-HMI-DAY): the catalog's palette is its Look's `mode`, which IVI Core sets as the shell says it.
        auto* look = engine.singletonInstance<QObject*>("IVX.Catalog", "Look");
        CHECK(look && look->property("mode") == "night" && frame->property("color").value<QColor>() == QColor("#002b36"));
        look->setProperty("mode", "day");
        CHECK(frame->property("color").value<QColor>() == QColor("#fdf6e3") && look->property("text").value<QColor>() == QColor("#073642"));
        CHECK(!visual("x.fade"));     // a card's picture is not faded into the ground (only her own picture is: nina-qt)
        window.setColor(look->property("ground").value<QColor>());
        shot("sheet-day");
        look->setProperty("mode", "night");
        window.setColor("#0b0d10");
        CHECK(frame->property("color").value<QColor>() == QColor("#002b36"));
        std::puts("PASS CA-11 the catalog in both palettes: its Look's mode, day or night, and no fade under a card's picture");
    }
    {   // Words on the picture are light with a dark edge in both modes; on a fill, and with no picture, they have the mode's ink.
        auto* look = engine.singletonInstance<QObject*>("IVX.Catalog", "Look");
        const auto inks = [&](const QString& name) {     // of every text seen in it
            QStringList all;
            const std::function<void(QQuickItem*)> read = [&](QQuickItem* at) {
                if (at->property("styleColor").isValid() && at->isVisible())
                    all << at->property("color").value<QColor>().name() + (at->property("style").toInt() == 1 ? " " + at->property("styleColor").value<QColor>().name(QColor::HexArgb) : "");
                for (auto* child : at->childItems()) read(child);
            };
            if (auto* at = visual(name)) read(at);
            all.removeDuplicates();
            return all.join('|');
        };
        const QString light = "#fdf6e3 #a6002b36";
        const auto pictures = frame->property("drawn");
        for (const auto& [mode, text, second] : {std::tuple("day", "#073642", "#586e75"), {"night", "#93a1a1", "#839496"}}) {
            look->setProperty("mode", mode);
            for (const char* on : {"x.name", "x.line", "heading", "slider", "choice.low"}) CHECK(inks(on) == light);
            CHECK(inks("list.b") == light + "|#b58900 #a6002b36");      // its words are a warning
            CHECK(inks("ghost") == text && inks("button") == "#fdf6e3" && inks("trouble") == "#fdf6e3" && inks("list.a").contains("#fdf6e3") && !inks("list.a").contains(' '));
            CHECK(inks("tiles.One") == QString("%1|%2").arg(text, second));
            content->setProperty("standIn", true);
            CHECK(inks("x.line") == second && inks("x.name") == light);     // marked: on its own ground
            content->setProperty("standIn", false);
            frame->setProperty("drawn", QStringList());
            CHECK(inks("heading") == text && inks("x.name") == text && inks("x.line") == second);
            frame->setProperty("drawn", pictures);
            CHECK(inks("heading") == light);
        }
        std::puts("PASS CA-12 words on a picture are light with a dark edge by day and night; on a fill, and without a picture, they have the mode's ink");
    }
    {   // A phone's picture, at the sheet's end
        auto* projection = item("projection");
        CHECK(QTest::qWaitFor([&] { return frames.view >= 0; }, 2000) && frames.picture(1));
        CHECK(QTest::qWaitFor([&] { return projection->property("showing").toBool(); }, 2000));
        content->setProperty("contentY", content->property("contentHeight").toReal() - content->height());
        shot("sheet-end");
        content->setProperty("contentY", 0);
        std::puts("PASS CA-10 a phone's picture from its frame socket (tests/catalog:projection_test has its rules)");
    }
    CHECK(click("button") == "button" && click("ghost") == "ghost" && click("icon") == "icon");
    CHECK(click("busy") == "" && click("off") == "");
    CHECK(click("switch") == "switch true" && click("toggle") == "toggle false");
    CHECK(!item("switch")->property("on").toBool());  // it shows what is, not what was asked
    CHECK(click("slider", 0.02) == "slider 0" && click("slider", 0.5) == "slider 6");
    CHECK(click("choice.high") == "choice high" && click("choice.low") == "");
    CHECK(click("list.b") == "list b" && click("list.a") == "" && click("tiles.Three") == "tiles Three");
    {   // The box of the thing that is on has round corners, and its words keep off its edge; those of the others stand under them.
        const auto first = [&](const char* name) {      // where the first word of a thing begins in it
            qreal left = 1e6;
            auto* thing = visual(name);
            const std::function<void(QQuickItem*)> look = [&](QQuickItem* in) {
                if (in->isVisible() && !in->property("text").toString().isEmpty()) left = qMin(left, in->mapToItem(thing, QPointF()).x());
                for (auto* child : in->childItems()) look(child);
            };
            look(thing);
            return left;
        };
        CHECK(visual("list.a")->property("radius").toReal() >= 10 && first("list.a") >= 10 && first("list.a") == first("list.b") && first("tiles.One") >= 10);
    }
    std::puts("PASS CA-01 each element says what the person did, and nothing when it is off, busy or already so");

    auto* field = item("field");
    auto* input = field->findChild<QQuickItem*>("field.input");
    CHECK(click("field") == "" && input && input->hasActiveFocus());
    QTest::keyClick(&window, Qt::Key_X);
    field->setProperty("value", "https://b.example");  // the state changes under the typing
    CHECK(input->property("text").toString().contains('x') && content->property("last") == "");
    QTest::keyClick(&window, Qt::Key_Return);
    CHECK(content->property("last").toString().startsWith("field https://a.") && content->property("last").toString().contains('x'));
    std::puts("PASS CA-02 what is being typed is kept, and said once");

    for (const auto* plain : {"heading", "x.name"}) CHECK(item(plain)->property("textFormat").toInt() == Qt::PlainText);
    CHECK(item("image")->implicitWidth() == 60 && item("outside")->property("source").toUrl().isEmpty());
    std::puts("PASS CA-03 no markup, and no picture from the network");

    {   // Two columns: each at its part of the width, their words within it, and as high as the higher one.
        auto *two = item("beside"), *left = item("left"), *right = item("right");
        const auto in = [&](QQuickItem* one) { return one->mapRectToItem(two, one->boundingRect()); };
        const auto second = in(right).left() / two->width();
        CHECK(qAbs(in(left).left()) < 2 && in(left).right() < in(right).left() - 8 && second > 0.25 && second < 0.3);
        CHECK(in(right).right() < two->width() + 1 && in(right).height() > in(left).height() && two->height() > in(right).height());
        CHECK(item("long")->property("lineCount").toInt() == 2 && !item("long")->property("truncated").toBool() && item("heading")->property("lineCount").toInt() == 1);
        std::puts("PASS CA-09 two columns beside each other");
    }

    const auto line = [&] { return item("x.line")->property("text").toString(); };
    CHECK(line() == "Everything" && !visual("x.ground")->isVisible());
    content->setProperty("standIn", true);
    CHECK(visual("x.ground")->isVisible() && visual("x.ground")->width() > visual("x.line")->property("contentWidth").toReal());
    model.available = false, model.link = "away";
    emit model.changed();
    CHECK(line() == "Not answering. This may be old." && !visual("x.ground")->isVisible());  // the frame's own words
    content->setProperty("standIn", false);
    model.link = "connecting";
    emit model.changed();
    CHECK(line() == "Starting…" && !visual("x.start")->isVisible());
    QSignalSpy restarts(frame, SIGNAL(restart()));
    model.link = "stopped";
    emit model.changed();
    CHECK(line() == "Stopped");
    model.link = "failed";
    emit model.changed();
    QTest::qWait(50);
    click("x.start");
    CHECK(line() == "Stopped: it kept failing" && restarts.size() == 1);
    shot("stopped");
    model.available = true, model.link = "up";
    emit model.changed();
    CHECK(line() == "Everything" && !visual("x.close")->isVisible() && !visual("x.configure")->isVisible());
    QSignalSpy expands(frame, SIGNAL(expand())), closes(frame, SIGNAL(close())), configures(frame, SIGNAL(configure()));
    click("x.head");
    CHECK(expands.isEmpty());
    for (const char* can : {"closable", "configurable"}) frame->setProperty(can, true);
    QTest::qWait(50);
    click("x.head"), click("x.close"), click("x.configure");
    CHECK(expands.isEmpty() && closes.size() == 1 && configures.size() == 1);  // each for itself
    frame->setProperty("expandable", true);
    click("x.head"), click("x.close"), click("x.configure");
    CHECK(expands.size() == 1 && closes.size() == 2 && configures.size() == 2);
    std::puts("PASS CA-04 the frame says what is so with the plugin, and its head works only where it leads somewhere");

    frame->setHeight(300);
    QTest::qWait(50);
    CHECK(content->property("interactive").toBool());
    shot("scrolls");
    frame->setWidth(400);  // Home's cell, and Nina's panel gone: laid out for any width
    frame->setHeight(980);
    shot("narrow");
    CHECK(warnings.isEmpty());
    // ---- Cards, at Live's own size: what is hers in pixels is ours.
    auto* look = engine.singletonInstance<QObject*>("IVX.Catalog", "Look");
    CHECK(look && look->property("scale").toReal() > 1);
    const auto scale = look->property("scale");
    look->setProperty("scale", 1);
    std::vector<std::unique_ptr<QObject>> keep;
    qreal at = 0;
    frame->setVisible(false);
    const auto card = [&](const char* title, const char* icon, const char* body, const char* focus, qreal width) {
        const auto own = QString("qrc:/qt/qml/IVX/Catalog/scenes/%1/%2.webp").arg(QString(title) == "Radio" ? "music" : QString(title).toLower());
        QQmlComponent source(&engine);
        source.setData(QByteArray("import IVX.Catalog\nContent {") + body + "}", QUrl());
        auto* inside = qobject_cast<QQuickItem*>(source.createWithInitialProperties({{"model", given}}));
        if (!inside) qFatal("%s", qPrintable(source.errorString()));
        keep.emplace_back(around.createWithInitialProperties({{"plugin", title}, {"title", title}, {"icon", icon}, {"kind", "card"}, {"model", given},
                                                              {"content", QVariant::fromValue(inside)}, {"scene", QString(title) == "Radio" ? QStringList{own.arg(1), own.arg(2)} : QStringList()}, {"cutAt", focus}, {"compact", QString(title) == "Weather"}}));
        auto* made = qobject_cast<QQuickItem*>(keep.back().get());
        inside->QObject::setParent(made);
        made->setParentItem(window.contentItem());
        QTest::qWait(50);
        made->setWidth(width);
        QTest::qWait(50);   // its words are laid out
        made->setHeight(made->implicitHeight());
        made->setPosition({0, at});
        at += made->height() + 8;
        return made;
    };
    const auto* small = card("Timers", "app", "line: 'none running'", "45% 78%", 312);
    auto* controls = card("Radio", "radio", "line: 'SomaFM Groove Salad'\nControls { Button { icon: 'previous'; ghost: true; enabled: false } Button { icon: 'play' } Button { icon: 'next'; ghost: true } }", "92% 55%", 632);
    auto* least = card("Weather", "weather", "standIn: true; line: 'fog, 4 °C; today <i>partlycloudy</i> 1/7 °C 1.2 mm, Fri cloudy 4/6 °C 0.3 mm, Sat partlycloudy 2/6 °C, Sun fog 1/3 °C'", "12% 18%", 632);
    CHECK(small->height() == 70);           // 12 + 38 + 8 + 12, as Live's
    CHECK(controls->height() == 126);       // 12 + 38 + 8 + 12 + 44 + 12
    CHECK(least->height() == 48 && !visual("Weather.name", least)->isVisible());  // 4 + two lines of 20 + 4
    CHECK(visual("Weather.line", least)->property("text").toString().startsWith("fog") && visual("Weather.line", least)->height() == 40);
    CHECK(visual("Weather.ground", least)->isVisible() && !visual("Radio.ground", controls)->isVisible());
    CHECK(!visual("Radio.scene.0", controls) && visual("Radio.edge", controls)->isVisible());  // a small card has a frame and no picture
    controls->setProperty("drawn", controls->property("scene"));                                // and could have it again
    auto* ground = [&](const QQuickItem* in) { for (auto* i : in->childItems()) if (i->objectName() == "Radio.scene.0") return i; return static_cast<QQuickItem*>(nullptr); }(controls);
    CHECK(ground && ground->width() == 632 && qRound(ground->height()) == qRound(632 * 1402. / 1122));
    CHECK(qAbs(ground->y() - (126 - ground->height()) * 0.55) < 0.5 && QTest::qWaitFor([&] { return ground->property("status").toInt() == 1; }));
    shot("cards");
    {   // An open panel without its head has the cross alone.
        auto* open = card("Agenda", "app", "line: ''", "50% 50%", 632);
        CHECK(visual("Agenda.head", open)->isVisible());
        open->setProperty("closable", true);
        open->setProperty("foldable", true);
        QTest::qWait(50);
        CHECK(visual("Agenda.fold", open)->isVisible() && visual("Agenda.fold", open)->mapToItem(open, QPointF()).x() < visual("Agenda.close", open)->mapToItem(open, QPointF()).x() - 34);
        // Between the shell's own two signs, when it has them there: 34 wide, 8 from the edge.
        open->setProperty("cornered", true);
        QTest::qWait(50);
        CHECK(visual("Agenda.name", open)->mapToItem(open, QPointF()).x() > 42 + 38 && visual("Agenda.close", open)->mapRectToItem(open, visual("Agenda.close", open)->boundingRect()).right() <= 632 - 42);
        open->setProperty("cornered", false);
        open->setProperty("headless", true);
        QTest::qWait(50);
        CHECK(!visual("Agenda.head", open)->isVisible() && visual("Agenda.close", open)->isVisible() && visual("Agenda.close", open)->mapToItem(open, QPointF()).x() > 560);
        // From edge to edge; in a pane the cross is then at the bottom.
        open->setProperty("edge", true);
        auto* cross = visual("Agenda.close", open);
        auto* fold = visual("Agenda.fold", open);
        const auto at = [&](QQuickItem* sign) { return sign->mapRectToItem(open, sign->boundingRect()); };
        CHECK(at(fold).right() < at(cross).left() && at(fold).left() > 520 && at(fold).y() == at(cross).y());
        CHECK(cross->mapToItem(open, QPointF()).y() < 20);
        open->setProperty("kind", "pane");
        open->setHeight(400);
        CHECK(cross->mapToItem(open, QPointF()).x() > 580 && cross->mapToItem(open, QPointF()).y() > 350 && cross->height() < 40);
        CHECK(at(fold).left() < 5 && at(fold).y() == at(cross).y());     // across from it
        // A line comes ("loading…") and goes: the signs are where they were.
        const QRectF stood[] = {at(cross), at(fold)};
        auto* says = open->property("content").value<QObject*>();
        for (const char* line : {"loading…", "", "YouTube does not answer", ""}) {
            CHECK(says && says->setProperty("line", QString(line)));
            QTest::qWait(50);
        }
        CHECK(at(cross) == stood[0] && at(fold) == stood[1]);
        QSignalSpy folds(open, SIGNAL(fold()));
        CHECK(QMetaObject::invokeMethod(fold, "use") && folds.size() == 1);
        open->setVisible(false);
    }
    CHECK(QTest::qWaitFor([&] { return ground->opacity() == 0; }, 8000));  // the second picture, and held there
    auto* second = visual("Radio.scene.1", window.contentItem());
    CHECK(second && second->opacity() == 1 && second->width() > 632 && second->width() < 670);  // no jump: it still settles
    shot("cards-later");
    // A page that has nothing to show under the line of a small card is there still, 8 high by its own margins: it is not painted.
    auto* inside = least->property("content").value<QQuickItem*>();
    const auto painted = [&](qreal high) { inside->setProperty("contentHeight", high); return inside->parentItem()->opacity(); };
    CHECK(painted(8) == 0 && painted(1) == 0 && inside->isVisible() && painted(40) == 1);
    {   // One small card like the other: the title and the words behind it on one baseline, in one ink, a stand-in's too, day and night.
        look->setProperty("scale", scale);
        QStringList seen;
        for (const char* mode : {"night", "day"})
            for (const char* body : {"line: 'Hooo'", "standIn: true; line: 'Hooo'"}) {
                look->setProperty("mode", mode);
                at = 700;
                auto* one = card("Weather", "weather", body, "50% 50%", 440);
                one->setProperty("title", "Hooo");
                one->setProperty("compact", true);
                QTest::qWait(100);
                const auto picture = window.grabWindow().convertToFormat(QImage::Format_RGB32);
                auto* line = visual("Weather.line", one);
                const auto from = line->mapToScene(QPointF()).toPoint();
                const int name = qRound(line->childItems().last()->property("indent").toReal()), end = qRound(line->width());
                const QColor ground = look->property("ground").value<QColor>(), ink = look->property("text").value<QColor>();
                const auto away = [&](QRgb p) { return qAbs(qRed(p) - ground.red()) + qAbs(qGreen(p) - ground.green()) + qAbs(qBlue(p) - ground.blue()); };
                const auto part = [&](int x0, int x1) {     // its lowest row of ink, and how much of the ink's own distance from the ground it has
                    int low = 0, most = 0;
                    for (int y = 0; y < line->height(); ++y)
                        for (int x = x0; x < x1; ++x)
                            if (const int d = away(picture.pixel(from.x() + x, from.y() + y)); d * 2 > away(ink.rgb())) low = y, most = qMax(most, d);
                    return std::pair(low, most * 100 / away(ink.rgb()));
                };
                const auto [low, dark] = part(0, name - 12);    // without its colon and what follows
                const auto [low2, dark2] = part(name, end);
                seen << QString("%1 %2: name %3 at %4 %, words %5 at %6 %").arg(mode, body).arg(low).arg(dark).arg(low2).arg(dark2);
                if (low != low2 || !low || dark < 90 || dark2 < 90) qFatal("%s", qPrintable(seen.last()));
                shot((QByteArray("line-") + mode + (body[0] == 's' ? "-standin" : "")).constData());
                keep.pop_back();
            }
        look->setProperty("mode", "night");
        auto* silent = card("Weather", "weather", "line: ''", "50% 50%", 440);
        CHECK(silent->property("nothing").toBool());
        silent->property("content").value<QQuickItem*>()->setProperty("line", "Hooo");
        CHECK(!silent->property("nothing").toBool());
        auto* figures = card("Weather", "weather", "Text { text: '21 °C'; height: 40 }", "50% 50%", 440);
        CHECK(!figures->property("nothing").toBool());
        std::printf("%s\nPASS CA-13 a small card's title and words stand on one baseline in one ink, a stand-in's too; one without a word has nothing to say\n", qPrintable(seen.join('\n')));
    }
    keep.clear();
    look->setProperty("scale", scale);
    CHECK(warnings.isEmpty());
    std::puts("PASS CA-07 a card is as high as its content, in its frame, or on its scene cut where it says; small ones are only a head");
    frame->setVisible(true);
    std::puts("PASS CA-05 it scrolls when it must, and no element complains");

    // ---- The settings panel, the same for every plugin.
    QJSEngine::setObjectOwnership(&model, QJSEngine::CppOwnership);
    CHECK(engine.newQObject(&model).isQObject());
    QQmlComponent panel(&engine);
    panel.loadFromModule("IVX.Catalog", "Settings");
    QVariantList declared;
    for (const auto& [key, label, unit] : {std::tuple("unit", "Distances in", ""), {"loud", "Say it aloud", ""}, {"far", "Warn at", "km"}, {"place", "Place", ""}, {"feed", "Address", ""}})
        declared << QVariantMap{{"key", key}, {"label", label}, {"unit", unit}, {"note", QByteArray(key) == "far" ? "Only on the <b>motorway</b>." : ""}};
    framed.reset();
    made.release();  // it was the frame's to show; its own end is the program's
    std::unique_ptr<QObject> set(panel.createWithInitialProperties({{"model", given}, {"plugin", "x"}, {"settings", declared}}));
    content = qobject_cast<QQuickItem*>(set.get());
    if (!content) qCritical() << panel.errorString();
    CHECK(content);
    framed.reset(around.createWithInitialProperties({{"plugin", "x"}, {"title", "Weather"}, {"icon", "weather"}, {"kind", "settings"},
                                                    {"model", given}, {"content", QVariant::fromValue(content)}}));
    frame = qobject_cast<QQuickItem*>(framed.get());
    CHECK(frame);
    frame->setParentItem(window.contentItem());
    frame->setPosition({10, 10});
    frame->setSize({940, 420});
    const auto there = [&](const QString& name) { return QTest::qWaitFor([&] { return visual(name) != nullptr; }, 3000); };
    CHECK(there("x.set.feed"));
    shot("settings");
    CHECK(visual("x.set.far.note")->property("text") == "Only on the <b>motorway</b>." && visual("x.set.far.note")->isVisible() && !visual("x.set.loud.note")->isVisible());
    const auto sent = [&](const char* key, const QVariant& value) {
        const bool right = QTest::qWaitFor([&] { return model.last == QVariantMap{{key, value}} && model.values[key] == value; }, 3000);
        if (!right) qCritical() << key << "sent" << model.last;
        QTest::qWait(50);
        return right;
    };
    click("x.set.unit.MILES");
    CHECK(sent("unit", "MILES"));
    click("x.set.loud");
    CHECK(sent("loud", true));
    click("x.set.far", 0.02);
    CHECK(sent("far", 0));
    model.wrong = "feed";
    click("x.set.feed");
    for (const auto key : {Qt::Key_A, Qt::Key_Return}) QTest::keyClick(&window, key);
    CHECK(QTest::qWaitFor([&] { return model.last == QVariantMap{{"feed", "a"}}; }, 3000) && model.values["feed"] == "");
    QTest::qWait(100);
    shot("settings-wrong");
    CHECK(content->property("wrong") == "feed" && content->property("setBack").toStringList() == QStringList{"place"});
    model.wrong.clear();
    // The car is no longer known to be parked, while something is being typed.
    auto* place = visual("x.set.place")->findChild<QQuickItem*>("x.set.place.input");
    click("x.set.place");
    QTest::keyClick(&window, Qt::Key_Z);
    CHECK(place && place->property("text").toString().contains('z') && !visual("x.set.place.parked")->isVisible());
    model.last.clear();
    model.typing = false;
    emit model.changed();
    CHECK(place->property("text") == "Bern" && !place->hasActiveFocus() && visual("x.set.place.parked")->isVisible());
    click("x.set.place");
    for (const auto key : {Qt::Key_Q, Qt::Key_Return}) QTest::keyClick(&window, key);
    QTest::qWait(100);
    shot("settings-driving");
    CHECK(place->property("text") == "Bern" && !model.last.contains("place") && model.values["place"] == "Bern");
    click("x.set.unit.KM");
    CHECK(sent("unit", "KM"));
    model.typing = true;
    emit model.changed();
    std::puts("PASS CA-08 text is typed only while the car is known to be parked; what was begun is not kept, and the rest can be set");
    model.answers = false;
    click("x.set.loud");
    CHECK(QTest::qWaitFor([&] { return content->property("trouble").toString().startsWith("No answer"); }, 3000));
    if (!warnings.isEmpty()) qCritical() << warnings;
    CHECK(warnings.isEmpty());
    std::puts("PASS CA-06 settings: each kind sends its own value alone; what is not taken or not answered is said");
    return 0;
}

#include "ui.moc"
