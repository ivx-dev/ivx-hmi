#pragma once

#include "Contracts.h"
#include <QObject>
#include <QPointer>
#include <utility>

namespace ivx::ui {

// The sizes of the left pane (IVX-HMI 20.11a), a ladder: none or folded away; its container, half of what Nina
// leaves; over the middle too.
enum class PaneSize { Folded, Container, Over };

// Nina's area is a quarter of a landscape screen's width, over its whole height (the owner, 28 December 2026: "25% - seems to
// be rule on landscape screen"): 320 of 1280x400, where her picture is seen whole, and 480 of 1920x720.
constexpr int ninasWidth(int screen) { return screen / 4; }

// Owns the shell layout requests and the last measured geometry (prototype §2, initial geometry fixture).
class LayoutManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool personaExpanded READ personaExpanded NOTIFY changed FINAL)
    Q_PROPERTY(QRect application READ application NOTIFY changed FINAL)
    Q_PROPERTY(QRect persona READ persona NOTIFY changed FINAL)
    Q_PROPERTY(int topBarHeight READ topBarHeight CONSTANT FINAL)
    Q_PROPERTY(int personaWidth READ personaWidth CONSTANT FINAL)
    Q_PROPERTY(bool paneShown READ paneShown NOTIFY changed FINAL)
    Q_PROPERTY(bool paneOver READ paneOver NOTIFY changed FINAL)
    Q_PROPERTY(int paneWidth READ paneWidth NOTIFY changed FINAL)
    Q_PROPERTY(int paneRoom READ paneRoom NOTIFY changed FINAL)
    Q_PROPERTY(bool captureGranted READ captureGranted CONSTANT FINAL)

public:
    static constexpr int Width = 1280, Height = 400, TopBar = 62, PersonaWidth = ninasWidth(Width);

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
    // The left pane. Over the middle it hides it, and the middle keeps its place under it. Who has the pane and how large it
    // is: not decided here.
    PaneSize pane() const { return pane_; }
    bool paneShown() const { return pane_ != PaneSize::Folded; }
    bool paneOver() const { return pane_ == PaneSize::Over; }
    // Folded away it keeps the width of its container.
    int paneWidth() const { return paneOver() ? room() : room() / 2; }
    int across() const { return room(); }  // all that is beside Nina's panel
    int paneRoom() const { return paneShown() ? room() / 2 : 0; }  // what the middle gives it
    // What a view is told of its size (HostModel::room), by the step and never by pixels: the pane's first step is a third, also at
    // half beside a small Nina; and so is the middle that is left beside it.
    QString roomOf(PaneSize pane) const { return pane != PaneSize::Over ? "third" : expanded_ ? "two_thirds" : "whole"; }
    QString middle() const { return roomOf(paneShown() ? PaneSize::Container : PaneSize::Over); }     // the middle's
    void setPane(PaneSize size) {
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
    // On the root, not on the screen: the on-screen keyboard lifts the root for a field that it would cover.
    QRect rect(QQuickItem* item) const {
        return item && item->isVisible() ? item->mapRectToItem(root_, item->boundingRect()).toRect() : QRect();
    }

    void set(bool expanded) {
        if (expanded == expanded_) return;
        expanded_ = expanded;
        emit changed();
    }

    bool expanded_ = true;
    PaneSize pane_ = PaneSize::Folded;
    QPointer<QQuickItem> root_, row_, column_, bar_, application_, persona_, paneItem_;
    LayoutDescriptor measured_;
};

}  // namespace ivx::ui
