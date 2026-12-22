#include "AudioLink.h"
#include "Wire.h"
#include <QFile>
#include <QJsonDocument>
#include <cerrno>
#include <cstring>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace ivx::ui {

AudioLink::~AudioLink() {
    if (fd_ >= 0) ::close(fd_);
}

void AudioLink::open() {
    const QByteArray file = QFile::encodeName(path_);
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    if (file.size() >= qsizetype(sizeof address.sun_path)) return qWarning("%s: too long a path", file.constData());
    std::memcpy(address.sun_path, file.constData(), size_t(file.size()));
    fd_ = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd_ < 0 || ::connect(fd_, reinterpret_cast<const sockaddr*>(&address), sizeof address) != 0) return close();
    readable_ = std::make_unique<QSocketNotifier>(fd_, QSocketNotifier::Read);
    connect(readable_.get(), &QSocketNotifier::activated, this, &AudioLink::read);
    emit opened();
}

bool AudioLink::send(const QJsonObject& packet) {
    if (fd_ < 0) return false;
    auto numbered = packet;
    numbered["id"] = ++id_;
    const auto text = QJsonDocument(numbered).toJson(QJsonDocument::Compact);
    return ::send(fd_, text.constData(), size_t(text.size()), MSG_NOSIGNAL | MSG_DONTWAIT) == text.size();
}

void AudioLink::read() {
    QByteArray buffer(audio::wire::MaxEvent, Qt::Uninitialized);
    const auto size = ::recv(fd_, buffer.data(), size_t(buffer.size()), MSG_TRUNC);
    if (size < 0 && (errno == EAGAIN || errno == EINTR)) return;
    if (size <= 0 || size > buffer.size()) return close();
    const auto document = QJsonDocument::fromJson(buffer.left(size));
    if (!document.isObject()) return close();
    // It works only once it says who we are: a refusal must not reset the wait.
    if (document["event"] == "Hello") backoff_ = 250;
    emit packet(document.object());
}

void AudioLink::close() {
    if (readable_) {
        readable_->setEnabled(false);
        readable_.release()->deleteLater();  // we may be in its signal
    }
    if (fd_ >= 0) ::close(std::exchange(fd_, -1));
    retry_.start(backoff_);
    backoff_ = std::min(backoff_ * 2, 5000);
    emit lost();
}

}  // namespace ivx::ui
