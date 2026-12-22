#pragma once

#include "Contracts.h"
#include <QObject>
#include <QPointer>

namespace ivx::ui {

// Owns the shell layout requests and the last measured geometry (prototype §2, initial geometry fixture).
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

    void attach(QQuickItem* root) {
        root_ = root;
        bar_ = find(root, "topBar");
        application_ = find(root, "application");
        persona_ = find(root, "persona");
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
        next.personaExpanded = !next.persona.isEmpty();
        if (next.window.isEmpty() || next.topBar.isEmpty() || next.application.isEmpty())
            return {};
        const bool different = next.window != measured_.window || next.topBar != measured_.topBar ||
                               next.application != measured_.application || next.persona != measured_.persona;
        next.revision = measured_.revision + (different ? 1 : 0);
        measured_ = next;
        return next;
    }

    LayoutDescriptor descriptor() const { return measured_; }
    bool personaExpanded() const { return expanded_; }
    QRect application() const { return {0, TopBar, expanded_ ? Width - PersonaWidth : Width, Height - TopBar}; }
    QRect persona() const { return expanded_ ? QRect(Width - PersonaWidth, 0, PersonaWidth, Height) : QRect(); }
    int topBarHeight() const { return TopBar; }
    int personaWidth() const { return PersonaWidth; }
    // The mic only restores the panel. Capture is not the shell's to grant.
    bool captureGranted() const { return false; }

    Q_INVOKABLE void minimize() { set(false); }
    Q_INVOKABLE void restore() { set(true); }

signals:
    void changed();

private:
    static QRect rect(QQuickItem* item) {
        return item && item->isVisible() ? item->mapRectToScene(item->boundingRect()).toRect() : QRect();
    }

    void set(bool expanded) {
        if (expanded == expanded_) return;
        expanded_ = expanded;
        emit changed();
    }

    bool expanded_ = true;
    QPointer<QQuickItem> root_, row_, column_, bar_, application_, persona_;
    LayoutDescriptor measured_;
};

}  // namespace ivx::ui
