#pragma once

#include <QObject>
#include <QString>
#include <utility>

namespace ivx::ui {

// Day or night, for the System UI and every page in it (ivx-docs IVX-HMI-DAY v0.1 §2): one property, `mode`, that the Theme, IVI
// Core's catalog and the pages follow (Shell.h). It is made of two words that come from outside, by the two slots, which are also
// the tests' hook:
//   choose(auto|light|dark)   the person's setting (Settings › Appearance), drawn by the settings card, kept by Nina in the one
//                             profile; Nina tells it (README.md, "Day and night", says by what)
//   sense(DAY|NIGHT)          the car's VSS Vehicle.Cabin.Infotainment.HMI.DayNightMode, from the position and the clock (its
//                             provider keeps the hysteresis around sunrise and sunset and ignores tunnels; not here)
// Light and Dark hold against DayNightMode until Auto is chosen again; Auto follows it. Until DayNightMode is heard Auto is dark:
// a dark screen never dazzles at night and still reads by day (base1 on base03, 5.6:1). Another word changes nothing.
class Appearance : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString choice READ choice NOTIFY changed FINAL)      // auto | light | dark
    Q_PROPERTY(QString daylight READ daylight NOTIFY changed FINAL)  // DAY | NIGHT, or empty: not heard
    Q_PROPERTY(QString mode READ mode NOTIFY changed FINAL)          // day | night: what is shown

public:
    using QObject::QObject;

    QString choice() const { return choice_; }
    QString daylight() const { return daylight_; }
    QString mode() const {
        if (choice_ == "light") return QStringLiteral("day");
        if (choice_ == "dark") return QStringLiteral("night");
        return daylight_ == "DAY" ? QStringLiteral("day") : QStringLiteral("night");
    }

    Q_INVOKABLE bool choose(const QString& choice) {
        if (choice != "auto" && choice != "light" && choice != "dark") return false;
        if (std::exchange(choice_, choice) != choice) emit changed();
        return true;
    }
    Q_INVOKABLE bool sense(const QString& daylight) {
        if (daylight != "DAY" && daylight != "NIGHT") return false;
        if (std::exchange(daylight_, daylight) != daylight) emit changed();
        return true;
    }

signals:
    void changed();

private:
    QString choice_ = QStringLiteral("auto");
    QString daylight_;
};

}  // namespace ivx::ui
