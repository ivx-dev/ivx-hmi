#pragma once

#include <QList>
#include <QRectF>
#include <algorithm>

namespace ivx::ui {

// Home as Nina Live's page (nina-kiosk ha-ui/www/nina/side.html, .page and .row): one column that
// scrolls, each card as high as its content. Two `size: half` cards that follow each other share
// a row, each with its own height, aligned at the top; a half card alone takes the whole width.
struct HomeCard {
    qreal height = 0;
    bool half = false;
};

inline QList<QRectF> homeColumn(const QList<HomeCard>& cards, qreal width, qreal gap) {
    QList<QRectF> places;
    qreal y = 0;
    for (qsizetype i = 0; i < cards.size(); ++i) {
        if (cards[i].half && i + 1 < cards.size() && cards[i + 1].half) {
            const qreal half = (width - gap) / 2;
            places << QRectF(0, y, half, cards[i].height) << QRectF(half + gap, y, half, cards[i + 1].height);
            y += std::max(cards[i].height, cards[i + 1].height) + gap;
            ++i;
        } else {
            places << QRectF(0, y, width, cards[i].height);
            y += cards[i].height + gap;
        }
    }
    return places;
}

}  // namespace ivx::ui
