#include "Dials.h"

namespace ivx::ui {

void Dials::turn(Dial event) {
    host_.use();
    if (host_.projection().dials != exp::Dials::None && host_.toPage(event)) return;
    if (event == Dial::LeftBack || event == Dial::LeftForward) {
        audio_.stepVolume(event == Dial::LeftForward ? 1 : -1);
        return;
    }
    switch (host_.projection().dials) {
    case exp::Dials::None:
        return;
    case exp::Dials::Settings:
        if (event == Dial::LeftPressed) host_.expandMarked();
        else if (event != Dial::RightPressed) host_.mark(event == Dial::RightForward ? 1 : -1);
        else if (!host_.leaveMarked()) host_.close({}, "encoder");
        return;
    case exp::Dials::Home:
        if (event == Dial::LeftPressed) host_.expandMarked();
        else if (event == Dial::RightPressed) host_.unmark();
        else host_.mark(event == Dial::RightForward ? 1 : -1);
        return;
    case exp::Dials::Card:
        if (event == Dial::LeftPressed) host_.dock();
        else if (event == Dial::RightPressed) host_.close({}, "encoder");
        else if (event == Dial::RightForward) host_.next();
        else host_.previous();
        return;
    }
}

}  // namespace ivx::ui
