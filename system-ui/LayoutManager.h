#pragma once

#include "Contracts.h"
#include <QObject>
#include <QPointer>
#include <utility>

namespace ivx::ui {

// Owns the shell layout requests and the last measured geometry (prototype §2, initial geometry fixture).
class LayoutManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool personaExpanded READ personaExpanded NOTIFY changed FINAL)
    Q_PROPERTY(QRect application READ application NOTIFY changed FINAL)
    Q_PROPERTY(QRect persona READ persona NOTIFY changed FINAL)
    Q_PROPERTY(int topBarHeight READ topBarHeight CONSTANT FINAL)
    Q_PROPERTY(int personaWidth READ personaWidth CONSTANT FINAL)
    Q_PROPERTY(int pane READ pane NOTIFY changed FINAL)
    Q_PROPERTY(int paneWidth READ paneWidth NOTIFY changed FINAL)
    Q_PROPERTY(int paneRoom READ paneRoom NOTIFY changed FINAL)
    Q_PROPERTY(bool captureGranted READ captureGranted CONSTANT FINAL)

public:
    static constexpr int Width = 1280, Height = 400, TopBar = 62, PersonaWidth = 370;

    void attach(QQuickItem* root) {
        root_ = root;
        bar_ = find(root, "topBar");
        application_ = find(root, "application");
        persona_ = find(root, "persona");
        paneItem_ = find(root, "pane");
        column_ = find(root, "main");
        row_ = column_ ? column_->parentItem() : nullptr;
    }

    // The properties below are layout requests. Feedback and future AGL
    // consumers use only rectangles measured from the attached visual tree.
    LayoutDescriptor measure() {
        if (row_) row_->ensurePolished();
        if (column_) column_->ensurePolished();
        LayoutDescriptor next;
        next.window = rect(root_);
        next.topBar = rect(bar_);
        next.application = rect(application_);
        next.persona = rect(persona_);
        next.pane = rect(paneItem_);
        next.personaExpanded = !next.persona.isEmpty();
        if (next.window.isEmpty() || next.topBar.isEmpty() || next.application.isEmpty())
            return {};
        const bool different = next.window != measured_.window || next.topBar != measured_.topBar ||
                               next.application != measured_.application || next.persona != measured_.persona ||
                               next.pane != measured_.pane;
        next.revision = measured_.revision + (different ? 1 : 0);
        measured_ = next;
        return next;
    }

    LayoutDescriptor descriptor() const { return measured_; }
    bool personaExpanded() const { return expanded_; }
    QRect application() const { return {paneRoom(), TopBar, room() - paneRoom(), Height - TopBar}; }
    QRect persona() const { return expanded_ ? QRect(Width - PersonaWidth, 0, PersonaWidth, Height) : QRect(); }
    int topBarHeight() const { return TopBar; }
    int personaWidth() const { return PersonaWidth; }
    // The left pane (IVX-HMI 20.11a): 0 none or folded away, 1 in its container, half of what Nina leaves, 2 over the
    // middle too, which keeps its place under it. Who has the pane and how large it is: not decided here.
    int pane() const { return pane_; }
    int paneWidth() const { return pane_ == 2 ? room() : room() / 2; }  // folded away it keeps the size it comes back with
    int paneRoom() const { return pane_ ? room() / 2 : 0; }             // what the middle gives it
    void setPane(int size) {
        if (std::exchange(pane_, size) != size) emit changed();
    }
    // Her orb only restores the panel. Capture is not the shell's to grant.
    bool captureGranted() const { return false; }

    Q_INVOKABLE void minimize() { set(false); }
    Q_INVOKABLE void restore() { set(true); }

signals:
    void changed();

private:
    int room() const { return expanded_ ? Width - PersonaWidth : Width; }
    static QRect rect(QQuickItem* item) {
        return item && item->isVisible() ? item->mapRectToScene(item->boundingRect()).toRect() : QRect();
    }

    void set(bool expanded) {
        if (expanded == expanded_) return;
        expanded_ = expanded;
        emit changed();
    }

    bool expanded_ = true;
    int pane_ = 0;
    QPointer<QQuickItem> root_, row_, column_, bar_, application_, persona_, paneItem_;
    LayoutDescriptor measured_;
};

}  // namespace ivx::ui
