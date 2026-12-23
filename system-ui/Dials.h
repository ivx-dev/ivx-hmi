#pragma once

#include "AudioHost.h"
#include "PresentationHost.h"

namespace ivx::ui {

// The car's two dials (IVX-HMI 20.8). What a turn and a press are for is said by the record (Projection::dials):
//
//                    right turned                  right pressed   left pressed
//   Home             a mark moves from card to card  the mark goes   the marked card is expanded
//   a card is up     the next open card, then Home   it is closed    it is docked
//   settings         -                               out of them     -
//   none (a call)    -                               -               -
//
// Left turned is the volume, everywhere. A turn or a press is a use of the card that is up.
class Dials : public QObject {
public:
    enum Event { LeftBack, LeftPressed, LeftForward, RightBack, RightPressed, RightForward };

    Dials(PresentationHost& host, AudioHost& audio) : host_(host), audio_(audio) {}
    void turn(Event event);
    // Where there are no dials (the emulator; IVX_DIALS=keys): F1 F2 F3 are the left one turned back, pressed and turned
    // forward, F5 F6 F7 the right one. No other key is taken, so that text can be typed.
    void standInKeys(QObject* window) { window->installEventFilter(this); }

protected:
    bool eventFilter(QObject* window, QEvent* event) override;

private:
    PresentationHost& host_;
    AudioHost& audio_;
};

}  // namespace ivx::ui
