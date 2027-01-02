#include "DialScreens.h"

namespace ivx::ui {

DialScreens::DialScreens(PresentationHost& host, AudioHost& audio, const FeatureModel& features, const Appearance& appearance)
    : host_(host), audio_(audio), features_(features), appearance_(appearance) {
    for (auto* timer : {&silent_, &settled_, &unseen_}) timer->setSingleShot(true);
    silent_.setInterval(3000);
    settled_.setInterval(4000);
    unseen_.setInterval(2000);
    connect(&silent_, &QTimer::timeout, this, [this] {
        heard_ = false;
        heard({});
    });
    connect(&settled_, &QTimer::timeout, this, &DialScreens::askChanged);
    connect(&unseen_, &QTimer::timeout, this, [this] {
        asleep_ = true;
        tell();
    });
    connect(&host_, &PresentationHost::changed, this, &DialScreens::tell);
    connect(&host_, &PresentationHost::markedChanged, this, &DialScreens::tell);
    connect(&audio_, &AudioHost::changed, this, &DialScreens::tell);
    connect(&appearance_, &Appearance::changed, this, &DialScreens::tell);
}

void DialScreens::use(std::unique_ptr<DialLink> link) {
    link_ = std::move(link);
    link_->moved = [this](Dial move, qint64 made) { QMetaObject::invokeMethod(this, [this, move, made] { emit moved(move, made); }, Qt::QueuedConnection); };
    link_->there = [this](const DialsThere& now) {
        QMetaObject::invokeMethod(this, [this, now] {
            silent_.start();
            heard_ = true;
            heard(now);
            tell();
        }, Qt::QueuedConnection);
    };
    link_->start();
}

void DialScreens::watch(QQuickWindow* window) {
    window_ = window;
    window->installEventFilter(this);
    sleep();
}

bool DialScreens::eventFilter(QObject*, QEvent* event) {
    if (event->type() == QEvent::Expose || event->type() == QEvent::Hide) QMetaObject::invokeMethod(this, &DialScreens::sleep, Qt::QueuedConnection);  // when the window knows it itself
    return false;
}

void DialScreens::sleep() {
    if (!window_ || !window_->isExposed()) {
        if (!asleep_ && !unseen_.isActive()) unseen_.start();
        return;
    }
    unseen_.stop();
    asleep_ = false;
    tell();
}

void DialScreens::heard(const DialsThere& now) {
    const auto was = std::exchange(there_, now);
    if (was == now) return;
    if (was.ask != now.ask) away_ = false;
    if (was.ask == DialsThere::Ask::PressLeft && now.ask == DialsThere::Ask::Nothing && now.left && now.right) settled_.start();
    else settled_.stop();
    emit askChanged();
}

QString DialScreens::ask() const {
    if (away_) return {};
    switch (there_.ask) {
    case DialsThere::Ask::PressLeft: return QStringLiteral("press-left");
    case DialsThere::Ask::OtherDial: return QStringLiteral("other-dial");
    case DialsThere::Ask::OneName: return QStringLiteral("one-name");
    case DialsThere::Ask::Nothing: break;
    }
    return settled_.isActive() ? QStringLiteral("settled") : QString();
}

void DialScreens::putAway() {
    away_ = true;
    emit askChanged();
}

// As Dials::turn decides what a move is for.
DialFaces DialScreens::faces() const {
    DialFaces now;
    now.day = appearance_.mode() == "day";
    now.asleep = asleep_;
    const auto name = [this](const QString& feature) {
        const auto* app = features_.snapshot().find(feature);
        return app ? app->name : QString();
    };
    const auto dials = host_.projection().dials;
    if (const auto page = dials == exp::Dials::None ? QString() : host_.dialsOf(); !page.isEmpty()) {
        now.left.title = now.right.title = name(page);
        now.left.turns = now.right.turns = true;
        return now;
    }
    now.left.title = tr("Volume");
    if (audio_.error().isEmpty()) {
        const double gain = audio_.baseGain();
        now.left.value = audio_.muted() ? tr("Muted") : QString::number(qRound(gain * 100));
        now.left.unit = audio_.muted() ? QString() : QStringLiteral("%");
        now.left.turns = now.left.ranged = true;
        now.left.at = qBound(0, qRound(gain * 10000), 10000);
        now.left.most = 10000;
    }
    switch (dials) {
    case exp::Dials::None: break;
    case exp::Dials::Home: now.right = {tr("Cards"), name(host_.markedOf()), {}, true}; break;
    case exp::Dials::Settings: now.right = {tr("Settings"), name(host_.markedOf()), {}, true}; break;
    case exp::Dials::Card: {
        const auto* app = features_.snapshot().owner(host_.active());
        now.right = {tr("Open cards"), app ? app->name : QString(), {}, true};
        break;
    }
    }
    return now;
}

void DialScreens::tell() {
    if (heard_) link_->show(faces());
}

}  // namespace ivx::ui
