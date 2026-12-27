#include "doorlook.h"
#include <QJsonDocument>
#include <QJsonObject>

DoorLook::DoorLook(Link link, QObject *parent) : QObject(parent), link_(std::move(link)) {
  again_.setSingleShot(true);
  connect(&again_, &QTimer::timeout, this, &DoorLook::connectNow);
}

void DoorLook::start() { connectNow(); }

void DoorLook::connectNow() {
  stream_ = link_.listen(
      [this](const QString &name, const QByteArray &body) {
        if (name != "ev") return; // her panel's events come as "ev", the kind in their body
        const QJsonObject e = QJsonDocument::fromJson(body).object();
        if (e.value("ev").toString() != "appearance") return; // every other kind is not hers here
        wait_ = FirstMs;
        take(body);
      },
      [this] { // ended: again later, the look kept (the stream is let go at the next connection, not in its own signal)
        again_.start(wait_);
        wait_ = qMin(wait_ * 2, MostMs);
      });
  link_.call(Path, State, [this](bool ok, const QByteArray &body) {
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
  client->attachChannel(std::make_shared<QGrpcHttp2Channel>(GrpcPort::url(door)));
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
  l.listen = [client, of, owner](Link::Each each, std::function<void()> ended) -> std::shared_ptr<void> {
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
