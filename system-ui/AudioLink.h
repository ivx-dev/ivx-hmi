#pragma once

#include <QJsonObject>
#include <QObject>
#include <QSocketNotifier>
#include <QTimer>
#include <memory>

namespace ivx::ui {

// A connection to ivx-audiod's port: one JSON object per packet (QLocalSocket has
// no SOCK_SEQPACKET). Lost, it is tried again after 250 ms, doubling to 5 s.
class AudioLink : public QObject {
    Q_OBJECT

public:
    explicit AudioLink(const QString& path) : path_(path) {
        retry_.setSingleShot(true);
        connect(&retry_, &QTimer::timeout, this, &AudioLink::open);
    }
    ~AudioLink() override;
    void open();
    bool send(const QJsonObject& packet);  // false: not connected, or it does not read

signals:
    void opened();
    void packet(const QJsonObject& packet);
    void lost();

private:
    void read();
    void close();

    const QString path_;
    int fd_ = -1;
    qint64 id_ = 0;
    std::unique_ptr<QSocketNotifier> readable_;
    QTimer retry_;
    int backoff_ = 250;
};

}  // namespace ivx::ui
