#pragma once

#include "AudioHost.h"
#include "Dial.h"
#include "PresentationHost.h"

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

private:
    PresentationHost& host_;
    AudioHost& audio_;
};

}  // namespace ivx::ui
