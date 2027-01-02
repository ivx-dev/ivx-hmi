#pragma once

#include "Appearance.h"
#include "AudioHost.h"
#include "DialPort.h"
#include "FeatureModel.h"
#include "PresentationHost.h"
#include <QPointer>
#include <QQuickWindow>
#include <QTimer>

namespace ivx::ui {

// The screens of the car's two dials, and what the car's own screen says of the dials (ivx manifests/dials.art).
//
// What a dial shows is what a turn of it is for now (Dials.h), in the person's words:
//   left    the volume, or "Muted"; the name of a page that has asked for both dials
//   right   on Home and in settings the card where its mark stands, with a card up which one it is; in a call nothing
// with day or night as the System UI has it (Appearance.h), and asleep while the car's screen shows nothing of ours: the
// compositor asks for no picture, for two seconds.
//
// `ask`: the line at the lower edge (qml/DialsNotice.qml), of what the dials' reader says once a second. Without it for three seconds
// there is no reader, no line, and nothing is said to it.
class DialScreens : public QObject {
    Q_OBJECT
    // press-left | other-dial | one-name | settled (for a moment, when the left one was pressed), or empty: nothing to say
    Q_PROPERTY(QString ask READ ask NOTIFY askChanged FINAL)

public:
    DialScreens(PresentationHost& host, AudioHost& audio, const FeatureModel& features, const Appearance& appearance);

    void use(std::unique_ptr<DialLink> link);  // none (a test of the System UI alone): no dial does anything
    void watch(QQuickWindow* window);  // ours, for asleep

    QString ask() const;
    Q_INVOKABLE void putAway();  // tapped: until there is something else to say
    const DialsThere& there() const { return there_; }
    DialFaces faces() const;

signals:
    void moved(ivx::Dial move, qint64 made);  // made: ms of CLOCK_BOOTTIME
    void askChanged();

protected:
    bool eventFilter(QObject* window, QEvent* event) override;

private:
    void heard(const DialsThere& now);
    void tell();
    void sleep();

    PresentationHost& host_;
    AudioHost& audio_;
    const FeatureModel& features_;
    const Appearance& appearance_;
    QPointer<QQuickWindow> window_;
    DialsThere there_;
    bool heard_ = false, away_ = false, asleep_ = false;
    QTimer silent_, settled_, unseen_;
    std::unique_ptr<DialLink> link_;  // the last: its thread calls into this
};

}  // namespace ivx::ui
