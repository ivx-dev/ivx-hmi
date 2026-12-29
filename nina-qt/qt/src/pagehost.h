// pagehost.h: her car pages in Nina Qt's web views, as the car's System UI has them (ivx-hmi ivi-core/web/WebPages.cpp),
// where her core is the car's (nina-car-core) and no IVI Core is there: the pages' files and their two scripts
// (/-/ivx.js, /-/nina.js) unchanged, under the car's own scheme (ivx-card://NAME/...), and what a page asks its plugin
// ("page": {path, body}) sent to her core at her pages' own door (-pages; nina-car core/carcore/pagedoor.go). What
// her core tells a page comes back as the car's System UI tells it (ivx.told with the page's state, ivx.heard).
// Nothing here reads either.
//
// One link per web view (PageView), as the car has (WebPages.cpp: a profile and a link for each): its look (the line
// under the title, its height) is that view's alone, and a page may ask only of its own plugin.
#pragma once
#include <QHash>
#include <QJsonObject>
#include <QTimer>
#include <QUrl>
#include <functional>
#include <QPointer>
#include <QObject>
#include <QWebEngineUrlSchemeHandler>
#include <memory>

class QGrpcServerStream;
class PageHost;
namespace nina::car::pages::v1::Pages { class Client; }

// PageView: one web view's link: the scheme's handler on its profile, its look, and what the page is told
class PageView : public QWebEngineUrlSchemeHandler {
  Q_OBJECT
  Q_PROPERTY(QString line READ line NOTIFY looked)
  Q_PROPERTY(double height READ height NOTIFY looked)
public:
  PageView(PageHost *host, QObject *parent) : QWebEngineUrlSchemeHandler(parent), host_(host) {}
  void requestStarted(QWebEngineUrlRequestJob *job) override;
  QString line() const { return line_; }
  double height() const { return height_; }
  void look(const QString &line, double height);

signals:
  void looked();
  // tell: JavaScript for the page of that plugin (the car's System UI's ivx.told and ivx.heard): runJavaScript it
  void tell(const QString &plugin, const QString &js);

private:
  PageHost *host_;
  QString line_;
  double height_ = 0;
};

class PageHost : public QObject {
  Q_OBJECT
public:
  // root: where the pages are: plugins/NAME/web/, ivi-core/web/{ivx,nina}.js and ivi-core/catalog/scenes (an ivx-hmi
  // checkout, until the pages move to nina-car); door: her pages' door ("unix:/path")
  PageHost(const QString &root, const QString &door, QObject *parent = nullptr);
  ~PageHost() override;
  static void registerScheme(); // before the application (QWebEngineUrlScheme)
  static QString page(const QString &name, const QString &kind) { return "ivx-card://" + name + "/index.html?kind=" + kind; }
  // view: a QML web view's profile (QQuickWebEngineProfile, one per view) given its link
  Q_INVOKABLE QObject *view(QObject *profile);
  // what the car puts into its settings page (plugins/settings/web/settings.html) before it begins (ivx-hmi ivi-core/web/WebPages.cpp): what a page
  // has of its plugin, and her transport
  Q_INVOKABLE QString beforeSettings() const;
  // id: a page's plugin id in the ledger (ivx manifests/addresses.yaml), by its name; 0: not hers
  static quint32 id(const QString &name);
  void serve(PageView *view, QWebEngineUrlRequestJob *job);
  // the two things a page asks of her core (serve's /-/ready and /-/call), apart from a web view for a test: ready, the
  // page listens; call, what it asks its plugin, answered once ({came: false}: no answer within AnswerMs)
  static constexpr int AnswerMs = 5000, FirstMs = 500, MostMs = 10000; // a call's deadline; the waits before it listens again
  void ready(const QString &plugin);
  void call(const QString &plugin, const QString &path, const QByteArray &body,
            std::function<void(const QJsonObject &)> answered);

private:
  // her core not there (a call unanswered or refused, a stream ended): what she is asked next goes by a channel of its
  // own (QtGrpc's HTTP/2 channel does not come back by itself: GrpcPort's), and the pages listen again after a wait,
  // 0.5 s doubling to 10 s (bugs.md #3: asked before her core made the door, nothing answered and nothing ended)
  void gone();
  void listen(const QString &plugin);
  void again(const QString &plugin);
  void tellAll(const QString &plugin, const QString &js);
  QString told(const QString &plugin) const;
  QString root_;
  std::unique_ptr<nina::car::pages::v1::Pages::Client> client_;
  QUrl url_;
  bool fresh_ = false; // the next ask: a channel of its own
  int wait_ = FirstMs;
  QHash<QString, int> listened_; // the pages that listen, by plugin: this stream's number (an older one's end is not this one's)
  QHash<QString, std::shared_ptr<QGrpcServerStream>> streams_;
  QHash<QString, QByteArray> states_; // a page's state as her core last told it (its JSON)
  QList<PageView *> views_;
};
