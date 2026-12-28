#include "doorlook.h"
#include <QJsonDocument>
#include <QJsonObject>

DoorLook::DoorLook(Link link, QObject *parent) : QObject(parent), link_(std::move(link)) {
  again_.setSingleShot(true);
  connect(&again_, &QTimer::timeout, this, &DoorLook::connectNow);
  quiet_.setSingleShot(true);
  connect(&quiet_, &QTimer::timeout, this, [this] { // asked and never answered: no link; its stream let go
    stream_.reset();
    later();
  });
}

void DoorLook::start() { connectNow(); }

void DoorLook::later() {
  quiet_.stop();
  again_.start(wait_);
  wait_ = qMin(wait_ * 2, MostMs);
}

void DoorLook::connectNow() {
  const int run = ++run_;
  stream_.reset(); // the earlier one let go before this one begins
  stream_ = link_.listen(
      [this, run](const QString &name, const QByteArray &body) {
        if (run != run_ || name != "ev") return; // her panel's events come as "ev", the kind in their body
        const QJsonObject e = QJsonDocument::fromJson(body).object();
        if (e.value("ev").toString() != "appearance") return; // every other kind is not hers here
        wait_ = FirstMs;
        take(body);
      },
      [this, run] { // ended: again later, the look kept
        if (run == run_) later();
      });
  quiet_.start(AnswerMs);
  link_.call(Path, State, [this, run](bool ok, const QByteArray &body) {
    if (run != run_) return; // a connection let go: its look may be older than this one's
    quiet_.stop();
    if (!ok) return; // the stream's end brings it again
    wait_ = FirstMs;
    take(body);
  });
}

void DoorLook::take(const QByteArray &json) {
  const QJsonObject o = QJsonDocument::fromJson(json).object();
  const QByteArray c = o.value("choice").toString().toLatin1(), d = o.value("daynight").toString().toLatin1();
  if ((c == "auto" || c == "light" || c == "dark") && c != choice_) {
    choice_ = c;
    emit lookChanged();
  }
  if ((d == "day" || d == "night") && d != daynight_) {
    daynight_ = d;
    emit daynightChanged();
  }
}

#ifdef NINA_QT_GRPC
#include "grpcport.h"
#include "pages_client.grpc.qpb.h"
#include <QGrpcCallOptions>
#include <QGrpcCallReply>
#include <QGrpcHttp2Channel>
#include <QGrpcServerStream>

using namespace nina::car::pages::v1;

DoorLook::Link DoorLook::grpc(const QString &door, QObject *owner) {
  auto client = std::make_shared<Pages::Client>(); // the link's alone: no parent, or it is freed twice
  const QUrl url = GrpcPort::url(door);
  const auto of = [] {
    QGrpcCallOptions o;
    o.setMetadata(QMultiHash<QByteArray, QByteArray>{{"plugin", "16"}}); // her settings page (ivx manifests/addresses.yaml)
    return o;
  };
  Link l;
  l.call = [client, of, owner](const QByteArray &path, const QByteArray &body, Link::Answer answer) {
    PageCall c;
    c.setPath(QString::fromLatin1(path));
    c.setBody(body);
    std::shared_ptr<QGrpcCallReply> r(client->Call(c, of()).release());
    QObject::connect(r.get(), &QGrpcCallReply::finished, owner, [r, answer](const QGrpcStatus &st) {
      const auto a = st.isOk() ? r->read<PageAnswer>() : std::nullopt;
      answer(a && a->status() == 200, a ? a->body() : QByteArray());
    });
  };
  l.listen = [client, url, of, owner](Link::Each each, std::function<void()> ended) -> std::shared_ptr<void> {
    // a channel of its own at each connection (begun here, before the state's call): QtGrpc's HTTP/2 channel does not
    // come back by itself (GrpcPort's), so one that first met no socket never reached the door. In a car her view is
    // started with her core and asks before her core has made the door (bugfix, 28 December 2026: 0.18 s before):
    // the look the person chose was never heard (bugs.md #3)
    client->attachChannel(std::make_shared<QGrpcHttp2Channel>(url));
    std::shared_ptr<QGrpcServerStream> s(client->Events(PageNow{}, of()).release());
    QObject::connect(s.get(), &QGrpcServerStream::messageReceived, owner, [w = std::weak_ptr(s), each] {
      if (auto s = w.lock())
        if (const auto e = s->read<PageEvent>()) each(e->name(), e->body());
    });
    QObject::connect(s.get(), &QGrpcServerStream::finished, owner, [ended](const QGrpcStatus &) { ended(); });
    return s;
  };
  return l;
}
#endif
