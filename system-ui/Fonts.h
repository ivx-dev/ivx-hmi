#pragma once

#include <QFontDatabase>
#include <QGuiApplication>

namespace ivx::ui {

// The car's typeface (IVX-HMI 8.1), one file of the image (meta-ivx, ivx-font-roboto-flex): all its weights in it, and every digit as
// wide as the next. Text is 400, what is important 500 to 600. What it has no sign for, and all where it is not installed, comes
// from the font that the system would have taken.
inline constexpr auto Family = "Roboto Flex";
inline bool useFamily() {
    auto font = QGuiApplication::font();
    const auto before = font.families();
    font.setFamilies(QStringList{Family} + before);
    font.setWeight(QFont::Normal);
    QGuiApplication::setFont(font);
    return QFontDatabase::hasFamily(Family);
}

}  // namespace ivx::ui
