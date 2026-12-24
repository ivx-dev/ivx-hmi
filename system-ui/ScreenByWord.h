#pragma once

#include "FeatureModel.h"
#include "LayoutManager.h"
#include "PresentationHost.h"
#include "Registry.h"
#include "Screen.h"
#include <QTimer>
#include <functional>

namespace ivx::ui {

// Nina's word for the screen (plugins/screen): what a tap on a tab, the fold sign and two fingers do, and nothing else, so that the
// rules decide of it as of a finger. She is answered when it is so on the screen, or that it did not come to it.
class ScreenByWord : public QObject {
public:
    ScreenByWord(Registry& core, PresentationHost& host, FeatureModel& features, LayoutManager& layout);
    ~ScreenByWord() override { core_.screenAsked = nullptr; }

    Screen now() const;
    void ask(const Screen::Wish& wish, Screen::Answer answer);

private:
    static constexpr int Within = 1200;  // ms for the screen to come to it; Nina's side waits a little longer
    void look();
    void end(Screen::Outcome outcome);
    bool stands(const QString& app) const;

    Registry& core_;
    PresentationHost& host_;
    FeatureModel& features_;
    LayoutManager& layout_;
    Screen told_;
    std::function<bool()> so_;  // while one is asked
    Screen::Answer answer_;
    QTimer late_;
};

}  // namespace ivx::ui
