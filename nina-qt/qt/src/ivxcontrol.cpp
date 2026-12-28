#include "ivxcontrol.h"
#include <QGuiApplication>
#include <algorithm>
#include <QLocalSocket>
#include <QQuickWindow>
#include <QSocketNotifier>
#include <unistd.h>

IvxControl::IvxControl(QQuickWindow *window, int in, FILE *out, std::function<void()> stop, bool nopos, QObject *parent)
    : QObject(parent), window_(window), in_(in), out_(out), stop_([stop = std::move(stop)](int) { stop(); }), nopos_(nopos) {
  connect(window_, &QQuickWindow::frameSwapped, this, &IvxControl::report);
  notifier_ = new QSocketNotifier(in_, QSocketNotifier::Read, this);
  connect(notifier_, &QSocketNotifier::activated, this, &IvxControl::readable);
}

IvxControl::IvxControl(QQuickWindow *window, const QString &path, std::function<void(int)> stop, bool nopos, QObject *parent)
    : QObject(parent), window_(window), in_(-1), out_(nullptr), stop_(std::move(stop)), nopos_(nopos), path_(path) {
  connect(window_, &QQuickWindow::frameSwapped, this, &IvxControl::report);
  socket_ = new QLocalSocket(this);
  retry_.setSingleShot(true);
  connect(&retry_, &QTimer::timeout, this, &IvxControl::dial);
  connect(socket_, &QLocalSocket::connected, this, &IvxControl::connected);
  connect(socket_, &QLocalSocket::disconnected, this, &IvxControl::lost);
  connect(socket_, &QLocalSocket::errorOccurred, this, [this] {
    if (socket_->state() != QLocalSocket::ConnectedState) lost(); // not there yet, or refused
  });
  connect(socket_, &QLocalSocket::readyRead, this, [this] {
    const QByteArray chunk = socket_->readAll();
    feed(chunk.constData(), chunk.size());
  });
  dial();
}

bool IvxControl::linked() const { return socket_ && socket_->state() == QLocalSocket::ConnectedState; }

void IvxControl::dial() {
  if (bye_) return;
  socket_->abort();
  socket_->connectToServer(path_);
}

void IvxControl::connected() {
  wait_ = FirstRetry;
  // A new connection starts from nothing: it says what it takes after her ready line again.
  two_ = three_ = four_ = false;
  pending_ = 0;
  buffer_.clear();
  skipping_ = false;
  emit asksChanged();
  if (!appId_.isEmpty()) print(QByteArray(Contract) + " ready " + appId_ + (nopos_ ? " nopos" : ""));
}

void IvxControl::lost() {
  if (bye_ || retry_.isActive()) return;
  window_->hide(); // gone for the compositor: the next System UI floats her before it shows her
  const bool asked = two_;
  two_ = three_ = four_ = false;
  pending_ = 0;
  if (asked) emit asksChanged();
  retry_.start(wait_);
  wait_ = std::min(wait_ * 2, int(LastRetry));
}

void IvxControl::ready(const QString &appId) {
  appId_ = appId.toUtf8();
  print(QByteArray(Contract) + " ready " + appId_ + (nopos_ ? " nopos" : ""));
}

void IvxControl::readable() {
  char chunk[512];
  const auto n = ::read(in_, chunk, sizeof chunk);
  if (n <= 0) { // the System UI closed her stdin: she ends
    notifier_->setEnabled(false);
    stop_(0);
    return;
  }
  feed(chunk, n);
}

void IvxControl::feed(const char *chunk, qsizetype n) {
  buffer_.append(chunk, n);
  for (qsizetype nl; (nl = buffer_.indexOf('\n')) >= 0;) {
    const QByteArray l = buffer_.left(nl);
    buffer_.remove(0, nl + 1);
    if (!skipping_ && l.size() <= 256) line(l.trimmed()); // longer: not the contract's
    skipping_ = false;
  }
  if (buffer_.size() > 256) { // a line too long, without its end yet: dropped up to its end
    buffer_.clear();
    skipping_ = true;
  }
}

bool IvxControl::ask(const QString &what) {
  if (!two_ || !Asks.contains(what.toLatin1())) return false;
  print("ask " + what.toLatin1());
  return true;
}

void IvxControl::step(int way) {
  if (three_) print(way > 0 ? "step right" : "step left");
  else if (way > 0) ask("small");
}

void IvxControl::state(const QByteArray &s) {
  static const QList<QByteArray> words{"asleep", "awake", "hearing", "speaking", "away"};
  if (!words.contains(s) || s == state_) return;
  state_ = s;
  if (two_) print("state " + s);
}

void IvxControl::look(const QByteArray &choice) {
  static const QList<QByteArray> words{"auto", "light", "dark"};
  if (!words.contains(choice) || choice == look_) return;
  look_ = choice;
  if (four_) print("look " + choice);
}

void IvxControl::daynight(const QByteArray &mode) {
  if ((mode != "day" && mode != "night") || mode == daynight_) return;
  daynight_ = mode;
  if (four_) print("daynight " + mode);
}

void IvxControl::line(const QByteArray &l) {
  if (l == "bye" || l.startsWith("bye ")) { // the System UI's verdict: she ends, and her supervisor starts her again
    if (bye_) return;
    bye_ = true;
    qWarning("nina-car: the System UI said %s", l.constData());
    stop_(1);
    return;
  }
  if (l == "speaks 2") { // from now on it takes her state and her asks
    if (two_) return;
    two_ = true;
    if (!state_.isEmpty()) print("state " + state_);
    emit asksChanged();
    return;
  }
  if (l == "pointer") {
    emit pointer();
    return;
  }
  if (l == "speaks 3") {
    three_ = true;
    return;
  }
  if (l == "speaks 4") { // from now on it takes day and night: what she has is said at once
    if (four_) return;
    four_ = true;
    if (!look_.isEmpty()) print("look " + look_);
    if (!daynight_.isEmpty()) print("daynight " + daynight_);
    return;
  }
  const QList<QByteArray> p = l.split(' ');
  if (p.size() != 7 || p[0] != "place") return;
  bool ok = true;
  qint64 v[6];
  for (int i = 0; i < 6 && ok; ++i) v[i] = p[i + 1].toLongLong(&ok);
  if (!ok || v[0] <= 0 || (p[6] != "0" && p[6] != "1")) return;
  pending_ = quint64(v[0]);
  placed_ = QRect(int(v[1]), int(v[2]), int(v[3]), int(v[4]));
  if (p[6] == "1" && !placed_.isEmpty()) { // shown: once a frame shows her there
    window_->setGeometry(placed_);
    window_->show();
    window_->requestUpdate(); // a frame even when nothing moved
    window_->update();
  } else { // hidden: no frame comes for a hidden window; her core, stream and state run on
    window_->hide();
    applied(pending_, placed_.topLeft(), placed_.width(), placed_.height(), false);
    pending_ = 0;
  }
}

void IvxControl::report() {
  if (!pending_ || !window_->isVisible()) return;
  applied(pending_, window_->position(), window_->width(), window_->height(), true);
  pending_ = 0;
}

// applied: nopos, "-" for x and y (her position is not observed: never the placed one passed off as seen)
void IvxControl::applied(quint64 rev, QPoint at, int w, int h, bool visible) {
  const QByteArray xy = nopos_ ? QByteArray("- -") : QByteArray::number(at.x()) + ' ' + QByteArray::number(at.y());
  print("applied " + QByteArray::number(rev) + ' ' + xy + ' ' + QByteArray::number(w) + ' ' + QByteArray::number(h) +
        (visible ? " 1" : " 0"));
}

void IvxControl::print(const QByteArray &l) {
  if (socket_) { // attached: said on the connection, or not at all (what she keeps is said again on the next)
    if (linked()) {
      socket_->write(l + '\n');
      socket_->flush();
    }
    return;
  }
  std::fputs(l.constData(), out_);
  std::fputc('\n', out_);
  std::fflush(out_);
}
