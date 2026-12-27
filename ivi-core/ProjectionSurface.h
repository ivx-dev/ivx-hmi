// The phone's own picture in a view: the frames of a projection's frame socket, drawn, and the touches on them sent back
// (catalog/Projection.qml, which is what a plugin uses; this is `IVX.Catalog.Native`, which no plugin imports).
//
// The socket is the one a projection's bridge listens on (the Android Auto plugin's bridge/FRAMES.md): unix
// SOCK_SEQPACKET; a frame is one packet, a flat JSON object with its memory as one descriptor in SCM_RIGHTS; a touch is
// one packet back. It is the shell's and Apache-2.0: it links nothing of any bridge or engine.
//
// - Only in a full face. The item looks up the Frame it stands in: of kind `full` or `pane`, and not a plugin's simple
//   face. Anywhere else (a card, the simple face, no Frame at all) it does not connect and draws nothing (AA-T01).
// - Only of its generation. A frame of another generation than `generation` is dropped, and so is everything while
//   `generation` is 0 (CON-T08).
// - A touch only on what it shows, and stamped with the generation of the frame it showed. Its place is in the item's
//   own units across the picture: (0, 0) its top left, (width, height) its bottom right, whatever the scale.
// - The picture is the frame's crop (crop_x, crop_y, crop_width, crop_height: the video less the margins declared to the
//   phone), or all of it; fitted into the item, never stretched or cut further; the rest is left as it is.
// - It never waits: a socket it cannot write a touch into at once loses the touch; a frame it cannot read is dropped.
//   A socket that closes is tried again every 250 ms while it is wanted.
// - Memory: a memfd is mapped read-only and kept until the next frame; a dmabuf is copied at once (DMA_BUF_IOCTL_SYNC
//   around it) and given back. Formats: BGRx, BGRA, RGBx, RGBA, NV12. Another is dropped.
// - Nothing of the picture is logged or kept beyond the frame shown.
#pragma once

#include <QImage>
#include <QQuickItem>
#include <QTimer>
#include <map>

class QSocketNotifier;

namespace ivx {

class ProjectionSurface : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QString socket READ socket WRITE setSocket NOTIFY socketChanged)
    Q_PROPERTY(uint generation READ generation WRITE setGeneration NOTIFY generationChanged)
    Q_PROPERTY(bool showing READ showing NOTIFY showingChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(QSize picture READ picture NOTIFY showingChanged)
    Q_PROPERTY(int taken READ taken NOTIFY countsChanged)
    Q_PROPERTY(int dropped READ dropped NOTIFY countsChanged)
public:
    explicit ProjectionSurface(QQuickItem* parent = nullptr);
    ~ProjectionSurface() override;

    QString socket() const { return socket_; }
    void setSocket(const QString& path);
    uint generation() const { return generation_; }
    void setGeneration(uint g);
    bool showing() const { return showing_; }
    bool connected() const { return fd_ >= 0; }
    QSize picture() const { return image_.size(); }
    int taken() const { return taken_; }
    int dropped() const { return dropped_; }
    // Where the picture is drawn in the item: fitted, centred
    QRectF pictureRect() const;

signals:
    void socketChanged();
    void generationChanged();
    void showingChanged();
    void connectedChanged();
    void countsChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;
    void itemChange(ItemChange change, const ItemChangeData& value) override;
    void touchEvent(QTouchEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void touchUngrabEvent() override;

private:
    bool fullFace() const;
    void check();
    void open();
    void close();
    void readable();
    bool take(const QByteArray& header, int fd);
    void forget();
    void setShowing(bool on);
    void send(int pointer, const char* action, QPointF at);

    QString socket_;
    uint generation_ = 0;
    int fd_ = -1;
    QSocketNotifier* notifier_ = nullptr;
    QTimer tick_;                    // 250 ms: the face looked at again, a closed socket tried again
    QImage image_;                   // the frame shown; empty: none
    uint shownGeneration_ = 0;
    bool fresh_ = false;             // image_ is not yet in the scene graph
    bool showing_ = false;
    int taken_ = 0, dropped_ = 0;
    struct Finger { int pointer; QPointF at; };
    std::map<int, Finger> fingers_;  // a touch point's id: its pointer, from 0, and where it was last
    bool mouse_ = false;
};

}  // namespace ivx
