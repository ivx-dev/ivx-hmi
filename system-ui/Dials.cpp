#include "Dials.h"

#include <QKeyEvent>

namespace ivx::ui {

void Dials::turn(Event event) {
    host_.use();
    if (event == LeftBack || event == LeftForward) {
        audio_.stepVolume(event == LeftForward ? 1 : -1);
        return;
    }
    switch (host_.projection().dials) {
    case exp::Dials::None:
        return;
    case exp::Dials::Settings:
        if (event == RightPressed) host_.close({}, "encoder");
        return;
    case exp::Dials::Home:
        if (event == LeftPressed) host_.expandMarked();
        else if (event == RightPressed) host_.unmark();
        else host_.mark(event == RightForward ? 1 : -1);
        return;
    case exp::Dials::Card:
        if (event == LeftPressed) host_.dock();
        else if (event == RightPressed) host_.close({}, "encoder");
        else if (event == RightForward) host_.next();
        else host_.previous();
        return;
    }
}

bool Dials::eventFilter(QObject*, QEvent* event) {
    if (event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease) return false;
    const auto* key = static_cast<QKeyEvent*>(event);
    static const QHash<int, Event> keys{{Qt::Key_F1, LeftBack}, {Qt::Key_F2, LeftPressed}, {Qt::Key_F3, LeftForward},
                                        {Qt::Key_F5, RightBack}, {Qt::Key_F6, RightPressed}, {Qt::Key_F7, RightForward}};
    const auto it = keys.find(key->key());
    if (it == keys.end() || key->modifiers() != Qt::NoModifier) return false;
    const bool press = *it == LeftPressed || *it == RightPressed;
    if (event->type() == QEvent::KeyPress && !(press && key->isAutoRepeat())) turn(*it);  // held, it goes on turning
    return true;
}

}  // namespace ivx::ui
