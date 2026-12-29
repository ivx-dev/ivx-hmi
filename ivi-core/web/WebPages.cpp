// Pages of plugins, with Qt WebEngine. A page's address is ivx-card://NAME/, answered here from the plugin's folder web/:
// no socket is opened, and a page reaches its own plugin alone. Of the network it has the hosts that its plugin.yaml names
// (`hosts`), by https, and so has a frame of one of them within it; every other address is blocked. Such a frame is told
// who shows it by IVX_PAGES_ADDRESS, https://… or http://localhost:…, as its Referer: YouTube's player refuses without one.
// Where it is not set, no page reaches any host.
//
//   GET  /FILE       a file of web/; …/scenes/NAME/N.webp that is not there: the catalog's
//   GET  /-/ivx.js   what a page has of its plugin (ivx.js)
//   GET  /-/nina.js  and of Nina, where she serves the card (nina.js)
//   GET  /-/avatar/PLUGIN     for the page of the settings: a plugin's small picture; its answers `plugins` and `market` name it, `avatar`
//   GET  /-/face/PERSON/FACE  and the large one of a person that is installed, as they wear FACE, a folder of theirs; nina: herself, in one of her looks
//   GET  /-/font     the car's typeface, a file of the image (ivx.js names it)
//   POST /-/ready    the page listens: it is told the state, from then on at each change
//   POST /-/look     {line, standIn, height, act, on, off, dials, mark}: for the Frame and the car's dials
//   POST /-/call     {operation, arguments}: a call of the plugin's node; {came, answer}, when it is there
#include "WebPages.h"

#include <QWebEngineScript>
#include <atomic>

#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMouseEvent>
#include <QPointer>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <QWebEngineUrlRequestInfo>
#include <QWebEngineUrlRequestInterceptor>
#include <QWebEngineUrlRequestJob>
#include <QWebEngineUrlScheme>
#include <QWebEngineUrlSchemeHandler>
#include <QtWebEngineQuick/qquickwebengineprofile.h>
#include <QtWebEngineQuick/qtwebenginequickglobal.h>
#include <QtGui/qtestsupport_gui.h>
#include <algorithm>
#include <map>
#include <set>
#include <signal.h>

static void resources() { Q_INIT_RESOURCE(web); }

// QtGui's, exported for Qt Test: a touch as if it came from a screen. An event made by hand has no position in its window.
Q_GUI_EXPORT bool qt_handleTouchEventv2(QWindow* window, const QPointingDevice* device, const QList<QEventPoint>& points, Qt::KeyboardModifiers mods);

namespace ivx {
namespace {

constexpr auto Scheme = "ivx-card";
// The engine runs no full collection of its own in these pages: they never go and never rest as a browser's tab does, and
// what a request or a drawing leaves (the engine's own objects, outside the script's memory and its bounds) is freed by
// that alone. An idle Settings page grew by about 1 MiB a minute until the bound below ended its process (bugs.md #16,
// 29 December 2026: 1200 requests in two minutes added 20 MiB; with a full collection every ten seconds the same stayed
// flat at 55 MiB). So the engine is given its collection as a function under this name, and the script below, put into
// every document before anything of it runs, takes it away (the name stays, empty and read-only: the engine's property
// cannot be deleted): a page of ours keeps it in that script's own closure, every other document (a frame from the
// network, YouTube's player) loses it. What a page could do with it, a page can do by
// asking for much memory: it gives no access, only the convenience (revisor's ruling, 29 December 2026).
constexpr auto CollectAs = "__ivxCollect";
// Not on a clock alone: once a page has asked or drawn since the last one, at most this often, when the page is idle, and
// never while Nina speaks or hears (the page asks first, /-/collect). How long it took is told (/-/collected) and logged.
constexpr int CollectEveryMs = 30000;
std::atomic<bool> herVoice{false};  // she speaks or hears now (the System UI's persona)

QString collector() {
    return QString(R"js((() => {
  const take = globalThis.%1;
  // the engine makes it so that it cannot be deleted, but written: no document has it after this line, ours neither
  try { globalThis.%1 = undefined; Object.defineProperty(globalThis, "%1", {writable: false}); } catch (_) {}
  if (typeof take !== "function" || location.protocol !== "%2:" || window !== window.top) return;
  const send = globalThis.fetch.bind(globalThis);
  let did = false; // asked or drew since the last collection
  globalThis.fetch = function (...a) { did = true; return send(...a); };
  const mark = (of, names) => names.forEach((name) => {
    const own = of && of[name];
    if (typeof own === "function") of[name] = function (...a) { did = true; return own.apply(this, a); };
  });
  mark(XMLHttpRequest.prototype, ["send"]);
  mark(globalThis.CanvasRenderingContext2D && CanvasRenderingContext2D.prototype, ["stroke", "fill", "fillText", "drawImage", "clearRect", "putImageData"]);
  const post = (path, body) => send(path, {method: "POST", body: JSON.stringify(body)}).then((r) => r.json());
  let busy = false;
  const once = async () => {
    if (!did || busy) return;
    busy = true;
    try {
      const may = await post("/-/collect", {}).catch(() => ({}));
      if (!may.now) return; // she speaks or hears: the next time
      did = false;
      const begun = performance.now();
      let how = "major, async";
      try { await take({type: "major", execution: "async"}); } catch (_) { how = "plain"; take(); }
      post("/-/collected", {ms: Math.round(performance.now() - begun), how}).catch(() => {});
    } finally { busy = false; }
  };
  setInterval(() => (globalThis.requestIdleCallback ? requestIdleCallback(once, {timeout: 5000}) : once()), %3);
})();)js").arg(QString::fromLatin1(CollectAs), QString::fromLatin1(Scheme)).arg(CollectEveryMs);
}
constexpr qint64 MaxAsked = 65536;
constexpr qint64 MaxPagesKiB = 200 * 1024;  // of its own memory, for the process that has all pages; looked at each second
// The engine does not see what touches leave in it (1 MiB each on a long page) and collects nothing for them. So from here
// on it is ended as soon as nobody looks at a page, and nobody sees that.
constexpr qint64 UnseenKiB = 100 * 1024;
// A frame's: YouTube's player grows in five minutes to 390 MiB and stays there (measured with the real one, 24 December 2026).
constexpr qint64 MaxFrameKiB = 500 * 1024;
using Job = QWebEngineUrlRequestJob;

QByteArray type(const QString& file) {
    static const std::map<QString, QByteArray> types{
        {"html", "text/html"}, {"js", "text/javascript"}, {"css", "text/css"}, {"json", "application/json"}, {"svg", "image/svg+xml"},
        {"webp", "image/webp"}, {"png", "image/png"}, {"jpg", "image/jpeg"}, {"woff2", "font/woff2"}, {"ttf", "font/ttf"}};
    const auto at = types.find(QFileInfo(file).suffix());
    return at == types.end() ? QByteArray() : at->second;
}

qint64 ofProcess(int pid, const char* what) {
    QFile status(QString("/proc/%1/status").arg(pid));
    if (!status.open(QIODevice::ReadOnly)) return 0;
    for (const auto& line : status.readAll().split('\n'))
        if (line.startsWith(what)) return line.mid(qstrlen(what)).simplified().split(' ')[0].toLongLong();
    return 0;
}
// What the process has for itself. Pictures it shares with the engine's others are not in it.
qint64 ownKiB(int pid) { return ofProcess(pid, "RssAnon:"); }

// The process of a frame from outside: the engine does not say it, but it has the pages' parent.
std::set<int> framesBeside(const std::set<int>& pages) {
    std::set<qint64> parents;
    for (const int pid : pages)
        if (const auto parent = pid > 1 ? ofProcess(pid, "PPid:") : 0; parent > 1) parents.insert(parent);
    std::set<int> out;
    if (parents.empty()) return out;
    for (const auto& name : QDir("/proc").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const int pid = name.toInt();
        if (!pid || pages.count(pid) || !parents.count(ofProcess(pid, "PPid:"))) continue;
        QFile line(QString("/proc/%1/cmdline").arg(pid));
        if (!line.open(QIODevice::ReadOnly)) continue;
        const auto words = line.readAll();  // the second: whose name could not be changed when it became a renderer
        if (words.contains("--type=renderer") || words.contains("--type=zygote")) out.insert(pid);
    }
    return out;
}

void answer(Job* job, const QJsonObject& with) {
    auto* body = new QBuffer(job);
    body->setData(QJsonDocument(with).toJson(QJsonDocument::Compact));
    body->open(QIODevice::ReadOnly);
    job->reply("application/json", body);
}

// One line in the log for each request that a page is refused: whose page, and the scheme and host asked for. Nothing else of
// the address, which may hold what is private. A page that goes on asking fills nothing: past Lines in a minute they are
// counted, for each page by itself, so none hides another's.
class Refusals {
public:
    void say(const QString& page, const QUrl& to) {
        look();
        auto& its = pages_[page];
        if (its.said == 0) its.since.start();
        if (its.said == Lines) return void(++its.more);
        ++its.said;
        qWarning("the page %s asked for %s://%s: refused", qPrintable(page), qPrintable(to.scheme().left(20)), qPrintable(to.host(QUrl::FullyEncoded).left(100)));
    }
    void look() {  // each second
        for (auto at = pages_.begin(); at != pages_.end();) {
            const auto& [page, its] = *at;
            if (!its.since.hasExpired(60000)) {
                ++at;
                continue;
            }
            if (its.more) qWarning("the page %s: %lld more requests refused within a minute", qPrintable(page), its.more);
            at = pages_.erase(at);
        }
    }

private:
    static constexpr int Lines = 20;
    struct Page {
        QElapsedTimer since;
        int said = 0;
        qint64 more = 0;
    };
    std::map<QString, Page> pages_;  // names of plugins, so a few
};

// What scrolls and has this in it.
QQuickItem* listAround(const QQuickItem* view) {
    for (auto* over = view ? view->parentItem() : nullptr; over; over = over->parentItem())
        if (over->property("interactive").toBool() && over->property("contentHeight").toDouble() > over->height() + 1) return over;
    return nullptr;
}

}  // namespace

// What Page.qml has of its plugin's page.
class PageLink : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString line MEMBER line NOTIFY looked FINAL)
    Q_PROPERTY(bool standIn MEMBER standIn NOTIFY looked FINAL)
    Q_PROPERTY(double height MEMBER height NOTIFY looked FINAL)
    Q_PROPERTY(QString act MEMBER act NOTIFY looked FINAL)
    Q_PROPERTY(bool on MEMBER on NOTIFY looked FINAL)
    Q_PROPERTY(bool off MEMBER off NOTIFY looked FINAL)
    Q_PROPERTY(bool dials MEMBER dials NOTIFY looked FINAL)
    Q_PROPERTY(QRectF mark MEMBER mark NOTIFY looked FINAL)
    Q_PROPERTY(QPoint rest MEMBER rest NOTIFY looked FINAL)
    Q_PROPERTY(double begun MEMBER begun NOTIFY looked FINAL)

public:
    using QObject::QObject;
    QStringList hosts;  // the plugin's
    WebPages::Other other;  // of the page of the settings; else none
    WebPages::Pictures pictures;  // and these
    WebPages::Titles titles;
    std::function<void(const QUrl&)> refusal;
    Q_INVOKABLE void refused(const QUrl& to) const { if (refusal) refusal(to); }
    // Whether a frame within the page may go there.
    Q_INVOKABLE bool framed(const QUrl& to) const { return to.scheme() == "about" || reaches(hosts, to); }
    static bool reaches(const QStringList& hosts, const QUrl& to) {
        return to.scheme() == "https" && to.port(443) == 443 && std::any_of(hosts.begin(), hosts.end(), [&](const QString& host) {
            return host.startsWith("*.") ? to.host().endsWith(host.mid(1)) : to.host() == host;
        });
    }
    QString line;
    bool standIn = false;
    double height = 0;
    QString act;         // the sign of the one button at the end of a compact card's line; empty: none
    bool on = false;     // something goes on in it
    bool off = false;    // it cannot be pressed now
    bool dials = false;  // both dials are the page's now
    QRectF mark;         // where the dial stands in it; empty: nowhere
    double begun = 0;    // when what plays in it was begun anew, ms; 0: nothing was
    QString wants;       // the node of its menu it asks for
    QPoint rest;         // how many of its places are before that one and after it
    bool pressed = false;  // a finger is down, anywhere in the window
    QPointer<QQuickItem> view;

    void call(Job* job, const QJsonObject& asked) {
        const auto id = ++last_;
        waiting_[id] = job;
        if (other && asked["operation"] == "settings_of") {
            const auto answer = [self = QPointer(this), id](bool came, const QVariantMap& with) { if (self) self->answered(id, came, with); };
            if (!other(asked["arguments"].toObject().toVariantMap(), answer)) answered(id, false, {});
            return;
        }
        emit called(id, asked["operation"].toString(), asked["arguments"].toObject().toVariantMap());
    }
    Q_INVOKABLE void answered(qint64 id, bool came, const QVariantMap& with) {
        const auto at = waiting_.find(id);
        if (at == waiting_.end()) return;
        const auto job = at->second;
        waiting_.erase(at);
        if (job) answer(job, {{"came", came}, {"answer", pictured(QJsonObject::fromVariantMap(with))}});
    }
    // Where the car's plugins and the marketplace's stand in an answer, each has the address of its picture and its name for a person, if it has them.
    QJsonObject pictured(QJsonObject with) const {
        for (const QString list : {"plugins", "offers"}) {
            if (!pictures || !titles || !with[list].isArray()) continue;
            auto all = with[list].toArray();
            for (auto one : all) {
                auto plugin = one.toObject();
                const auto name = plugin["name"].toString();
                if (const auto title = titles(name); !title.isEmpty()) plugin["title"] = title;
                if (!pictures(name, {}).isEmpty()) plugin["avatar"] = "/-/avatar/" + name + "?" + plugin["version"].toString();  // another version's is another address
                one = plugin;
            }
            with[list] = all;
        }
        return with;
    }
    // What of it is on the screen, in the scene.
    static QRectF part(const QQuickItem* page) {
        if (!page || !page->isVisible() || !page->window()) return {};
        auto left = page->mapRectToScene(QRectF({}, page->size())) & QRectF({}, QSizeF(page->window()->size()));
        for (const auto* over = page->parentItem(); over; over = over->parentItem())
            if (over->clip()) left &= over->mapRectToScene(QRectF({}, over->size()));
        return left;
    }
    // All of it is on the screen.
    Q_INVOKABLE static bool seen(const QQuickItem* page) {
        const auto left = part(page);
        if (left.isEmpty()) return false;
        const auto whole = page->mapRectToScene(QRectF({}, page->size()));
        return left.width() >= whole.width() - 2 && left.height() >= whole.height() - 2;
    }
    // What it stands in is not being scrolled: no finger is down, and it is where it was when this was asked last.
    Q_INVOKABLE bool rests(const QQuickItem* page) {
        const auto* list = listAround(page);
        const double y = list ? list->property("contentY").toDouble() : 0;
        return std::exchange(restsAt_, y) == y && !pressed && !(list && list->property("moving").toBool());
    }
    // The dial stands somewhere in what it stands in (system-ui/qml/Page.qml): that is in view, and stays so.
    Q_INVOKABLE static bool pointed(const QQuickItem* page) {
        const auto* list = listAround(page);
        const auto* in = list ? list->property("contentItem").value<QQuickItem*>() : nullptr;
        if (in)
            for (const auto* own : in->childItems())
                if (own->isVisible() && own->objectName().endsWith(".mark")) return true;
        return false;
    }
    // What it stands in is scrolled, no further than needed, until all of it is there.
    Q_INVOKABLE static void bring(QQuickItem* card) {
        for (auto* over = card ? card->parentItem() : nullptr; over; over = over->parentItem()) {
            if (!over->property("interactive").toBool() || !over->property("contentHeight").isValid() || over->property("contentHeight").toDouble() <= over->height() + 1) continue;
            const double y = card->mapToItem(over, QPointF()).y(), below = y + card->height() - over->height();
            const double by = y < 0 || card->height() > over->height() ? y : std::max(0., below);
            const double last = over->property("contentHeight").toDouble() - over->height();
            over->setProperty("contentY", std::clamp(over->property("contentY").toDouble() + by, 0., last));
            return;
        }
    }
    // As JavaScript's own text for this value.
    Q_INVOKABLE static QString text(const QVariantMap& value) {
        return QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(value)).toJson(QJsonDocument::Compact));
    }

signals:
    void ready();
    void touched(bool own);  // what began now is for the page itself: a slider, a list that scrolls
    void rolled(double by);  // a wheel that is not
    void looked();
    void viewAsked(const QString& view);
    void called(qint64 id, const QString& operation, const QVariantMap& arguments);

private:
    double restsAt_ = 0;
    std::map<qint64, QPointer<Job>> waiting_;
    qint64 last_ = 0;
};

namespace {

class Pages final : public QWebEngineUrlSchemeHandler {
public:
    struct Page {
        QString root;  // the folder web/
        QPointer<PageLink> link;
    };
    std::map<QString, Page> pages;

    void requestStarted(Job* job) override {
        const auto url = job->requestUrl();
        const auto at = pages.find(url.host());
        // The first page of a view has no initiator; whatever a page asks for has, and may ask of its own plugin only.
        const auto by = job->initiator();
        if (at == pages.end() || !at->second.link || (!by.isEmpty() && (by.scheme() != Scheme || by.host() != url.host())))
            return job->fail(Job::RequestDenied);
        auto& [root, link] = at->second;
        const auto path = url.path();
        if (job->requestMethod() == "POST") {
            if (by.isEmpty()) return job->fail(Job::RequestDenied);  // nobody says who asks
            QByteArray body;
            if (auto* in = job->requestBody(); in && (in->isOpen() || in->open(QIODevice::ReadOnly))) body = in->read(MaxAsked + 1);
            const auto asked = QJsonDocument::fromJson(body);
            if (body.size() > MaxAsked || !asked.isObject()) return job->fail(Job::RequestFailed);
            if (path == "/-/call") return link->call(job, asked.object());
            if (path == "/-/look") {
                link->line = asked["line"].toString().left(200);
                link->standIn = asked["standIn"].toBool();
                link->height = qBound(0., asked["height"].toDouble(), 20000.);
                link->act = asked["act"].toString().left(20);
                link->on = asked["on"].toBool();
                link->off = asked["off"].toBool();
                link->dials = asked["dials"].toBool();
                const auto mark = asked["mark"].toArray();
                link->mark = mark.size() == 4 ? QRectF(mark[0].toDouble(), mark[1].toDouble(), mark[2].toDouble(), mark[3].toDouble()) : QRectF();
                link->begun = asked["begun"].toDouble();
                const auto rest = asked["rest"].toArray();
                link->rest = {rest[0].toInt(), rest[1].toInt()};
                // Said with every look until the page takes it back; asked once.
                if (const auto wants = asked["view"].toString().left(110); std::exchange(link->wants, wants) != wants && !wants.isEmpty()) emit link->viewAsked(wants);
                emit link->looked();
            } else if (path == "/-/room") {  // from where to where of its height is on the screen
                const auto room = PageLink::part(link->view);
                const auto own = room.isEmpty() ? room : link->view->mapRectFromScene(room);
                return answer(job, {{"top", own.top()}, {"bottom", own.bottom()}});
            } else if (path == "/-/touch") {
                emit link->touched(asked["own"].toBool());
            } else if (path == "/-/wheel") {
                emit link->rolled(asked["by"].toDouble());
            } else if (path == "/-/ready") {
                emit link->ready();
            } else if (path == "/-/collect") {  // whether a page of ours may collect now: not while she speaks or hears
                return answer(job, {{"now", !herVoice.load()}});
            } else if (path == "/-/collected") {
                qInfo("pages: a full collection in %d ms (%s, from %s)", qBound(0, asked["ms"].toInt(), 600000),
                      qPrintable(asked["how"].toString().left(20)), qPrintable(url.host()));
            } else {
                return job->fail(Job::UrlNotFound);
            }
            return answer(job, {});
        }
        if (job->requestMethod() != "GET") return job->fail(Job::RequestDenied);
        if (path == "/-/font") {
            const auto file = QStandardPaths::locate(QStandardPaths::GenericDataLocation, "fonts/truetype/RobotoFlex.ttf");
            auto* font = new QFile(file, job);
            if (file.isEmpty() || !font->open(QIODevice::ReadOnly)) return job->fail(Job::UrlNotFound);
            return job->reply("font/ttf", font);
        }
        static const QRegularExpression picture("\\A/-/(?:avatar/([a-z0-9-]+)|face/([a-z0-9-]+)/([a-z0-9-]+))\\z");
        if (const auto of = picture.match(path); of.hasMatch() && link->pictures) {
            const auto bytes = of.hasCaptured(1) ? link->pictures(of.captured(1), {}) : link->pictures("persona-" + of.captured(2), of.captured(3));
            if (bytes.isEmpty()) return job->fail(Job::UrlNotFound);
            auto* body = new QBuffer(job);
            body->setData(bytes);
            body->open(QIODevice::ReadOnly);
            return job->reply("image/webp", body);
        }
        // The pictures behind Live's cards are the catalog's own: live/scenes/NAME/N.webp.
        static const QRegularExpression scene("/scenes/([a-z]+/\\d)(\\.sm)?\\.webp$");
        const auto drawn = QFile::exists(root + path) ? QRegularExpressionMatch() : scene.match(path);
        const auto file = drawn.hasMatch() ? ":/qt/qml/IVX/Catalog/scenes/" + drawn.captured(1) + ".webp" : path == "/-/ivx.js" || path == "/-/nina.js" ? ":/ivx/web/" + path.mid(3) : QFileInfo(root + path).canonicalFilePath();
        const auto kind = type(file);
        if (kind.isEmpty() || (!file.startsWith(":/") && !file.startsWith(root + "/"))) return job->fail(Job::UrlNotFound);
        auto* from = new QFile(file, job);
        if (!from->open(QIODevice::ReadOnly)) return job->fail(Job::UrlNotFound);
        job->reply(kind, from);
    }
};

// Everything that is not a page's own address or a host of its plugin's: refused before it leaves the process.
class Shut final : public QWebEngineUrlRequestInterceptor {
public:
    bool named() const { return !us_.isEmpty(); }
    Shut(const Pages& pages, Refusals& refusals) : pages_(pages), refusals_(refusals) {
        const QUrl us(qEnvironmentVariable("IVX_PAGES_ADDRESS"), QUrl::StrictMode);
        const bool own = us.scheme() == "http" && us.host() == "localhost";
        if (us.isValid() && (own || us.scheme() == "https") && !us.host().isEmpty()) us_ = us.toEncoded();
    }

private:
    void interceptRequest(QWebEngineUrlRequestInfo& info) override {
        const auto to = info.requestUrl(), by = info.initiator();
        if (to.scheme() == "data" || to.scheme() == "blob") return;
        if (to.scheme() == Scheme) {  // a page's own, and not what a host sent into its frame
            // Nobody asks for a view's first page. What is asked in nobody's name otherwise comes from a frame that hides whose it is.
            const bool first = by.isEmpty() && info.resourceType() == QWebEngineUrlRequestInfo::ResourceTypeMainFrame;
            if (!first && (by.scheme() != Scheme || by.host() != to.host())) refuse(info);
            return;
        }
        if (us_.isEmpty()) return refuse(info);  // nobody has said who shows it: then nobody outside is asked
        // Who asks is a page, or what a host of a page's plugin sent: that is only in a frame of this page.
        const bool page = by.scheme() == Scheme;
        const bool may = std::any_of(pages_.pages.begin(), pages_.pages.end(), [&](const auto& one) {
            const auto& [name, its] = one;
            return its.link && (page ? by.host() == name : PageLink::reaches(its.link->hosts, by)) && PageLink::reaches(its.link->hosts, to);
        });
        if (!may) return refuse(info);
        if (page && info.resourceType() == QWebEngineUrlRequestInfo::ResourceTypeSubFrame) info.setHttpHeader("Referer", us_);
    }

    void refuse(QWebEngineUrlRequestInfo& info) const {
        info.block(true);
        const auto by = info.initiator(), over = info.firstPartyUrl();
        QString page = by.scheme() == Scheme ? by.host() : over.scheme() == Scheme ? over.host() : QString();
        for (const auto& [name, its] : pages_.pages)  // a frame of one of its hosts
            if (page.isEmpty() && its.link && PageLink::reaches(its.link->hosts, by)) page = name;
        refusals_.say(pages_.pages.count(page) ? page : "(unknown)", info.requestUrl());
    }

    const Pages& pages_;
    Refusals& refusals_;
    QByteArray us_;
};

// A mouse on a page is a finger, as it is on every other panel: Chromium scrolls by a touch and not by a held mouse. Its
// press and what follows go to the window as the touches of a screen of our own.
// A page that is as high as its content has nothing to scroll, yet the engine keeps a finger that is on it. So a drag up or
// down that is not for something in the page (the page says so as it begins, ivx.js) scrolls what the page stands in.
class Finger final : public QObject {
public:
    Finger(QQuickItem* view, PageLink* link, QObject* parent) : QObject(parent), view_(view), link_(link) {
        connect(link, &PageLink::touched, this, [this](bool own) { free_ = !own; });
        connect(link, &PageLink::rolled, this, [this](double by) {
            if (auto* list = around()) scroll(list, list->property("contentY").toDouble() + by);
        });
        connect(view, &QQuickItem::windowChanged, this, [this](QQuickWindow* window) { on(window); });
        on(view->window());
    }

private:
    static const QPointingDevice* screen() {  // known to Qt, or its touches are nobody's
        static const auto* device = QTest::createTouchDevice();
        return device;
    }
    void on(QQuickWindow* window) {
        if (window_) window_->removeEventFilter(this);
        window_ = window;
        down_ = false;
        if (window) window->installEventFilter(this);
    }
    bool under(QPointF scene) const {  // seen there, and not cut off by what the page is scrolled in
        if (!view_ || !view_->isVisible() || !view_->contains(view_->mapFromScene(scene))) return false;
        for (const auto* over = view_->parentItem(); over; over = over->parentItem())
            if (over->clip() && !over->contains(over->mapFromScene(scene))) return false;
        return true;
    }
    QQuickItem* around() const { return listAround(view_); }
    static void scroll(QQuickItem* list, double to) {
        QMetaObject::invokeMethod(list, "cancelFlick");
        list->setProperty("contentY", std::clamp(to, 0., std::max(0., list->property("contentHeight").toDouble() - list->height())));
    }
    bool touch(QQuickWindow* window, QTouchEvent* event) {
        if (event->pointCount() != 1) return false;
        const auto& point = event->point(0);
        const auto at = point.scenePosition();
        if (event->type() == QEvent::TouchBegin) {
            free_ = false;
            list_ = nullptr;
            on_ = under(at);
            from_ = at;
            return false;
        }
        if (!on_ || away_) return false;
        const bool up = event->type() == QEvent::TouchEnd;
        if (!list_) {
            const auto by = at - from_;
            if (up || !free_ || std::abs(by.y()) < Slop || std::abs(by.y()) < std::abs(by.x()) || !(list_ = around())) return false;
            start_ = at.y();
            was_ = list_->property("contentY").toDouble();
            last_ = {double(event->timestamp()), at.y()};
            speed_ = 0;
            // The page sees it go far away and then its end: no press of anything.
            const auto away = at + QPointF(0, by.y() < 0 ? -200 : 200);
            const auto* device = event->pointingDevice();
            const auto id = point.id();
            QMetaObject::invokeMethod(this, [this, window = QPointer(window), device, id, away] {
                if (!window) return;
                away_ = true;
                qt_handleTouchEventv2(window, device, {QEventPoint(id, QEventPoint::Updated, away, window->mapToGlobal(away))}, {});
                away_ = false;
            }, Qt::QueuedConnection);
            return true;
        }
        if (const double time = event->timestamp(); time > last_.x()) {
            speed_ = 0.5 * speed_ + 0.5 * (at.y() - last_.y()) / (time - last_.x()) * 1000;
            if (time - last_.x() > 100) speed_ = 0;  // it rested
            last_ = {time, at.y()};
        }
        scroll(list_, was_ - (at.y() - start_));
        if (up) {
            if (std::abs(speed_) > 100) QMetaObject::invokeMethod(list_, "flick", Q_ARG(qreal, 0), Q_ARG(qreal, speed_));
            on_ = false;
        }
        return !up;
    }
    bool eventFilter(QObject* window, QEvent* event) override {
        const auto type = event->type();
        if (type == QEvent::TouchBegin || type == QEvent::MouseButtonPress) link_->pressed = true;
        if (type == QEvent::TouchEnd || type == QEvent::TouchCancel || type == QEvent::MouseButtonRelease) link_->pressed = false;
        if (type == QEvent::TouchBegin || type == QEvent::TouchUpdate || type == QEvent::TouchEnd)
            return touch(static_cast<QQuickWindow*>(window), static_cast<QTouchEvent*>(event));
        if (type == QEvent::TouchCancel) on_ = false;
        if (type != QEvent::MouseButtonPress && type != QEvent::MouseMove && type != QEvent::MouseButtonRelease && type != QEvent::MouseButtonDblClick)
            return false;
        const auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->source() != Qt::MouseEventNotSynthesized || mouse->deviceType() == QInputDevice::DeviceType::TouchScreen) return false;
        if (type == QEvent::MouseButtonPress && mouse->button() == Qt::LeftButton) down_ = under(mouse->scenePosition());
        else if (type == QEvent::MouseButtonPress || type == QEvent::MouseButtonDblClick) return down_;  // a press came before a double one
        if (!down_) return false;
        const bool up = type == QEvent::MouseButtonRelease;
        if (up && mouse->button() != Qt::LeftButton) return true;
        if (up) down_ = false;
        const bool press = type == QEvent::MouseButtonPress;
        const QEventPoint point(1, press ? QEventPoint::Pressed : up ? QEventPoint::Released : QEventPoint::Updated, mouse->scenePosition(), mouse->globalPosition());
        qt_handleTouchEventv2(static_cast<QQuickWindow*>(window), screen(), {point}, mouse->modifiers());
        return true;
    }

    QPointer<QQuickItem> view_;
    QPointer<QQuickWindow> window_;
    PageLink* link_;  // of the same page
    bool down_ = false;
    static constexpr double Slop = 10;
    bool on_ = false, free_ = false, away_ = false;  // a touch began on the page; it is not for the page; it is seen to go
    QPointF from_, last_;                              // last: when, and how high
    double start_ = 0, was_ = 0, speed_ = 0;
    QPointer<QQuickItem> list_;  // that is scrolled now
};

class WebEnginePages final : public WebPages {
public:
    WebEnginePages() {
        resources();
        QObject::connect(&look_, &QTimer::timeout, [this] { bound(); });
        look_.start(1000);
    }

    // Shut is asked of every request. But the engine also connects without one: a preconnect, WebTransport, a relay of a call
    // between browsers. All of it goes by the proxy that it is told, so that is one where nobody is (port 1 of the device
    // itself), but for the hosts by https; that call's UDP is off (prepareWebPages). It reads this when it starts, and never again.
    void reach(const QStringList& all) override {
        if (profile_) return qWarning("the pages' engine runs already: new hosts are reached from the next start");
        auto flags = qgetenv("QTWEBENGINE_CHROMIUM_FLAGS");
        // A proxy of somebody else's, or none by force, would undo this: then there are no pages at all (make).
        static const QRegularExpression proxied("--(no-)?proxy-");
        if (proxied.match(QString::fromUtf8(flags)).hasMatch()) {
            shutFor_ = "the pages' engine is given a proxy (QTWEBENGINE_CHROMIUM_FLAGS): no page is shown";
            return qCritical("%s", qPrintable(shutFor_));
        }
        QStringList hosts;
        for (const auto& host : all) {  // plugin.yaml was read more strictly (Plugin.cpp); this is where it would do harm
            if (plainHost(host)) hosts << host;
            else qWarning("not a host's name, and not reached: %s", qPrintable(host));
        }
        QStringList direct{"<-loopback>"};  // the device itself is no exception
        if (shut_.named())
            for (const auto& host : hosts) direct << "https://" + host + ":443";
        // Nor is any other name looked up: WebRTC asks for one without the proxy, and the name alone says something.
        if (flags.contains("--host-resolver-rules=")) qWarning("the pages' engine has names of somebody's: others are looked up");
        else {
            QStringList names{"MAP * ~NOTFOUND"};
            if (shut_.named())
                for (const auto& host : hosts) names << "EXCLUDE " + host;
            flags += " --host-resolver-rules=\"" + names.join(',').toLatin1() + '"';
        }
        qputenv("QTWEBENGINE_CHROMIUM_FLAGS", flags + " --proxy-server=http://127.0.0.1:1 --proxy-bypass-list=" + direct.join(';').toLatin1());
    }

private:
    void begin() {
        // One for all pages; without a storage name nothing of a page is kept. Only QML makes one.
        QQmlComponent made(&own_);
        made.setData("import QtWebEngine\nWebEngineProfilePrototype {}", {});
        prototype_.reset(made.create());
        if (prototype_) QMetaObject::invokeMethod(prototype_.get(), "instance", qReturnArg(profile_));
        if (!profile_ || !profile_->isOffTheRecord()) qFatal("no profile for the plugins' pages: %s", qPrintable(made.errorString()));
        profile_->installUrlSchemeHandler(Scheme, &pages_);
        profile_->setUrlRequestInterceptor(&shut_);
        QWebEngineScript collect;
        collect.setName("ivx-collect");
        collect.setSourceCode(collector());
        collect.setInjectionPoint(QWebEngineScript::DocumentCreation);
        collect.setWorldId(QWebEngineScript::MainWorld);
        collect.setRunsOnSubFrames(true);
        auto* scripts = profile_->property("userScripts").value<QObject*>();
        if (!scripts || !QMetaObject::invokeMethod(scripts, "insert", Q_ARG(QWebEngineScript, collect)))
            qWarning("the pages' collection is not put in: their memory grows until their process is ended");
    }

public:
    QQuickItem* make(QQmlEngine* engine, const PluginManifest& plugin, const QString& given, QObject* model, const Other& other, const Pictures& pictures, const Titles& titles, QString* error) override {
        if (!shutFor_.isEmpty()) {
            *error = shutFor_;
            return nullptr;
        }
        if (!profile_) begin();
        auto link = std::make_unique<PageLink>();
        // A finished page (`page`) that knows nothing of the car: it has all the room, as an opened panel, and what it is to
        // find of ours is put in before it begins.
        QJsonObject finished;
        for (const auto& p : plugin.ui["presentations"].toArray())
            if (p.toObject()["kind"] == given && p.toObject().contains("page")) finished = p.toObject();
        const auto kind = finished.isEmpty() ? given : QString("full");
        QString before;
        if (!finished.isEmpty()) {
            link->other = other;
            link->pictures = pictures;
            link->titles = titles;
            QStringList files{":/ivx/web/ivx.js"};
            if (plugin.served) files << ":/ivx/web/nina.js";
            if (finished.contains("before")) files << plugin.web + "/" + finished.value("before").toString();
            for (const auto& name : files) {
                QFile file(name);
                if (!file.open(QIODevice::ReadOnly)) {
                    *error = "cannot read " + name;
                    return nullptr;
                }
                before += QString::fromUtf8(file.readAll()) + "\n;\n";
            }
        }
        link->hosts = plugin.hosts;
        link->refusal = [refusals = refusals_, name = plugin.name](const QUrl& to) { refusals->say(name, to); };
        pages_.pages[plugin.name] = {plugin.web, link.get()};
        QUrl url;
        url.setScheme(Scheme);
        url.setHost(plugin.name);
        const auto page = finished.value("page").toString();
        url.setPath("/" + (finished.isEmpty() ? "index.html" : page.section('?', 0, 0)));
        url.setQuery(finished.isEmpty() ? "kind=" + kind + (shut_.named() ? "&named" : "") : page.section('?', 1));
        QQmlComponent component(engine, QUrl("qrc:/ivx/web/Page.qml"));
        std::unique_ptr<QObject> made(component.createWithInitialProperties(
            {{"model", QVariant::fromValue(model)}, {"link", QVariant::fromValue(static_cast<QObject*>(link.get()))},
             {"profile", QVariant::fromValue(static_cast<QObject*>(profile_))}, {"address", url}, {"kind", kind}, {"before", before}}));
        auto* item = qobject_cast<QQuickItem*>(made.get());
        if (!item) {
            *error = made ? QString("not an item") : QString("%1 %2").arg(component.status()).arg(component.errorString());
            return nullptr;
        }
        link.release()->setParent(item);
        shown_.emplace_back(item);
        if (auto* view = item->property("view").value<QQuickItem*>()) {
            auto* own = item->property("link").value<PageLink*>();
            own->view = view;
            new Finger(view, own, item);
        }
        made.release();
        return item;
    }

private:
    // Which page it is that takes so much is not known: they have one process, and all are loaded again (Page.qml).
    void bound() {
        refusals_->look();
        shown_.removeIf([](const auto& item) { return !item; });
        std::set<int> processes;
        for (const auto& item : shown_) {  // asked each time: a binding to it stays at the first one
            const auto* view = item->property("view").value<QQuickItem*>();
            if (view) processes.insert(int(view->property("renderProcessPid").toLongLong()));
        }
        // A frame that is ended says so to nobody: the pages that may have one are loaded again.
        for (const int pid : framesBeside(processes)) {
            const auto own = ownKiB(pid);
            if (own <= MaxFrameKiB) continue;
            qWarning("a frame's process %d has %lld MiB, more than %lld: it is ended", pid, own / 1024, MaxFrameKiB / 1024);
            ::kill(pid, SIGKILL);
            for (const auto& item : shown_) {
                const auto* link = item->property("link").value<PageLink*>();
                auto* view = item->property("view").value<QQuickItem*>();
                if (link && view && !link->hosts.isEmpty()) QMetaObject::invokeMethod(view, "reload");
            }
        }
        for (const int pid : processes) {
            const auto own = pid > 1 ? ownKiB(pid) : 0;
            if (own <= UnseenKiB) {
                small_ = true;
                unseen_ = 0;
            } else if (unseen_ = idle() ? unseen_ + 1 : 0; small_ && unseen_ > 3) {
                qInfo("the pages' process %d has %lld MiB and nobody looks at a page: a new one", pid, own / 1024);
                small_ = false;  // pages that need so much from the first are left alone
                unseen_ = 0;
                for (const auto& item : shown_) item->setProperty("renewed", true);
                ::kill(pid, SIGKILL);
                continue;
            }
            if (own <= MaxPagesKiB) continue;
            qWarning("the pages' process %d has %lld MiB, more than %lld: it is ended", pid, own / 1024, MaxPagesKiB / 1024);
            ::kill(pid, SIGKILL);
        }
    }

    // It is there and not to be seen: under the line of a small card on Home (Frame.qml).
    static bool clear(const QQuickItem* view) {
        for (; view; view = view->parentItem())
            if (view->opacity() == 0) return true;
        return false;
    }
    // None of the pages is on the screen, or in the pane folded away, nothing goes on in one, and no finger is down.
    bool idle() const {
        return std::none_of(shown_.begin(), shown_.end(), [](const auto& item) {
            const auto* link = item->property("link").template value<PageLink*>();
            return !link || link->on || link->pressed || item->property("kind") == "pane" || (PageLink::part(link->view).height() > 1 && !clear(link->view));
        });
    }

    QString shutFor_;  // why no page is shown
    QList<QPointer<QQuickItem>> shown_;
    int unseen_ = 0;      // so many looks that nobody looked
    bool small_ = false;  // the process has been under UnseenKiB
    QTimer look_;
    Pages pages_;
    std::shared_ptr<Refusals> refusals_ = std::make_shared<Refusals>();
    Shut shut_{pages_, *refusals_};
    QQmlEngine own_;
    std::unique_ptr<QObject> prototype_;
    QQuickWebEngineProfile* profile_ = nullptr;  // the prototype's; it goes before the two that it asks
};

}  // namespace

void prepareWebPages() {
    QWebEngineUrlScheme scheme(Scheme);
    scheme.setSyntax(QWebEngineUrlScheme::Syntax::Host);
    scheme.setFlags(QWebEngineUrlScheme::SecureScheme | QWebEngineUrlScheme::CorsEnabled | QWebEngineUrlScheme::FetchApiAllowed);
    QWebEngineUrlScheme::registerScheme(scheme);
    // All pages in one renderer: a car has not the memory for one each. What comes from outside is not in it: YouTube's
    // player has a process of its own (the engine must be told whose before any plugin is read). Their language is Live's, "Thu 24" and 24 hours,
    // whatever the device's is, until the car has a setting for it.
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", (qgetenv("QTWEBENGINE_CHROMIUM_FLAGS") + " --renderer-process-limit=1 --lang=en-GB"
        " --isolate-origins=https://www.youtube-nocookie.com"
        // Calls between browsers: no UDP but by a proxy, and that takes none (reach).
        " --force-webrtc-ip-handling-policy=disable_non_proxied_udp"
        // the engine's full collection as a function (CollectAs), taken away from every document but ours: no other js-flag
        " --js-flags=--expose-gc-as=" + QByteArray(CollectAs)).trimmed());
    QtWebEngineQuick::initialize();
}

std::unique_ptr<WebPages> makeWebPages() { return std::make_unique<WebEnginePages>(); }

void pagesHearHer(bool speaksOrHears) { herVoice = speaksOrHears; }

}  // namespace ivx

#include "WebPages.moc"
