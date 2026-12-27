#pragma once

// The colour scheme a plugin's view is given (ivx-docs IVX-HMI-VIEW §5): the roles of web/ivx.js's CSS variables, by the same
// names (--ivx-accent-text is accentText), in Solarized's values for the mode, "night" Solarized dark and "day" Solarized light
// (IVX-HMI-DAY §3). tests/theme/theme_test.py compares them with ivx.js, the System UI's Theme.qml and the catalog's Look.qml.
// Solarized: Copyright (c) 2011 Ethan Schoonover, MIT License (NOTICE).

#include <QColor>
#include <QString>
#include <QVariantMap>

namespace ivx {

inline QVariantMap scheme(const QString& mode) {
    const bool day = mode == "day";
    QVariantMap out{
        {"bg", QColor(day ? "#fdf6e3" : "#002b36")},
        {"surface", QColor(day ? "#eee8d5" : "#073642")},
        {"line", QColor(day ? "#eee8d5" : "#073642")},
        {"text", QColor(day ? "#073642" : "#93a1a1")},
        {"muted", QColor(day ? "#586e75" : "#839496")},
        {"accentText", QColor("#fdf6e3")},
        {"warn", QColor(day ? "#cb4b16" : "#b58900")},
        {"shadow", QColor(day ? "#d9fdf6e3" : "#d9002b36")},
        {"clear", QColor(day ? "#00fdf6e3" : "#00002b36")},
        {"accent", QColor("#cb4b16")},
        {"link", QColor("#268bd2")},
        {"yellow", QColor("#b58900")},
        {"orange", QColor("#cb4b16")},
        {"red", QColor("#dc322f")},
        {"magenta", QColor("#d33682")},
        {"violet", QColor("#6c71c4")},
        {"blue", QColor("#268bd2")},
        {"cyan", QColor("#2aa198")},
        {"green", QColor("#859900")},
    };
    out["mode"] = day ? QString("day") : QString("night");
    return out;
}

}  // namespace ivx
