#include "lib/HvacView.hh"

namespace system_hvac {

namespace rt = ::theia::runtime;

std::optional<HvacState> HvacInView::read(Ref& plugin) {
    const auto r = rt::call<HvacState>(plugin, HvacNow{}, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    return r.reply;
}

QVariantMap HvacInView::map(const State& s) {
    QVariantList zones;
    for (size_t i = 0; i < s.zones_count; ++i) {
        const auto& z = s.zones[i];
        QVariantMap one{{"name", QString::fromUtf8(z.name)}};
        if (z.celsius_count) one["celsius"] = z.celsius[0];
        if (z.set_celsius_count) one["set"] = z.set_celsius[0];
        if (z.fan_percent_count) one["fan"] = z.fan_percent[0];
        zones.append(one);
    }
    return {{"standIn", s.stand_in}, {"zones", zones}};
}

std::optional<QVariantMap> HvacInView::act(Ref&, const ivx::ViewCall&, const Tell&) { return QVariantMap{{"done", false}}; }

void HvacView::init(HvacViewState& s) { s.view.init(*this); }
void HvacView::handle_cast(const HvacState& m, HvacViewState& s) { s.view.event(m); }
void HvacView::handle_info(const char* info, HvacViewState& s) { s.view.info(*this, info); }

}  // namespace system_hvac
