// DoorLook: PageHost's car mode (pagehost.h). In a car her pages are IVI Core's, over Theia, and her pages' door
// (nina-car carcore/pagedoor.go, -pages with -pages-group) carries her settings page alone, for one thing: day and
// night. Her typed panel (panel.proto) is fsttm-live's, pinned, and has no appearance, so Nina Qt reads it at the door
// (ivx-docs IVX-HMI-DAY v0.1 §2; revisor's ruling (c'), 27 December 2026). Of the door it uses two calls and nothing else:
//   Events, plugin 16 (settings)   her settings page's stream; of it only the event "appearance" {choice, daynight}
//   Call /api/appearance {do: "state"}, plugin 16   -> {choice, daynight}: asked after each stream begins, as the event
//                                                     is not kept for a stream that begins later
// Its stream ended (her core restarted, the socket not yet there), or its state's ask unanswered for 5 s (the link not
// there: asked before her core made the door, nothing answers and nothing ends, bugs.md #3): it lets that go and
// connects again after 0.5 s, doubling to 10 s, and keeps the last look meanwhile; what a connection let go answers
// late is not taken. Until a daynight is heard none is said (the System UI keeps Auto dark).
#pragma once
#include <QByteArray>
#include <QObject>
#include <QString>
#include <QTimer>
#include <functional>
#include <memory>

class DoorLook : public QObject {
  Q_OBJECT
public:
  static constexpr int FirstMs = 500, MostMs = 10000; // its waits before it connects again
  static constexpr int AnswerMs = 5000; // its state's ask unanswered this long: the link is not there (bugs.md #3)
  static constexpr const char *Path = "/api/appearance";
  static constexpr const char *State = R"({"do":"state"})";
  // Link: how the door is reached. call: a call's path and body, answered once (ok false: no answer); listen: the
  // settings page's stream from now on, each event's name and body, then ended once; the Stream returned stops it
  struct Link {
    using Answer = std::function<void(bool ok, const QByteArray &body)>;
    using Each = std::function<void(const QString &name, const QByteArray &body)>;
    std::function<void(const QByteArray &path, const QByteArray &body, Answer)> call;
    std::function<std::shared_ptr<void>(Each, std::function<void()> ended)> listen;
  };
#ifdef NINA_QT_GRPC
  static Link grpc(const QString &door, QObject *owner); // her pages' door ("unix:/path"), plugin 16
#endif
  explicit DoorLook(Link link, QObject *parent = nullptr);
  void start();
  QByteArray choice() const { return choice_; }     // auto | light | dark, or "": not yet told
  QByteArray daynight() const { return daynight_; } // day | night, or "": not yet heard
  // the car's screen, day or night, by the System UI's rule (system-ui/Appearance.h) on these two: light and dark hold,
  // auto (or not yet told) follows day or night, dark until that is heard
  static QString screenMode(const QByteArray &choice, const QByteArray &daynight) {
    if (choice == "light") return QStringLiteral("day");
    if (choice == "dark") return QStringLiteral("night");
    return daynight == "day" ? QStringLiteral("day") : QStringLiteral("night");
  }
  QString screenMode() const { return screenMode(choice_, daynight_); }
  int waitMs() const { return wait_; }              // the wait before it connects again

signals:
  void lookChanged();     // choice
  void daynightChanged(); // daynight

private:
  void connectNow();
  void later(); // this connection is over: again after wait_
  void take(const QByteArray &json); // {choice, daynight}: what of it is a word of theirs
  Link link_;
  std::shared_ptr<void> stream_;
  QTimer again_, quiet_; // quiet_: its state's ask not yet answered
  int wait_ = FirstMs;
  int run_ = 0; // this connection's number: what an earlier one answers or ends is not this one's
  QByteArray choice_, daynight_;
};
