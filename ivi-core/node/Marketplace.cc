#include "Marketplace.h"

#include <QJsonDocument>
#include <chrono>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace ivx {

std::optional<QJsonObject> askMarket(const QJsonObject& request, int ms) {
    struct Socket {
        int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        ~Socket() { ::close(fd); }
    } socket;
    sockaddr_un to{};
    to.sun_family = AF_UNIX;
    const auto path = qEnvironmentVariable("IVX_PLUGIND", "/run/ivx-plugind.sock").toUtf8();  // another in a test
    if (socket.fd < 0 || path.size() >= qsizetype(sizeof to.sun_path)) return std::nullopt;
    std::memcpy(to.sun_path, path.constData(), size_t(path.size()));
    if (::connect(socket.fd, reinterpret_cast<const sockaddr*>(&to), sizeof to) != 0) return std::nullopt;
    const auto line = QJsonDocument(request).toJson(QJsonDocument::Compact) + "\n";
    if (::send(socket.fd, line.constData(), size_t(line.size()), MSG_NOSIGNAL) != line.size()) return std::nullopt;
    using Clock = std::chrono::steady_clock;
    const auto until = Clock::now() + std::chrono::milliseconds(ms);
    QByteArray all;
    for (char some[4096]; all.size() < 4 << 20;) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(until - Clock::now()).count();
        pollfd on{socket.fd, POLLIN, 0};
        if (left <= 0 || ::poll(&on, 1, int(left)) <= 0) return QJsonObject();
        const auto n = ::read(socket.fd, some, sizeof some);
        if (n <= 0) break;
        all.append(some, n);
        if (all.endsWith('\n')) return QJsonDocument::fromJson(all).object();
    }
    return std::nullopt;
}

}  // namespace ivx
