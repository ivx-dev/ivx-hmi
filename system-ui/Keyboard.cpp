#include "Keyboard.h"
#include <QCoreApplication>
#include <QSizeF>
#include <QVariant>

namespace ivx::ui {

Keyboard::Keyboard(PresentationHost& host, LayoutManager& layout, Registry& core)
    : host_(host), layout_(layout), core_(core), keys_(QCoreApplication::instance()->property("openVirtualKeyboard").value<QObject*>()) {
    if (!keys_) return;
    connect(&host_, &PresentationHost::changed, this, &Keyboard::look);
    connect(&layout_, &LayoutManager::changed, this, &Keyboard::look);
    connect(&core_, &Registry::dictated, this, &Keyboard::dictated);
    connect(&core_, &Registry::dictation, this, [this](bool on, const QString& why) {
        if (on) return;
        keys_->setProperty("voiceOn", false);
        if (!why.isEmpty()) keys_->setProperty("notice", why);  // on its space bar, a moment
    });
    connect(keys_, SIGNAL(voiceRequested(bool)), this, SLOT(asked(bool)));
    connect(keys_, SIGNAL(voiceEnabledChanged()), this, SLOT(secret()));
    look();
}

void Keyboard::look() {
    if (!keys_) return;
    keys_->setProperty("room", QSizeF(layout_.across(), LayoutManager::Height / 2));
    keys_->setProperty("voiceAllowed", !host_.projection().call);
    keys_->setProperty("allowed", host_.textAllowed());
}

void Keyboard::asked(bool on) {
    more_ = false;
    if (on) emit turnedToHer();  // first: she may have to ask for the microphone
    core_.hear(on ? Hearing::On : Hearing::Off);
}

void Keyboard::secret() {
    if (const bool now = keys_->property("secret").toBool(); now != std::exchange(secret_, now)) core_.hear(now ? Hearing::None : Hearing::Off);
}

void Keyboard::dictated(const QString& text, bool final) {
    if (!keys_ || text.isEmpty()) return;
    QMetaObject::invokeMethod(keys_, "voiceText", Q_ARG(QString, more_ ? " " + text : text), Q_ARG(bool, final));
    more_ |= final;
}

}  // namespace ivx::ui
