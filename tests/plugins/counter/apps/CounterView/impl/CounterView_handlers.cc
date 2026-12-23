#include "lib/CounterView.hh"

#include "SettingsView.h"
#include "settings.hh"

namespace system_counter {

namespace rt = ::theia::runtime;

std::optional<CounterState> CounterInView::read(Ref& plugin) {
    const auto r = rt::call<CounterState>(plugin, CounterNow{}, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    return r.reply;
}

QVariantMap CounterInView::map(const State& s) { return {{"count", s.count}}; }

std::optional<QVariantMap> CounterInView::act(Ref& plugin, const ivx::ViewCall& call, const Tell& tell) {
    if (ivx::isSettings(call))
        return ivx::settings<CounterSettingsGet, CounterSettingsSet, CounterSettingsNow, CounterSettingsAnswer>(plugin, call);
    CounterAdd m{};
    m.more = call.arguments["more"].toUInt();
    const auto r = rt::call<CounterAnswer>(plugin, m, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    tell(r.reply.state);
    return QVariantMap{{"done", true}};
}

void CounterView::init(CounterViewState& s) { s.view.init(*this); }
void CounterView::handle_cast(const CounterState& m, CounterViewState& s) { s.view.event(m); }
void CounterView::handle_info(const char* info, CounterViewState& s) { s.view.info(*this, info); }

}  // namespace system_counter
