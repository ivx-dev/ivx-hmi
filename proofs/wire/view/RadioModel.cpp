#include "RadioModel.h"

#include "lib/RadioView.hh"
#include "trace.h"

using ::wire::trace;
RadioModel* RadioModel::instance = nullptr;

void RadioModel::ask(Ask a) {
    { std::lock_guard l(m_mutex); m_asks.push_back(std::move(a)); }
    ::theia::runtime::post_info(*node, "ask");
}
bool RadioModel::next(Ask* a) {
    std::lock_guard l(m_mutex);
    if (m_asks.empty()) return false;
    *a = std::move(m_asks.front());
    m_asks.pop_front();
    return true;
}
// Events and answers come by two ways, so an answer can overtake the event of an earlier change: within one start the
// higher revision wins. Another start is taken only from a state that was read on a connection of now.
void RadioModel::snapshot(const system_ivxlayer_RadioState& s) {
    m_linked = true;
    if (std::string_view(s.stamp.start) != m_state.stamp.start) last = 0;
    if (std::string_view(s.stamp.start) != m_state.stamp.start || s.stamp.revision >= m_state.stamp.revision) take(s, "snapshot");
}
void RadioModel::event(const system_ivxlayer_RadioState& s) {
    ++events;
    if (std::string_view(s.stamp.start) != m_state.stamp.start) { ++foreign; Q_EMIT again(); return; }
    if (s.stamp.revision < last) ++disorder;
    last = s.stamp.revision;
    if (s.stamp.revision <= m_state.stamp.revision) { ++old; return; }
    if (s.stamp.revision > m_state.stamp.revision + 1) ++gaps;
    take(s, "event");
}
void RadioModel::answer(const system_ivxlayer_RadioAnswer& a) {
    trace("view", "answer", "\"reason\":%d,\"error\":\"%s\",\"revision\":%llu", int(a.reason), a.error, (unsigned long long)a.state.stamp.revision);
    if (std::string_view(a.state.stamp.start) == m_state.stamp.start && a.state.stamp.revision > m_state.stamp.revision) take(a.state, "answer");
}
void RadioModel::unknown(const QString& why) { trace("view", "outcome_unknown", "\"why\":\"%s\"", why.toUtf8().constData()); }
void RadioModel::lost() {
    m_linked = false;
    trace("view", "lost");
    Q_EMIT changed();
}
void RadioModel::take(const system_ivxlayer_RadioState& s, const char* from) {
    m_state = s;
    ++taken;
    trace("view", "state", "\"from\":\"%s\",\"start\":\"%s\",\"revision\":%llu,\"state\":\"%s\",\"module_starts\":%u", from, s.stamp.start, (unsigned long long)s.stamp.revision, s.state, s.stamp.module_starts);
    Q_EMIT changed();
}
