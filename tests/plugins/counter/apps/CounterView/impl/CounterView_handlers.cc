#include "lib/CounterView.hh"

namespace system_counter {

namespace rt = ::theia::runtime;

std::optional<CounterState> CounterInView::read(Ref& counter) {
    const auto r = rt::call<CounterState>(counter, CounterNow{}, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    return r.reply;
}

QVariantMap CounterInView::map(const State& s) { return {{"count", s.count}}; }

std::optional<QVariantMap> CounterInView::act(Ref& counter, const ivx::ViewCall& call, const Tell& tell) {
    CounterAdd m{};
    m.more = call.arguments["more"].toUInt();
    const auto r = rt::call<CounterAnswer>(counter, m, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    tell(r.reply.state);
    return QVariantMap{{"done", true}};
}

void CounterView::init(CounterViewState& s) { s.view.init(*this); }
void CounterView::handle_cast(const CounterState& m, CounterViewState& s) { s.view.event(m); }
void CounterView::handle_info(const char* info, CounterViewState& s) { s.view.info(*this, info); }

}  // namespace system_counter
