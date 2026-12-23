#include "lib/FeedsView.hh"

#include "SettingsView.h"
#include "settings.hh"

#include <QCryptographicHash>
#include <QDateTime>

namespace system_feeds {

namespace rt = ::theia::runtime;

// The words are the view's: a code is a word for the QML, and one it does not know is empty.
namespace {
const char* word(FeedsPhase p) {
    return p == FEEDS_LOADING ? "loading" : p == FEEDS_READY ? "ready" : p == FEEDS_OFFLINE ? "offline" : p == FEEDS_NONE_ON ? "none on" : "";
}
const char* word(FeedsReading r) {
    switch (r) {
    case FEEDS_READ: return "read";
    case FEEDS_NOT_REACHED: return "not reached";
    case FEEDS_REFUSED: return "refused";
    case FEEDS_NOT_UNDERSTOOD: return "not understood";
    case FEEDS_SWITCHED_OFF: return "switched off";
    default: return "";
    }
}
}  // namespace

std::optional<FeedsPage> FeedsInView::read(Ref& plugin) {
    const auto r = rt::call<FeedsPage>(plugin, FeedsShow{}, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    return r.reply;
}

QVariantMap FeedsInView::map(const State& s) {
    QVariantList stories, publishers;
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    for (pb_size_t i = 0; i < s.stories_count; ++i) {
        const auto& from = s.stories[i];
        // The same story has the same key, wherever it stands and after a new start.
        const auto key = QCryptographicHash::hash(QByteArray(from.publisher) + '\n' + from.title, QCryptographicHash::Sha256).toHex().left(12);
        stories.append(QVariantMap{{"key", QString::fromLatin1(key)},
                                   {"publisher", QString::fromUtf8(from.publisher)},
                                   {"title", QString::fromUtf8(from.title)},
                                   {"summary", QString::fromUtf8(from.summary)},
                                   // When it was, so that the view's "ago" goes on by itself; 0: not known.
                                   {"published", from.minutes_ago_count ? now - qint64(from.minutes_ago[0]) * 60 : 0}});
    }
    for (pb_size_t i = 0; i < s.publishers_count; ++i)
        publishers.append(QVariantMap{{"name", QString::fromUtf8(s.publishers[i].name)}, {"reading", word(s.publishers[i].reading)}});
    return {{"phase", word(s.phase)}, {"stories", stories}, {"publishers", publishers}};
}

// It only shows, and has the settings: a press opens and closes a story within the view.
std::optional<QVariantMap> FeedsInView::act(Ref& plugin, const ivx::ViewCall& call, const Tell&) {
    if (ivx::isSettings(call))
        return ivx::settings<FeedsSettingsGet, FeedsSettingsSet, FeedsSettingsNow, FeedsSettingsAnswer>(plugin, call);
    return QVariantMap{{"done", false}};
}

void FeedsView::init(FeedsViewState& s) { s.view.init(*this); }
void FeedsView::handle_cast(const FeedsPage& m, FeedsViewState& s) { s.view.event(m); }
void FeedsView::handle_info(const char* info, FeedsViewState& s) { s.view.info(*this, info); }

}  // namespace system_feeds
