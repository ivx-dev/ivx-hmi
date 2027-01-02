#pragma once

#include "AudioHost.h"
#include "Dial.h"
#include "PresentationHost.h"
#include <functional>

namespace ivx::ui {

// The car's two dials (IVX-HMI 20.8). What a turn and a press are for is said by the record (Projection::dials):
//
//                    right turned                  right pressed   left pressed
//   Home             a mark moves from card to card  the mark goes   the marked card is expanded
//   a card is up     the next open card, then Home   it is closed    it is docked
//   settings         from card to card               out of them     into the marked card
//   inside a card    from control to control         out of the card  the control is used
//   none (a call)    -                               -               -
//   in a page        the page's, then the card beside it   out of them   the page's
//
// Left turned is the volume, everywhere but in a page that has asked for both dials (ivi-core/web/ivx.js): then all of
// both is the page's, until it lets go. A turn or a press is a use of the card that is up.
// They come from Theia (dials/), not from a window.
class Dials {
public:
    Dials(PresentationHost& host, AudioHost& audio) : host_(host), audio_(audio) {}
    void turn(Dial event);
    // As it comes from Theia: with when it was made, in ms of CLOCK_BOOTTIME, by which both the dials' reader and we count (it goes on
    // while the unit sleeps, and nobody sets it). One that waited until it is older than 300 ms, here while this thread stood still or
    // before, is for nothing: a hand turned what was on the screen then. So is one without a time.
    void told(Dial event, qint64 made);
    static constexpr qint64 Late = 300;

    // HMI-T04: a hand that is turning when the screen changes by something else than its own turn (Nina's card, a finger, a
    // call, a new session) turns on for nothing, and presses nothing, until the dials have rested. The volume is not held.
    // Off until somebody says so (IVX_DIALS_REST: ms).
    void restBetween(qint64 ms, std::function<qint64()> clock = {});

private:
    bool held(Dial event);

    PresentationHost& host_;
    AudioHost& audio_;
    qint64 rest_ = 0, last_ = 0;  // when the last notch was
    std::function<qint64()> clock_;
    bool own_ = false, moved_ = false;  // what is decided now is of a turn; something else has changed the screen since the last one
    bool none_ = false;
    bool late_ = false;  // the last one was
};

}  // namespace ivx::ui
