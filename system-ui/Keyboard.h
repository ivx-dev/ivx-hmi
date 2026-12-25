#pragma once

#include "LayoutManager.h"
#include "PresentationHost.h"
#include "Registry.h"
#include <QPointer>

namespace ivx::ui {

// What the on-screen keyboard is told, and its voice key's road to Nina's core (../keyboard/README.md). The keyboard is Qt's
// input method; it says that it is there by a property of the application. Without it nothing here does anything.
//
//   it comes        only while the car is known to be parked; it goes when that ends
//   it stands       beside Nina's panel, over the lower half; what it would cover is lifted
//   its voice key   is off when the field is left, a key is pressed, the keyboard goes, a call begins, or she says so
//   a secret field  has no voice key, and nobody hears while it has the focus
class Keyboard : public QObject {
    Q_OBJECT

public:
    Keyboard(PresentationHost& host, LayoutManager& layout, Registry& core);

signals:
    void turnedToHer();  // the voice key was switched on

private slots:
    void look();
    void asked(bool on);
    void secret();

private:
    void dictated(const QString& text, bool final);

    PresentationHost& host_;
    LayoutManager& layout_;
    Registry& core_;
    QPointer<QObject> keys_;
    bool secret_ = false, more_ = false;  // more_: a sentence was written since the voice key went on
};

}  // namespace ivx::ui
