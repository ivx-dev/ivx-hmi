#pragma once

#include "Contracts.h"
#include <QObject>

namespace ivx::ui {

// Owns the layout descriptor of the persistent shell. QML binds to it; the AGL
// adapter reads the same rectangles (prototype §4.2: main 910 + persona 370,
// top bar 64; minimized: main 1280).
class LayoutManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool personaExpanded READ personaExpanded NOTIFY changed FINAL)
    Q_PROPERTY(QRect application READ application NOTIFY changed FINAL)
    Q_PROPERTY(QRect persona READ persona NOTIFY changed FINAL)
    Q_PROPERTY(int topBarHeight READ topBarHeight CONSTANT FINAL)
    Q_PROPERTY(int personaWidth READ personaWidth CONSTANT FINAL)
    Q_PROPERTY(bool captureGranted READ captureGranted CONSTANT FINAL)

public:
    static constexpr int Width = 1280, Height = 400, TopBar = 64, PersonaWidth = 370;

    LayoutDescriptor descriptor() const {
        LayoutDescriptor d;
        d.revision = revision_;
        d.personaExpanded = expanded_;
        const int main = expanded_ ? Width - PersonaWidth : Width;
        d.topBar = {0, 0, main, TopBar};
        d.application = {0, TopBar, main, Height - TopBar};
        if (expanded_) d.persona = {main, 0, PersonaWidth, Height};
        return d;
    }

    bool personaExpanded() const { return expanded_; }
    QRect application() const { return descriptor().application; }
    QRect persona() const { return descriptor().persona; }
    int topBarHeight() const { return TopBar; }
    int personaWidth() const { return PersonaWidth; }
    // The mic only restores the panel. Capture is not the shell's to grant.
    bool captureGranted() const { return false; }

    Q_INVOKABLE void minimize() { set(false); }
    Q_INVOKABLE void restore() { set(true); }

signals:
    void changed();

private:
    void set(bool expanded) {
        if (expanded == expanded_) return;
        expanded_ = expanded;
        ++revision_;
        emit changed();
    }

    bool expanded_ = true;
    quint64 revision_ = 1;
};

}  // namespace ivx::ui
