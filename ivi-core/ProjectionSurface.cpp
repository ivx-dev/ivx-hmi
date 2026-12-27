#include "ProjectionSurface.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <QSocketNotifier>
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <fcntl.h>
#include <linux/dma-buf.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace ivx {

namespace {

constexpr int kLargest = 8192;   // of a side; a phone's video is at most 1920 wide

struct Mapping {
    void* at = MAP_FAILED;
    size_t length = 0;
};

void unmap(void* info) {
    auto* m = static_cast<Mapping*>(info);
    if (m->at != MAP_FAILED) munmap(m->at, m->length);
    delete m;
}

uint8_t clamp(int v) { return uint8_t(v < 0 ? 0 : v > 255 ? 255 : v); }

// BT.601, limited range, as decoders give it
QImage fromNv12(const uint8_t* y, const uint8_t* uv, int width, int height, int stride) {
    QImage out(width, height, QImage::Format_RGB32);
    for (int row = 0; row < height; ++row) {
        auto* to = reinterpret_cast<QRgb*>(out.scanLine(row));
        const uint8_t* ys = y + size_t(row) * stride;
        const uint8_t* uvs = uv + size_t(row / 2) * stride;
        for (int col = 0; col < width; ++col) {
            const int c = 298 * (ys[col] - 16), d = uvs[col & ~1] - 128, e = uvs[(col & ~1) + 1] - 128;
            to[col] = qRgb(clamp((c + 409 * e + 128) >> 8), clamp((c - 100 * d - 208 * e + 128) >> 8), clamp((c + 516 * d + 128) >> 8));
        }
    }
    return out;
}

}  // namespace

ProjectionSurface::ProjectionSurface(QQuickItem* parent) : QQuickItem(parent) {
    setFlag(ItemHasContents);
    setAcceptTouchEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton);
    tick_.setInterval(250);
    connect(&tick_, &QTimer::timeout, this, &ProjectionSurface::check);
}

ProjectionSurface::~ProjectionSurface() { close(); }

void ProjectionSurface::setSocket(const QString& path) {
    if (path == socket_) return;
    socket_ = path;
    close();
    forget();
    emit socketChanged();
    check();
}

void ProjectionSurface::setGeneration(uint g) {
    if (g == generation_) return;
    generation_ = g;
    if (shownGeneration_ != g) forget();   // a picture of another session is not shown a moment longer
    emit generationChanged();
}

bool ProjectionSurface::fullFace() const {
    for (auto* at = parentItem(); at; at = at->parentItem()) {
        const auto kind = at->property("kind");
        if (!kind.isValid()) continue;
        const auto simple = at->property("simple");
        return (kind.toString() == "full" || kind.toString() == "pane") && !(simple.isValid() && simple.toBool());
    }
    return false;   // in no Frame: nobody gave it a face
}

void ProjectionSurface::itemChange(ItemChange change, const ItemChangeData& value) {
    QQuickItem::itemChange(change, value);
    if (change == ItemParentHasChanged || change == ItemSceneChange) check();
}

void ProjectionSurface::check() {
    const bool wanted = !socket_.isEmpty() && fullFace();
    if (!wanted) {
        close();
        forget();
        if (socket_.isEmpty()) tick_.stop();
        else if (!tick_.isActive()) tick_.start();   // its Frame may change kind
        return;
    }
    if (!tick_.isActive()) tick_.start();
    if (fd_ < 0) open();
}

void ProjectionSurface::open() {
    const QByteArray path = socket_.toLocal8Bit();
    sockaddr_un a{};
    if (size_t(path.size()) >= sizeof a.sun_path) return;
    a.sun_family = AF_UNIX;
    std::memcpy(a.sun_path, path.constData(), size_t(path.size()));
    const int s = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (s < 0) return;
    if (::connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) {
        ::close(s);
        return;   // not there yet: the next tick tries again
    }
    fd_ = s;
    notifier_ = new QSocketNotifier(fd_, QSocketNotifier::Read, this);
    connect(notifier_, &QSocketNotifier::activated, this, &ProjectionSurface::readable);
    emit connectedChanged();
}

void ProjectionSurface::close() {
    if (fd_ < 0) return;
    notifier_->setEnabled(false);
    notifier_->deleteLater();   // it may be its own signal that brought us here
    notifier_ = nullptr;
    ::close(fd_);
    fd_ = -1;
    fingers_.clear();
    mouse_ = false;
    emit connectedChanged();
}

void ProjectionSurface::forget() {
    if (!image_.isNull()) {
        image_ = QImage();
        shownGeneration_ = 0;
        update();
    }
    setShowing(false);
}

void ProjectionSurface::setShowing(bool on) {
    if (on == showing_) return;
    showing_ = on;
    emit showingChanged();
}

void ProjectionSurface::readable() {
    const bool full = fullFace();
    for (;;) {
        char header[4096];
        alignas(cmsghdr) char control[CMSG_SPACE(4 * sizeof(int))];
        iovec iov{header, sizeof header};
        msghdr msg{};
        msg.msg_iov = &iov;
        msg.msg_iovlen = 1;
        msg.msg_control = control;
        msg.msg_controllen = sizeof control;
        const ssize_t n = ::recvmsg(fd_, &msg, MSG_DONTWAIT | MSG_CMSG_CLOEXEC);
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
        if (n <= 0) {   // the bridge went: tried again on the next tick
            close();
            forget();
            return;
        }
        int fd = -1;
        for (cmsghdr* c = CMSG_FIRSTHDR(&msg); c; c = CMSG_NXTHDR(&msg, c)) {
            if (c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_RIGHTS) continue;
            const size_t count = (c->cmsg_len - CMSG_LEN(0)) / sizeof(int);
            for (size_t i = 0; i < count; ++i) {
                int one;
                std::memcpy(&one, CMSG_DATA(c) + i * sizeof(int), sizeof(int));
                if (fd < 0) fd = one;
                else ::close(one);   // one descriptor a frame
            }
        }
        const bool ok = full && !(msg.msg_flags & (MSG_TRUNC | MSG_CTRUNC)) && fd >= 0 && take(QByteArray(header, int(n)), fd);
        if (fd >= 0) ::close(fd);
        ok ? ++taken_ : ++dropped_;
        emit countsChanged();
    }
    if (!full) {   // its Frame became a card meanwhile
        close();
        forget();
    }
}

bool ProjectionSurface::take(const QByteArray& header, int fd) {
    const auto o = QJsonDocument::fromJson(header).object();
    const auto number = [&](const char* key) { return o.value(key).toInteger(-1); };
    const qint64 generation = number("generation"), width = number("width"), height = number("height"), stride = number("stride"),
                 offset = number("offset"), size = number("size");
    const QString format = o.value("format").toString(), memory = o.value("memory").toString();
    if (generation_ == 0 || generation != qint64(generation_)) return false;   // CON-T08
    if (width <= 0 || height <= 0 || width > kLargest || height > kLargest || offset < 0 || size <= 0) return false;
    const bool nv12 = format == "NV12";
    const int bytes = nv12 ? 1 : 4;
    QImage::Format as = format == "BGRx" ? QImage::Format_RGB32 : format == "BGRA" ? QImage::Format_ARGB32
                      : format == "RGBx" ? QImage::Format_RGBX8888 : format == "RGBA" ? QImage::Format_RGBA8888 : QImage::Format_Invalid;
    if (!nv12 && as == QImage::Format_Invalid) return false;
    if (stride < width * bytes || stride > kLargest * 4) return false;
    const qint64 needed = stride * height * (nv12 ? 3 : 2) / 2;
    if (size < needed) return false;
    const off_t length = ::lseek(fd, 0, SEEK_END);
    if (length < 0 || offset + size > length) return false;
    if (memory != "memfd" && memory != "dmabuf") return false;
    // The part shown (FRAMES.md crop): the video less its margins; without it, all. It lies within the picture, and in
    // NV12 on even rows and columns, or the frame is dropped
    const qint64 cx = o.contains("crop_x") ? number("crop_x") : 0, cy = o.contains("crop_y") ? number("crop_y") : 0,
                 cw = o.contains("crop_width") ? number("crop_width") : width, ch = o.contains("crop_height") ? number("crop_height") : height;
    if (cx < 0 || cy < 0 || cw <= 0 || ch <= 0 || cx + cw > width || cy + ch > height) return false;
    if (nv12 && (cx % 2 || cy % 2)) return false;

    // Mapped from the page its offset is in
    const long page = sysconf(_SC_PAGESIZE);
    const off_t from = off_t(offset / page * page);
    auto* m = new Mapping;
    m->length = size_t(offset - from + size);
    m->at = mmap(nullptr, m->length, PROT_READ, MAP_SHARED, fd, from);
    if (m->at == MAP_FAILED) {
        delete m;
        return false;
    }
    const auto* bytesAt = static_cast<const uint8_t*>(m->at) + (offset - from);
    const auto* shown = bytesAt + cy * stride + cx * bytes;   // the crop's first pixel; its rows keep the frame's stride
    QImage next;
    if (memory == "memfd" && !nv12) {   // the view's own and sealed: drawn where it is
        next = QImage(shown, int(cw), int(ch), int(stride), as, unmap, m);
    } else {
        dma_buf_sync sync{DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ};
        const bool dmabuf = memory == "dmabuf";
        if (dmabuf) ioctl(fd, DMA_BUF_IOCTL_SYNC, &sync);   // a memfd says ENOTTY, and needs none
        next = nv12 ? fromNv12(shown, bytesAt + stride * height + (cy / 2) * stride + cx, int(cw), int(ch), int(stride))
                    : QImage(shown, int(cw), int(ch), int(stride), as).copy();
        if (dmabuf) {
            sync.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ;
            ioctl(fd, DMA_BUF_IOCTL_SYNC, &sync);
        }
        unmap(m);
    }
    if (next.isNull()) return false;
    image_ = next;
    shownGeneration_ = uint(generation);
    fresh_ = true;
    setShowing(true);
    update();
    return true;
}

QRectF ProjectionSurface::pictureRect() const {
    if (image_.isNull() || width() <= 0 || height() <= 0) return {};
    const qreal scale = std::min(width() / image_.width(), height() / image_.height());
    const qreal w = image_.width() * scale, h = image_.height() * scale;
    return {(width() - w) / 2, (height() - h) / 2, w, h};
}

QSGNode* ProjectionSurface::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    auto* node = static_cast<QSGSimpleTextureNode*>(old);
    if (!showing_ || image_.isNull() || !window()) {
        delete node;
        return nullptr;
    }
    if (!node) {
        node = new QSGSimpleTextureNode;
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
        fresh_ = true;
    }
    if (fresh_) {
        node->setTexture(window()->createTextureFromImage(image_));
        fresh_ = false;
    }
    node->setRect(pictureRect());
    return node;
}

void ProjectionSurface::send(int pointer, const char* action, QPointF at) {
    if (fd_ < 0 || !showing_) return;
    const QRectF r = pictureRect();
    if (r.isEmpty()) return;
    const QJsonObject touch{{"generation", qint64(shownGeneration_)},
                            {"x", qint64(std::lround((at.x() - r.x()) * width() / r.width()))},
                            {"y", qint64(std::lround((at.y() - r.y()) * height() / r.height()))},
                            {"pointer", pointer},
                            {"action", action}};
    const QByteArray packet = QJsonDocument(touch).toJson(QJsonDocument::Compact);
    ::send(fd_, packet.constData(), size_t(packet.size()), MSG_DONTWAIT | MSG_NOSIGNAL);   // full: the touch is lost
}

void ProjectionSurface::touchEvent(QTouchEvent* event) {
    if (!showing_) {
        event->ignore();
        return;
    }
    const QRectF r = pictureRect();
    for (const auto& point : event->points()) {
        const int id = point.id();
        if (point.state() == QEventPoint::Pressed) {
            // Qt Quick may bring a new finger twice in one event (to the item under it, and to the grabber of the others)
            if (fingers_.count(id) || !r.contains(point.position())) continue;   // or it is on the ground beside the picture
            int pointer = 0;
            while (std::any_of(fingers_.begin(), fingers_.end(), [&](const auto& f) { return f.second.pointer == pointer; })) ++pointer;
            const bool first = fingers_.empty();
            fingers_[id] = {pointer, point.position()};
            send(pointer, first ? "down" : "pointer_down", point.position());
        } else if (const auto f = fingers_.find(id); f != fingers_.end()) {
            if (point.state() == QEventPoint::Released) {
                const int pointer = f->second.pointer;
                fingers_.erase(f);
                send(pointer, fingers_.empty() ? "up" : "pointer_up", point.position());
            } else if (point.state() == QEventPoint::Updated) {
                f->second.at = point.position();
                send(f->second.pointer, "move", point.position());
            }
        }
    }
    event->accept();
}

void ProjectionSurface::touchUngrabEvent() {   // another took the fingers: they are lifted where they were
    while (!fingers_.empty()) {
        const auto f = fingers_.begin();
        const Finger finger = f->second;
        fingers_.erase(f);
        send(finger.pointer, fingers_.empty() ? "up" : "pointer_up", finger.at);
    }
}

void ProjectionSurface::mousePressEvent(QMouseEvent* event) {
    if (!showing_ || !pictureRect().contains(event->position())) {
        event->ignore();
        return;
    }
    mouse_ = true;
    send(0, "down", event->position());
}

void ProjectionSurface::mouseMoveEvent(QMouseEvent* event) {
    if (mouse_) send(0, "move", event->position());
}

void ProjectionSurface::mouseReleaseEvent(QMouseEvent* event) {
    if (!mouse_) return;
    mouse_ = false;
    send(0, "up", event->position());
}

}  // namespace ivx
