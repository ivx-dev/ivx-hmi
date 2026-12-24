#include "lib/TimersView.hh"

namespace system_nina_timers {

namespace rt = ::theia::runtime;

std::optional<TimersState> TimersInView::read(Ref& nina) {
    const auto r = rt::call<TimersState>(nina, TimersNow{}, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    return r.reply;
}

QVariantMap TimersInView::map(const State& s) {
    QVariantList timers;
    for (pb_size_t i = 0; i < s.timers_count; ++i) {
        const auto& t = s.timers[i];
        timers.append(QVariantMap{{"number", int(t.number)},
                                  {"what", QString::fromUtf8(t.what)},
                                  {"at", qint64(t.at)},
                                  {"comesBack", QString::fromUtf8(t.comes_back)}});
    }
    return {{"timers", timers}, {"more", int(s.more)}};
}

// Her model has no operation that changes a timer.
std::optional<QVariantMap> TimersInView::act(Ref&, const ivx::ViewCall&, const Tell&) { return QVariantMap{{"done", false}}; }

void TimersView::init(TimersViewState& s) { s.view.init(*this); }
void TimersView::handle_cast(const TimersState& m, TimersViewState& s) { s.view.event(m); }
void TimersView::handle_info(const char* info, TimersViewState& s) { s.view.info(*this, info); }

}  // namespace system_nina_timers
