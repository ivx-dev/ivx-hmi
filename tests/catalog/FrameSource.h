// A stand-in for a projection's bridge, on its frame socket (the Android Auto plugin's bridge/FRAMES.md): it listens, takes
// one view at a time, sends frames in sealed memfds, and reads the touches back. For the catalog's tests.
#pragma once
#include <QJsonDocument>
#include <QJsonObject>
#include <QImage>
#include <QPainter>
#include <QRect>
#include <algorithm>
#include <QSocketNotifier>
#include <cstring>
#include <fcntl.h>
#include <memory>
#include <string>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <vector>

// The bridge's side: listens, takes one view at a time, sends frames, reads touches
struct Source {
    std::string path;
    int listening = -1, view = -1, accepted = 0;
    std::unique_ptr<QSocketNotifier> incoming, readable;
    std::vector<QJsonObject> touches;

    explicit Source(const std::string& at) : path(at) {
        sockaddr_un a{};
        a.sun_family = AF_UNIX;
        std::memcpy(a.sun_path, path.c_str(), path.size());
        listening = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
        ::unlink(path.c_str());
        if (::bind(listening, reinterpret_cast<sockaddr*>(&a), sizeof a) || ::listen(listening, 4)) qFatal("no frame socket");
        incoming = std::make_unique<QSocketNotifier>(listening, QSocketNotifier::Read);
        QObject::connect(incoming.get(), &QSocketNotifier::activated, [this] {
            const int c = ::accept4(listening, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
            if (c < 0) return;
            drop();   // a new view takes the old one's place
            view = c;
            ++accepted;
            readable = std::make_unique<QSocketNotifier>(view, QSocketNotifier::Read);
            QObject::connect(readable.get(), &QSocketNotifier::activated, [this] {
                char packet[1024];
                for (ssize_t n; (n = ::recv(view, packet, sizeof packet, MSG_DONTWAIT)) > 0;)
                    touches.push_back(QJsonDocument::fromJson(QByteArray(packet, int(n))).object());
            });
        });
    }
    ~Source() {
        drop();
        incoming.reset();
        ::close(listening);
        ::unlink(path.c_str());
    }
    void drop() {   // the bridge closes its side
        readable.reset();
        if (view >= 0) ::close(view);
        view = -1;
    }
    // A stand-in for a phone's screen, 1280 by 400: what the pictures show
    bool picture(uint32_t generation) {
        QImage drawn(1280, 400, QImage::Format_RGB32);
        QPainter p(&drawn);
        p.fillRect(drawn.rect(), QColor(0x24, 0x2b, 0x33));
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor(0x3c, 0x46, 0x52), 14));
        for (int x = -200; x < 1400; x += 230) p.drawLine(x, 0, x + 160, 400);
        p.drawLine(0, 260, 1280, 180);
        p.setPen(QPen(QColor(0x4f, 0x8c, 0xf0), 10, Qt::SolidLine, Qt::RoundCap));
        p.drawPolyline(QPolygon({{300, 400}, {420, 230}, {760, 205}, {900, 40}}));
        p.fillRect(QRect(24, 24, 300, 96), QColor(0x0f, 0x7a, 0x4a));
        p.setPen(Qt::white);
        QFont big = p.font();
        big.setPixelSize(34);
        p.setFont(big);
        p.drawText(QRect(40, 30, 280, 44), Qt::AlignLeft | Qt::AlignVCenter, "↱ 300 m");
        big.setPixelSize(22);
        p.setFont(big);
        p.drawText(QRect(40, 74, 280, 36), Qt::AlignLeft | Qt::AlignVCenter, "Example Road");
        p.drawText(QRect(0, 360, 1260, 30), Qt::AlignRight | Qt::AlignVCenter, QString("stand-in frame, generation %1").arg(generation));
        p.end();
        return send(generation, drawn.constBits(), 1280, 400, 1280 * 4, "BGRx", "memfd", 0, size_t(drawn.sizeInBytes()));
    }
    // 1280 by 720 with margins 0 by 320 declared: red in the margins, `colour` in the 1280 by 400 between, and the crop
    bool banded(uint32_t generation, QRgb colour, QRect crop = {0, 160, 1280, 400}, bool nv12 = false) {
        const int w = 1280, h = 720;
        if (nv12) {
            std::vector<uint8_t> m(size_t(w) * h * 3 / 2);
            const auto yuv = [](QRgb c, int& y, int& u, int& v) {
                const int r = qRed(c), g = qGreen(c), b = qBlue(c);
                y = ((66 * r + 129 * g + 25 * b + 128) >> 8) + 16, u = ((-38 * r - 74 * g + 112 * b + 128) >> 8) + 128, v = ((112 * r - 94 * g - 18 * b + 128) >> 8) + 128;
            };
            for (int row = 0; row < h; ++row) {
                int y, u, v;
                yuv(row < 160 || row >= 560 ? 0xff0000 : colour, y, u, v);
                std::memset(&m[size_t(row) * w], y, size_t(w));
                if (row % 2 == 0)
                    for (int col = 0; col < w; col += 2) m[size_t(w) * h + size_t(row / 2) * w + col] = uint8_t(u), m[size_t(w) * h + size_t(row / 2) * w + col + 1] = uint8_t(v);
            }
            return send(generation, m.data(), w, h, w, "NV12", "memfd", 0, m.size(), crop);
        }
        std::vector<QRgb> m(size_t(w) * h);
        for (int row = 0; row < h; ++row) std::fill_n(&m[size_t(row) * w], w, row < 160 || row >= 560 ? 0xffff0000u : colour);
        return send(generation, m.data(), w, h, w * 4, "BGRx", "memfd", 0, m.size() * 4, crop);
    }
    // One frame of one colour, as the bridge sends it; `lie` makes its header say more than its memory has
    bool frame(uint32_t generation, QRgb colour, int width = 1280, int height = 400, const char* format = "BGRx",
               const char* memory = "memfd", qint64 lie = 0) {
        if (view < 0) return false;
        const bool nv12 = std::strcmp(format, "NV12") == 0;
        const int stride = nv12 ? width : width * 4;
        const size_t size = size_t(stride) * height * (nv12 ? 3 : 2) / 2;
        std::vector<uint8_t> memory_(size);
        uint8_t* at = memory_.data();
        if (nv12) {   // the colour's Y, U and V, BT.601 limited range
            const int r = qRed(colour), g = qGreen(colour), b = qBlue(colour);
            const int y = ((66 * r + 129 * g + 25 * b + 128) >> 8) + 16, u = ((-38 * r - 74 * g + 112 * b + 128) >> 8) + 128,
                      v = ((112 * r - 94 * g - 18 * b + 128) >> 8) + 128;
            std::memset(at, y, size_t(stride) * height);
            for (size_t i = size_t(stride) * height; i + 1 < size; i += 2) at[i] = uint8_t(u), at[i + 1] = uint8_t(v);
        } else {
            for (size_t i = 0; i < size; i += 4) std::memcpy(at + i, &colour, 4);   // BGRx in memory: a QRgb, little-endian
        }
        return send(generation, at, width, height, stride, format, memory, lie, size);
    }
    // The bytes given, in a sealed memfd of their own, with the bridge's header
    bool send(uint32_t generation, const void* bytes, int width, int height, int stride, const char* format, const char* memory,
              qint64 lie, size_t size, QRect crop = {}) {
        if (view < 0) return false;
        const int fd = memfd_create("frame", MFD_CLOEXEC | MFD_ALLOW_SEALING);
        if (ftruncate(fd, off_t(size)) || ::write(fd, bytes, size) != ssize_t(size)) return ::close(fd), false;
        fcntl(fd, F_ADD_SEALS, F_SEAL_WRITE | F_SEAL_GROW | F_SEAL_SHRINK);
        static int counted = 0;
        const QJsonObject header{{"frame", ++counted}, {"generation", qint64(generation)}, {"width", width}, {"height", height},
                                 {"stride", stride}, {"format", format}, {"memory", memory}, {"offset", 0}, {"size", qint64(size) + lie}};
        QJsonObject with = header;
        if (!crop.isNull()) with["crop_x"] = crop.x(), with["crop_y"] = crop.y(), with["crop_width"] = crop.width(), with["crop_height"] = crop.height();
        const QByteArray text = QJsonDocument(with).toJson(QJsonDocument::Compact);
        iovec iov{const_cast<char*>(text.constData()), size_t(text.size())};
        alignas(cmsghdr) char control[CMSG_SPACE(sizeof(int))] = {};
        msghdr msg{};
        msg.msg_iov = &iov;
        msg.msg_iovlen = 1;
        msg.msg_control = control;
        msg.msg_controllen = sizeof control;
        cmsghdr* c = CMSG_FIRSTHDR(&msg);
        c->cmsg_level = SOL_SOCKET;
        c->cmsg_type = SCM_RIGHTS;
        c->cmsg_len = CMSG_LEN(sizeof(int));
        std::memcpy(CMSG_DATA(c), &fd, sizeof(int));
        const bool sent = ::sendmsg(view, &msg, MSG_NOSIGNAL) == text.size();
        ::close(fd);
        return sent;
    }
};
