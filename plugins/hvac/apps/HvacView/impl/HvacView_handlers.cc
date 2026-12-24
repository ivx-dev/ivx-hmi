#include "lib/HvacView.hh"

#include "lib/ivx_plugin_codecs.hh"

namespace system_hvac {

namespace rt = ::theia::runtime;

namespace {

QString word(HvacPhase p) {
    switch (p) {
    case HVAC_ASKED: return "asked";
    case HVAC_CONFIRMED: return "confirmed";
    case HVAC_REFUSED: return "refused";
    case HVAC_NOT_SEEN: return "notSeen";
    case HVAC_OVERTAKEN: return "overtaken";
    default: return "none";
    }
}
QString word(HvacReach r) {
    switch (r) {
    case HVAC_FIXED: return "fixed";
    case HVAC_LOWEST: return "lowest";
    case HVAC_BETWEEN: return "between";
    case HVAC_HIGHEST: return "highest";
    default: return "";
    }
}

template <class M> std::optional<QVariantMap> asked(HvacInView::Ref& plugin, M m, const ivx::ViewCall& call, const HvacInView::Tell& tell) {
    const auto zone = call.arguments["zone"].toString().toUtf8();
    if (size_t(zone.size()) >= sizeof m.zone) return QVariantMap{{"done", false}};
    std::copy(zone.begin(), zone.end(), m.zone);
    const auto r = rt::call<HvacAnswer>(plugin, m, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    tell(r.reply.state);
    return QVariantMap{{"done", r.reply.reason == system_ivx_plugin::PLUGIN_OK}};
}

}  // namespace

std::optional<HvacState> HvacInView::read(Ref& plugin) {
    const auto r = rt::call<HvacState>(plugin, HvacNow{}, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    return r.reply;
}

QVariantMap HvacInView::map(const State& s) {
    QVariantList zones;
    for (size_t i = 0; i < s.zones_count; ++i) {
        const auto& z = s.zones[i];
        QVariantMap one{{"name", QString::fromUtf8(z.name)}, {"setPhase", word(z.set_phase)}, {"fanPhase", word(z.fan_phase)}, {"setReach", word(z.set_reach)}, {"fanReach", word(z.fan_reach)}};
        if (z.celsius_count) one["celsius"] = z.celsius[0];
        if (z.set_celsius_count) one["set"] = z.set_celsius[0];
        if (z.fan_percent_count) one["fan"] = z.fan_percent[0];
        zones.append(one);
    }
    return {{"standIn", s.stand_in}, {"zones", zones}};
}

// Asked for, as Nina does: what became of it is in the state. "done" is that the plugin took it.
std::optional<QVariantMap> HvacInView::act(Ref& plugin, const ivx::ViewCall& call, const Tell& tell) {
    bool number = false;
    if (call.operation == QLatin1String("set")) {
        HvacSet m{};
        m.celsius = call.arguments["celsius"].toFloat(&number);
        if (number) return asked(plugin, m, call, tell);
    }
    if (call.operation == QLatin1String("warmer")) return asked(plugin, HvacWarmer{}, call, tell);
    if (call.operation == QLatin1String("cooler")) return asked(plugin, HvacCooler{}, call, tell);
    if (call.operation == QLatin1String("fan")) {
        HvacFan m{};
        m.percent = call.arguments["percent"].toUInt(&number);
        if (number) return asked(plugin, m, call, tell);
    }
    return QVariantMap{{"done", false}};
}

void HvacView::init(HvacViewState& s) { s.view.init(*this); }
void HvacView::handle_cast(const HvacState& m, HvacViewState& s) { s.view.event(m); }
void HvacView::handle_info(const char* info, HvacViewState& s) { s.view.info(*this, info); }

}  // namespace system_hvac
