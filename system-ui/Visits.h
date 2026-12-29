#pragma once

#include "FeatureModel.h"
#include "PresentationHost.h"
#include "Registry.h"
#include <QGuiApplication>
#include <QHash>
#include <QInputMethod>
#include <QTimer>
#include <functional>

namespace ivx::ui {

// The page of a plugin that comes by itself (README.md): of one that shows what is connected to the car and goes again, as a phone's
// own screen by its cable. Its view says the number of the visit that lasts (`visit`, ivi-core/README.md). Each comes up once, by
// L8's claim, and waits for what is above it. Whoever leaves it is not brought back; its card on Home is the way back. When it ends
// its page goes, and what was up before is up again, or Home. Nothing else is decided here.
class Visits : public QObject {
public:
    Visits(Registry& core, PresentationHost& host, FeatureModel& features);

    std::function<bool()> typing = [] { return QGuiApplication::inputMethod()->isVisible(); };  // on the on-screen keyboard

private:
    struct One {
        QString start;  // of the plugin's process, whose numbers they are
        quint64 number = 0;
        bool came = false;
        QString before;  // what was up when its page came up, by the plugin's name; empty: Home
    };
    // An id that has ended does not come back (Experience.h): each visit has its own.
    static QString claimOf(const QString& app, const One& one) { return "visit/" + app + "/" + one.start + "/" + QString::number(one.number); }
    void look();

    Registry& core_;
    PresentationHost& host_;
    FeatureModel& features_;
    QHash<QString, One> all_;
    QString up_;  // whose page is up, as it was when it last came to rest
    QTimer clock_;
    bool looking_ = false;
};

}  // namespace ivx::ui
