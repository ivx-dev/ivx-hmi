#pragma once

#include "FeatureModel.h"
#include "LayoutManager.h"
#include "PresentationHost.h"
#include "Registry.h"
#include "Screen.h"
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QInputMethod>
#include <QTimer>
#include <functional>

namespace ivx::ui {

// Nina's word for the screen (plugins/screen): what a tap on a tab, the fold sign and two fingers do, and nothing else, so that the
// rules decide of it as of a finger. She is answered when it is so on the screen, or that it did not come to it.
// And what follows a deed of hers (Wish::Attend): the page of the plugin that did it comes up as by its button, without a word of
// hers. The person comes first: it stays as it is when their hand was on the screen after they spoke, while they type, in a call,
// and when she was asked in the same words to show something else. One line of the log for each, with the reason.
class ScreenByWord : public QObject {
public:
    ScreenByWord(Registry& core, PresentationHost& host, FeatureModel& features, LayoutManager& layout);
    ~ScreenByWord() override { core_.screenAsked = nullptr; }

    Screen now() const;
    void ask(const Screen::Wish& wish, Screen::Answer answer);
    std::function<bool()> typing = [] { return QGuiApplication::inputMethod()->isVisible(); };  // on the on-screen keyboard

private:
    static constexpr int Within = 1200;  // ms for the screen to come to it; Nina's side waits a little longer
    void attend(const Screen::Wish& wish);
    void look();
    void end(Screen::Outcome outcome);
    bool stands(const QString& app) const;
    bool gone(const QString& app) const;

    Registry& core_;
    PresentationHost& host_;
    FeatureModel& features_;
    LayoutManager& layout_;
    Screen told_;
    std::function<bool()> so_;  // while one is asked
    Screen::Answer answer_;
    QTimer late_;
    QString follows_;      // while an attention is asked: of whom and why, for its line
    QElapsedTimer shown_;  // since she was last asked to show something, and what
    QString showed_;
};

}  // namespace ivx::ui
