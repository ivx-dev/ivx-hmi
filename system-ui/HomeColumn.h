#pragma once

#include <QList>
#include <QRectF>
#include <QStringList>
#include <algorithm>

namespace ivx::ui {

// Home as Nina Live's page (nina-kiosk ha-ui/www/nina/side.html, .page and .row): one column that
// scrolls, each card as high as its content. Two half cards that follow each other share a row and
// are as high as the higher of them; a half card alone takes the whole width.
struct HomeCard {
    qreal height = 0;
    bool half = false;
};

// The order on Home (the owner, 29 December 2026): the weather's line across, for it can be long; then two to a row:
// climate and cabin, radio and videos, agenda and news; navigation, the manual, the car check. One that is not there leaves no gap.
// A plugin that is not named here comes after them, by its number: a person scrolls to it, or asks Nina. The last is what Nina did and why.
inline qsizetype homePlace(const QString& plugin) {
    static const QStringList order{"weather", "hvac", "cabin-management", "web-radio", "videos", "agenda", "feeds", "navigation", "car-manual", "diagnostics"};
    const auto at = order.indexOf(plugin);
    return at >= 0 ? at : order.size() + (plugin == "narration");
}
inline bool homeHalf(const QString& plugin) { return plugin != "weather"; }

inline QList<QRectF> homeColumn(const QList<HomeCard>& cards, qreal width, qreal gap) {
    QList<QRectF> places;
    qreal y = 0;
    for (qsizetype i = 0; i < cards.size(); ++i) {
        if (cards[i].half && i + 1 < cards.size() && cards[i + 1].half) {
            const qreal half = (width - gap) / 2;
            const qreal high = std::max(cards[i].height, cards[i + 1].height);
            places << QRectF(0, y, half, high) << QRectF(half + gap, y, half, high);
            y += high + gap;
            ++i;
        } else {
            places << QRectF(0, y, width, cards[i].height);
            y += cards[i].height + gap;
        }
    }
    return places;
}

}  // namespace ivx::ui
