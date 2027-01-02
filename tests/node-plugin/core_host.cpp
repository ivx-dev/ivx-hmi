// IVI Core with its node, as the System UI has it, in a process that a test can kill:
//   core_host PLUGINS SERVICES [HER_FACES]
// On stdin, each answered with one line:
//   show NAME KIND [ROOM] ok, or why not. ROOM is third, two_thirds or whole: told to it, and its size in the car
//   room NAME ROOM       the same of what is shown
//   view NAME [VIEW]     which of its views its full page shows (the top bar's buttons), none: its own page
//   mode day|night       the palette of every plugin (its model's mode, the catalog's Look, a page's ivx.mode), as the shell says it
//   move NAME KIND [MS]  ok: shown before, it is shown so now, and was hidden on the way for a moment, or for MS
//   move NAME KIND covered   ok: it stands there now, and another page is over all of that
//   leave NAME           ok: its pane is taken from it, and it is shown nowhere
//   size NAME W H        so large, with its cross, but for the settings
//   fold NAME yes|no     its pane is folded away, or back
//   home WIDTH           every plugin's card as Home places them: "NAME Y HEIGHT|..."
//   process NAME         {stopped, failures, overMemory} as the supervisor has it; "unknown"
//   replace NAME         ok: read anew, as the installer has it done (ivx-plugins), or why not
//   nina NAME            why Nina does not take it, or nothing
//   restart NAME         asks the supervisor to start it again
//   see NAME             {available, link, start, revision, state} of what its view is given
//   call NAME OPERATION JSON     what its panel would call; the reply, or "no answer"
//   text NAME ITEM       the item's `text`; of one that has none, a list's, the texts seen in it, with |; | for a new line
//   grab NAME FILE       a picture of the window, FILE.png in the test's outputs
//   within NAME H [MORE], scroll NAME Y: in a page that scrolls, with MORE below it
//   mark NAME yes|no     the dial stands somewhere in that page
//   press NAME ITEM      a finger on it, where the panel is scrolled to it if it has to be
//                        ITEM of a panel that is a page: #ID, an element in it (text, press)
//   touch NAME X Y       a finger on a place of a panel that is a page
//   drag NAME ITEM DX DY a finger from its middle, so far
//   page NAME JAVASCRIPT the value of it in the panel's page, as a word
//   tall NAME ITEM       how high it is
//   place NAME ITEM      where it is in its frame, and how large: X,Y,W,H
//   font NAME ITEM       the family that its words are really drawn in, and the weight; with | where there are more
//   inks NAME            each text that is seen in it, as JSON: [{item, words, ink, edge, outlined, ground, brightest}], ground the
//                        mean colour of what is drawn under it without any words, brightest its lightest place
//   sign NAME ITEM       the sign on a button
//   configured           the plugin and the node of its menu that a settings page asked to have opened (view.configure), which the shell opens
//   wished               what Nina asked last of the screen (plugins/screen), which a stand-in for the shell answered:
//                        web-radio can be shown, videos only while the car is parked, and only the radio can be folded or sized
//   parked yes|no        whether the car is known to be parked, for what may be typed
//   type TEXT            keys, to whatever has the focus
//   close NAME           unloads it: "gone", or "mapped" when the library is still in the process
#include "NodeModel.h"
#include "Registry.h"
#include "Fonts.h"
#include "HomeColumn.h"
#include <memory>
#include <QDateTime>
#include <QFile>
#include <QFontInfo>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMouseEvent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSocketNotifier>
#include <QTest>
#include <cstdio>
#include <functional>
#include <unistd.h>

using State = ivx::Registry::State;

static QString words(const QQuickItem* item) {
    if (const auto text = item->property("text"); text.isValid()) return text.toString();
    QStringList out;
    for (const auto* child : item->childItems())
        if (const auto said = child->isVisible() ? words(child) : QString(); !said.isEmpty()) out << said;
    return out.join('|');
}

int main(int argc, char** argv) {
    ivx::prepareWebPages();
    QGuiApplication app(argc, argv);
    ivx::ui::useFamily();
    if (argc != 3 && argc != 4) return 2;
    ivx::Registry core;
    if (argc == 4) core.herFaces = argv[3];
    core.useNodes(ivx::makePluginNodes());
    QObject::connect(&core, &ivx::Registry::viewAsked, &core, [&](const QString& id, const QString& view) { core.showView(id, view); });  // the shell's part
    core.useWeb(ivx::makeWebPages());
    QHash<QString, QString> refused;
    for (const auto& f : core.discoverPlugins({argv[1]}, [&] {
             auto now = ivx::readPlatform(argv[2], {"ivx-view/2", ivx::WebView, "audio-focus/1"});
             now.off = ivx::readSwitchedOff(QString(argv[1]) + "/../switched-off");
             return now;
         }))
    {
        const bool loaded = f.outcome == ivx::PluginRead::Loaded;
        if (!loaded) refused[f.name] = f.reason;
        std::printf("%s: %s\n", qPrintable(f.name), loaded ? "loaded" : qPrintable(f.reason));
    }
    ivx::Screen screen{true, {{"videos", "Videos"}, {"web-radio", "Radio"}}};
    QString wished;
    bool standing = false;
    core.tellScreen(screen);
    core.screenAsked = [&](const ivx::Screen::Wish& wish, ivx::Screen::Answer answer) {
        using Outcome = ivx::Screen::Outcome;
        if (wish.what == ivx::Screen::Wish::Attend) return answer(Outcome::Done, screen);  // what follows a deed: the shell's alone, //tests/plugin:menus_ui_test
        wished = QString::number(wish.what) + " " + wish.app;
        auto& radio = screen.apps[1].place;
        auto outcome = Outcome::Done;
        if (wish.what != ivx::Screen::Wish::Show) {
            if (radio == ivx::Screen::Place::Nowhere) outcome = Outcome::NothingThere;
            else if (wish.what == ivx::Screen::Wish::Larger) radio = ivx::Screen::Place::LeftLarge;
            else radio = ivx::Screen::Place::LeftFolded;
        } else if (wish.app == "web-radio") radio = ivx::Screen::Place::Left;
        else if (wish.app == "videos") outcome = standing ? Outcome::Done : Outcome::OnlyParked;
        else if (wish.app == "never") return;  // the shell hangs
        else outcome = Outcome::NoSuchApp;
        core.tellScreen(screen);
        answer(outcome, screen);
    };
    QString configured;
    QObject::connect(&core, &ivx::Registry::configureAt, &core, [&](const QString& id, const QString& view) { configured = id + " " + view; });
    QQuickWindow window;
    window.resize(1600, 800);
    window.show();
    std::map<QString, QPointer<QQuickItem>> views, lists;
    const auto item = [&](const QString& name, const QString& part) -> QQuickItem* {
        // What is drawn: the items of a list or a loader are nobody's QObject children.
        const std::function<QQuickItem*(QQuickItem*)> look = [&](QQuickItem* at) -> QQuickItem* {
            if (at->objectName() == part) return at;
            for (auto* child : at->childItems())
                if (auto* found = look(child)) return found;
            return nullptr;
        };
        auto* view = views[name].data();
        return view ? look(view) : nullptr;
    };
    const auto onPage = [&](const QString& name, const QString& what) -> QString {
        auto* page = item(name, "page");
        auto* engine = page ? qmlEngine(page) : nullptr;
        if (!engine) return "no page";
        const auto held = engine->evaluate("(function(page, what) { const held = {done: false}; page.runJavaScript(what,"
                                           " value => { held.value = String(value); held.done = true }); return held })")
                              .call({engine->toScriptValue<QObject*>(page), what});
        return QTest::qWaitFor([&] { return held.property("done").toBool(); }, 5000) ? held.property("value").toString() : "slow";
    };
    const auto carryOut = [&](const QStringList& w) -> QString {
        const auto name = w.value(1), part = w.value(2);
        if (w[0] == "configured") return configured.isEmpty() ? "nothing" : configured;
        if (w[0] == "wished") return wished.isEmpty() ? "nothing" : wished;
        const auto fit = [&](const QString& room) {     // as the shell has them, beside Nina and with the margins of the middle
            const int across = room == "third" ? 480 : room == "whole" ? 1280 : 960;
            views[name]->setX(0);
            views[name]->setSize(views[name]->property("kind") == "pane" ? QSizeF(across, 400) : QSizeF(across - 16, 326));
        };
        if (w[0] == "room") {
            if (!views[name]) return "not shown";
            core.give(name, part);
            fit(part);
            return "ok";
        }
        if (w[0] == "mode") {  // day or night, for every plugin: as the System UI's Appearance says it
            core.setMode(name);
            return "ok";
        }
        if (w[0] == "view") {
            if (!views[name]) return "not shown";
            core.showView(name, part);
            return "ok";
        }
        if (w[0] == "show") {
            if (core.state(name) == State::Registered && !core.initialize(name)) return core.error(name);
            if (!QTest::qWaitFor([&] { return core.state(name) != State::Starting; }, 5000)) return "slow";
            if (core.state(name) == State::Missing) return refused.value(name, "no such plugin");
            if (w.size() > 3) core.give(name, w[3]);
            auto* view = core.present(name, part);
            if (!view) return "no view: " + core.error(name);
            view->setParentItem(window.contentItem());
            view->setX(name == "counter" ? 900 : 0);
            view->setSize({800, 500});
            views[name] = view;
            if (w.size() > 3) fit(w[3]);
            return "ok";
        }
        if (w[0] == "move") {  // as the System UI: into a place that is shown when the panel is in it
            if (!views[name] && w.value(3) != "covered") return "not shown";
            if (part == "card" && views[name]) views[name]->setVisible(false);  // Home comes, and then its card
            auto* view = core.present(name, part);
            if (!view) return "no view: " + core.error(name);
            auto* slot = new QQuickItem(window.contentItem());
            slot->setVisible(false);
            slot->setSize({892, 322});
            view->setParentItem(slot);
            view->setSize(slot->size());
            views[name] = view;
            if (w.size() > 3 && w[3] == "covered") return "ok";
            if (w.size() > 3) QTest::qWait(w[3].toInt());
            slot->setVisible(true);
            return "ok";
        }
        if (w[0] == "size") {  // NAME WIDTH HEIGHT, and with its cross
            if (!views[name]) return "not shown";
            views[name]->setProperty("closable", views[name]->property("kind") != "settings");  // that page has none in the car
            views[name]->setSize({part.toDouble(), w.value(3).toDouble()});
            return "ok";
        }
        if (w[0] == "starts") {  // how often its page began anew what plays in it
            const auto* content = views[name] ? views[name]->property("content").value<QQuickItem*>() : nullptr;
            return content ? content->property("starts").toString() : "not shown";
        }
        if (w[0] == "fold") {
            if (!views[name]) return "not shown";
            core.fold(name, part == "yes");
            views[name]->setVisible(part != "yes");
            return "ok";
        }
        if (w[0] == "leave") return core.leavePane(name), "ok";  // the left pane
        if (w[0] == "home") {
            struct Card { QString id; QQuickItem* item; int number; };
            std::vector<Card> cards;
            for (const auto& id : core.ids()) {
                if (core.state(id) == State::Registered && !core.initialize(id)) return core.error(id);
                if (!QTest::qWaitFor([&] { return core.state(id) != State::Starting; }, 5000)) return "slow";
                if (auto* card = views[id] && views[id]->property("kind") == "card" ? views[id].data() : core.present(id, "card")) cards.push_back({id, card, core.manifest(id)["number"].toInt()});
            }
            std::stable_sort(cards.begin(), cards.end(), [](const auto& a, const auto& b) {
                return std::pair(ivx::ui::homePlace(a.id), a.number) < std::pair(ivx::ui::homePlace(b.id), b.number); });
            QStringList said;
            for (int round = 0; round < 2; ++round) {  // a height may follow from the width
                QList<ivx::ui::HomeCard> sizes;
                for (const auto& one : cards) sizes << ivx::ui::HomeCard{one.item->implicitHeight(), ivx::ui::homeHalf(one.id)};
                const auto places = ivx::ui::homeColumn(sizes, name.toDouble(), 10);
                said.clear();
                for (size_t i = 0; i < cards.size(); ++i) {
                    auto* card = cards[i].item;
                    card->setParentItem(window.contentItem());
                    card->setPosition(places[i].topLeft());
                    card->setSize(places[i].size());
                    views[cards[i].id] = card;
                    said << QString("%1 %2 %3").arg(cards[i].id).arg(places[i].y()).arg(places[i].height());
                }
                QTest::qWait(100);
            }
            return said.join('|');
        }
        if (w[0] == "within") {  // NAME HEIGHT [MORE]: as high as its content, in a page of the shell's that scrolls; MORE below it
            if (!views[name]) return "not shown";
            QQmlComponent list(qmlEngine(views[name]));
            list.setData("import QtQuick\nFlickable { width: 800; contentWidth: 800; boundsBehavior: Flickable.StopAtBounds; clip: true\n"
                         "property Item card; property real more: 0; contentHeight: (card ? card.height : 0) + more; Binding { target: card; property: 'height'; value: card.implicitHeight }"
                         " Item { objectName: 'home.mark'; visible: false } }", {});
            auto* scrolls = qobject_cast<QQuickItem*>(list.create(qmlContext(views[name])));
            if (!scrolls) return list.errorString();
            scrolls->setParent(&window);
            scrolls->setParentItem(window.contentItem());
            scrolls->setHeight(part.toDouble());
            views[name]->setParentItem(scrolls->property("contentItem").value<QQuickItem*>());
            scrolls->setProperty("card", QVariant::fromValue(views[name].data()));
            scrolls->setProperty("more", w.value(3).toDouble());
            lists[name] = scrolls;
            return "ok";
        }
        if (w[0] == "scroll") return lists[name] ? (lists[name]->setProperty("contentY", part.toDouble()), "ok") : "nothing";
        if (w[0] == "mark") {
            for (auto* own : lists[name] ? lists[name]->property("contentItem").value<QQuickItem*>()->childItems() : QList<QQuickItem*>())
                if (own->objectName() == "home.mark") own->setVisible(part == "yes");
            return "ok";
        }
        if (w[0] == "scrolled") return lists[name] ? QString::number(qRound(lists[name]->property("contentY").toDouble())) : "nothing";
        if (w[0] == "hide") return views[name] ? (views[name]->setVisible(false), "ok") : "not shown";   // as Home does with a panel that is left
        if (w[0] == "unhide") return views[name] ? (views[name]->setVisible(true), "ok") : "not shown";
        if (w[0] == "process") {
            const auto* p = core.process(name);
            if (!p) return "unknown";
            return QJsonDocument(QJsonObject{{"stopped", p->stopped}, {"failures", int(p->failures)}, {"overMemory", p->overMemory}}).toJson(QJsonDocument::Compact);
        }
        if (w[0] == "replace") {
            const auto why = std::make_shared<QString>("no answer");
            core.replace(name, [why](const QString& is) { *why = is.isEmpty() ? "ok" : is; });
            return QTest::qWaitFor([&] { return *why != "no answer"; }, 15000), *why;
        }
        if (w[0] == "nina") return core.ninaRefuses(name);
        if (w[0] == "parked") return core.allowTyping(standing = name == "yes"), "ok";
        if (w[0] == "type") {
            for (const auto letter : name) QTest::keyClick(&window, letter.toLatin1());
            return "ok";
        }
        if (w[0] == "restart") return core.restart(name), "ok";
        if (w[0] == "see") {
            auto* model = views[name] ? qobject_cast<ivx::NodeModel*>(views[name]->property("model").value<QObject*>()) : nullptr;
            if (!model) return "{}";
            return QJsonDocument(QJsonObject{{"available", model->available()}, {"start", model->start()}, {"link", model->link()},
                                             {"revision", qint64(model->revision())}, {"state", QJsonObject::fromVariantMap(model->state())}})
                .toJson(QJsonDocument::Compact);
        }
        if (w[0] == "call") {
            auto* view = views[name].data();
            auto* engine = view ? qmlEngine(view) : nullptr;
            if (!engine) return "not shown";
            const auto arguments = QJsonDocument::fromJson(w.mid(3).join(' ').toUtf8()).toVariant();
            const auto held = engine->evaluate("(function(model, operation, arguments) { const held = {done: false}; held.made = model.call(operation, arguments,"
                                               " (came, reply) => { held.reply = came ? JSON.stringify(reply) : 'no answer'; held.done = true }); return held })")
                                  .call({engine->toScriptValue(view->property("model").value<QObject*>()), part, engine->toScriptValue(arguments)});
            if (!held.property("made").toBool()) return "not made " + held.toString();
            return QTest::qWaitFor([&] { return held.property("done").toBool(); }, 8000) ? held.property("reply").toString() : "slow";
        }
        if (w[0] == "text" && part.startsWith('#'))
            return onPage(name, "(e => e ? e.innerText : 'nothing')(document.querySelector('" + part + "'))").replace(QChar(10), QChar(124));
        if (w[0] == "press" && part.startsWith('#')) {
            const auto at = onPage(name, "(e => { if (!e || e.disabled || !e.offsetParent) return ''; e.scrollIntoView({block: 'center'});"
                                         " const r = e.getBoundingClientRect(); return [r.x + r.width / 2, r.y + r.height / 2].join() })"
                                         "(document.querySelector('" + part + "'))").split(',');
            if (at.size() != 2) return "not to be pressed";
            QTest::mouseClick(&window, Qt::LeftButton, {}, item(name, "page")->mapToScene(QPointF(at[0].toDouble(), at[1].toDouble())).toPoint());
            return "ok";
        }
        if (w[0] == "touch") {  // a place in the page: NAME X Y
            QTest::mouseClick(&window, Qt::LeftButton, {}, item(name, "page")->mapToScene(QPointF(part.toDouble(), w.value(3).toDouble())).toPoint());
            return "ok";
        }
        if (w[0] == "drag") {  // the button held, as the emulator's window has it
            const bool place = w.size() == 7;  // NAME page BY-X BY-Y X Y: from that place in the page
            auto* at = item(name, part);
            if (!at || !at->isVisible()) return "not there";
            const auto from = at->mapToScene(place ? QPointF(w[5].toDouble(), w[6].toDouble()) : QPointF(at->width() / 2, at->height() / 2));
            const QPointF by(w.value(3).toDouble(), w.value(4).toDouble());
            QTest::mousePress(&window, Qt::LeftButton, {}, from.toPoint());
            for (int step = 1; step <= 20; ++step) {
                QMouseEvent move(QEvent::MouseMove, from + by * step / 20, window.mapToGlobal(from + by * step / 20), Qt::NoButton, Qt::LeftButton, {});
                QTest::qWait(16);
                move.setTimestamp(QDateTime::currentMSecsSinceEpoch());
                QCoreApplication::sendEvent(&window, &move);
            }
            QTest::qWait(200);  // it rests, so nothing runs on
            QTest::mouseRelease(&window, Qt::LeftButton, {}, (from + by).toPoint());
            return "ok";
        }
        if (w[0] == "text") return item(name, part) ? words(item(name, part)).replace(QChar(10), QChar(124)) : "nothing";
        if (w[0] == "tall") return item(name, part) ? QString::number(item(name, part)->height()) : "nothing";
        if (w[0] == "place") {
            const auto* at = item(name, part);
            if (!at) return "nothing";
            const auto r = at->mapRectToItem(views[name], QRectF({}, at->size()));
            return QString("%1,%2,%3,%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
        }
        if (w[0] == "font") {
            QStringList all;
            const std::function<void(const QQuickItem*)> look = [&](const QQuickItem* at) {
                if (at->property("font").isValid()) {
                    const QFontInfo drawn(at->property("font").value<QFont>());
                    if (const auto one = drawn.family() + " " + QString::number(drawn.weight()); !all.contains(one)) all << one;
                }
                for (const auto* child : at->childItems()) look(child);
            };
            if (const auto* at = item(name, part)) look(at);
            return all.isEmpty() ? "nothing" : all.join('|');
        }
        if (w[0] == "inks") {
            if (!views[name]) return "not shown";
            std::vector<QQuickItem*> texts;
            const std::function<void(QQuickItem*)> look = [&](QQuickItem* at) {
                if (!at->isVisible()) return;
                if (at->property("styleColor").isValid() && !at->property("text").toString().isEmpty()) texts.push_back(at);
                for (auto* child : at->childItems()) look(child);
            };
            look(views[name]);
            for (auto* text : texts) text->setProperty("opacity", 0);
            const auto under = window.grabWindow().convertToFormat(QImage::Format_RGB32);
            for (auto* text : texts) text->setProperty("opacity", 1);
            QJsonArray all;
            for (auto* text : texts) {
                QString named;
                for (auto* at = text; at && named.isEmpty(); at = at->parentItem()) named = at->objectName();
                QRectF seen({}, QSizeF(text->property("contentWidth").toReal(), text->height()));
                seen = text->mapRectToScene(seen);
                for (auto* at = text->parentItem(); at; at = at->parentItem())     // a list that scrolls cuts it off
                    if (at->clip()) seen &= at->mapRectToScene(QRectF({}, at->size()));
                const auto place = seen.toRect() & under.rect();
                if (place.isEmpty()) continue;
                double r = 0, g = 0, b = 0;
                QColor brightest(Qt::black);
                for (int y = place.top(); y <= place.bottom(); ++y)
                    for (int x = place.left(); x <= place.right(); ++x) {
                        const QColor one(under.pixel(x, y));
                        r += one.red(), g += one.green(), b += one.blue();
                        if (qGray(one.rgb()) > qGray(brightest.rgb())) brightest = one;
                    }
                const double n = double(place.width()) * place.height();
                all << QJsonObject{{"item", named}, {"words", text->property("text").toString()}, {"ink", text->property("color").value<QColor>().name()},
                                   {"edge", text->property("styleColor").value<QColor>().name(QColor::HexArgb)}, {"outlined", text->property("style").toInt() == 1},   // Text.Outline
                                   {"ground", QColor(qRound(r / n), qRound(g / n), qRound(b / n)).name()}, {"brightest", brightest.name()}};
            }
            return QJsonDocument(all).toJson(QJsonDocument::Compact);
        }
        if (w[0] == "sign") return !item(name, part) ? "nothing" : !item(name, part)->isVisible() ? "not seen" : item(name, part)->property("icon").toString();
        if (w[0] == "page") return onPage(name, w.mid(2).join(' '));
        if (w[0] == "grab") return window.grabWindow().save(qEnvironmentVariable("OUT") + "/" + part + ".png") ? "ok" : "no picture";
        if (w[0] == "press") {
            auto* at = item(name, part);
            if (!at || !at->isVisible() || !at->isEnabled()) return "not to be pressed";
            for (auto* over = at->parentItem(); over; over = over->parentItem()) {
                if (!over->property("contentY").isValid()) continue;
                const double y = at->mapToItem(over, QPointF()).y(), below = y + at->height() - over->height();
                if (y < 0 || below > 0) over->setProperty("contentY", over->property("contentY").toDouble() + (y < 0 ? y : below));
            }
            QTest::mouseClick(&window, Qt::LeftButton, {}, at->mapToScene(QPointF(at->width() / 2, at->height() / 2)).toPoint());
            return "ok";
        }
        if (w[0] == "close") {
            if (!core.deactivate(name)) return "not open";
            if (!QTest::qWaitFor([&] { return core.state(name) == State::Registered; }, 5000)) return "slow";
            QFile maps("/proc/self/maps");
            return maps.open(QIODevice::ReadOnly) && maps.readAll().contains(("/" + name + "/view/").toUtf8()) ? "mapped" : "gone";
        }
        return "what?";
    };
    QByteArray buffered;
    QSocketNotifier input(STDIN_FILENO, QSocketNotifier::Read);
    QObject::connect(&input, &QSocketNotifier::activated, &app, [&] {
        char chunk[512];
        const auto size = ::read(STDIN_FILENO, chunk, sizeof chunk);
        if (size <= 0) return app.quit();
        buffered.append(chunk, size);
        for (qsizetype end; (end = buffered.indexOf('\n')) >= 0;) {
            const auto line = buffered.left(end);
            buffered.remove(0, end + 1);
            std::printf("= %s\n", qPrintable(carryOut(QString::fromUtf8(line).split(' '))));
            std::fflush(stdout);
        }
    });
    std::printf("listening\n");
    std::fflush(stdout);
    return app.exec();
}
