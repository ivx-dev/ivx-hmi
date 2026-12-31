#include "lib/FeedsView.hh"

#include "SettingsView.h"
#include "settings.hh"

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
// The buttons that ask Nina, by the names the QML has for them.
constexpr std::pair<const char*, FeedsWish> Wishes[] = {{"read", FEEDS_READ_NEWS}, {"read_story", FEEDS_READ_STORY}, {"more", FEEDS_TELL_MORE}};
QString word(FeedsWish w) {
    for (const auto& [name, wish] : Wishes)
        if (wish == w) return name;
    return {};
}
template <size_t N> bool put(char (&to)[N], const QString& from) {
    const auto text = from.toUtf8();
    if (size_t(text.size()) >= N) return false;
    std::copy(text.begin(), text.end(), to), to[text.size()] = 0;
    return true;
}
template <class Result> std::optional<QVariantMap> answered(const Result& r) {
    if (r.tag != rt::CallTag::Reply) return {};
    return QVariantMap{{"done", r.reply.reason == system_ivx_plugin::PLUGIN_OK}};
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
        stories.append(QVariantMap{{"key", QString::fromUtf8(from.key)},
                                   {"publisher", QString::fromUtf8(from.publisher)},
                                   {"title", QString::fromUtf8(from.title)},
                                   {"summary", QString::fromUtf8(from.summary)},
                                   // When it was, so that the view's "ago" goes on by itself; 0: not known.
                                   {"published", from.minutes_ago_count ? now - qint64(from.minutes_ago[0]) * 60 : 0}});
    }
    for (pb_size_t i = 0; i < s.publishers_count; ++i)
        publishers.append(QVariantMap{{"name", QString::fromUtf8(s.publishers[i].name)}, {"reading", word(s.publishers[i].reading)}});
    QStringList asks;
    for (pb_size_t i = 0; i < s.nina.offered_count; ++i) asks << word(s.nina.offered[i]);
    return {{"phase", word(s.phase)}, {"stories", stories}, {"publishers", publishers}, {"asks", asks},
            {"doing", word(s.nina.doing)}, {"with", QString::fromUtf8(s.nina.story)}, {"refused", QString::fromUtf8(s.nina.refused)}};
}

// A press opens and closes a story within the view. What asks something of Nina goes to the plugin's process, and so does what is looked at.
std::optional<QVariantMap> FeedsInView::act(Ref& plugin, const ivx::ViewCall& call, const Tell&) {
    if (ivx::isSettings(call))
        return ivx::settings<FeedsSettingsGet, FeedsSettingsSet, FeedsSettingsNow, FeedsSettingsAnswer>(plugin, call);
    if (call.operation == "ask") {
        FeedsAsk m{};
        for (const auto& [name, wish] : Wishes)
            if (call.arguments["wish"] == name) m.wish = wish;
        if (m.wish == FEEDS_WISH_NONE || !put(m.story, call.arguments["story"].toString())) return QVariantMap{{"done", false}};
        return answered(rt::call<FeedsAsked>(plugin, m, 0, 1000));
    }
    if (call.operation == "look") {
        FeedsLook m{};
        m.open = call.arguments["open"].toBool();
        if (!put(m.story, call.arguments["story"].toString())) return QVariantMap{{"done", false}};
        return answered(rt::call<FeedsAsked>(plugin, m, 0, 1000));
    }
    return QVariantMap{{"done", false}};
}

void FeedsView::init(FeedsViewState& s) { s.view.init(*this); }
void FeedsView::handle_cast(const FeedsPage& m, FeedsViewState& s) { s.view.event(m); }
void FeedsView::handle_info(const char* info, FeedsViewState& s) { s.view.info(*this, info); }

}  // namespace system_feeds
