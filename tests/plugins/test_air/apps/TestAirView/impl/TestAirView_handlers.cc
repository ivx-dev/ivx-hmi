#include "lib/TestAirView.hh"

#include "lib/ivx_plugin_codecs.hh"

namespace system_test_air {
namespace {

namespace rt = ::theia::runtime;

QString word(AirPhase p) {
    switch (p) {
    case AIR_ASKED: return "asked";
    case AIR_CONFIRMED: return "confirmed";
    case AIR_REFUSED: return "refused";
    case AIR_NOT_SEEN: return "notSeen";
    case AIR_OVERTAKEN: return "overtaken";
    default: return "none";
    }
}

template <class M> bool named(M& m, const ivx::ViewCall& call) {
    const auto zone = call.arguments["zone"].toString().toUtf8();
    if (size_t(zone.size()) >= sizeof m.zone) return false;
    std::copy(zone.begin(), zone.end(), m.zone);
    return true;
}

template <class M> std::optional<QVariantMap> asked(TestAirInView::Ref& plugin, const M& m, const TestAirInView::Tell& tell) {
    const auto r = rt::call<AirAnswer>(plugin, m, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    tell(r.reply.state);
    return QVariantMap{{"done", r.reply.reason == system_ivx_plugin::PLUGIN_OK}};
}

}  // namespace

std::optional<AirState> TestAirInView::read(Ref& plugin) {
    const auto r = rt::call<AirState>(plugin, AirNow{}, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    return r.reply;
}

QVariantMap TestAirInView::map(const State& s) {
    QVariantList zones;
    for (size_t i = 0; i < s.zones_count; ++i) {
        const auto& z = s.zones[i];
        zones.append(QVariantMap{{"name", QString::fromUtf8(z.name)}, {"on", z.power == AIR_ON}, {"set", z.set_celsius},
                                 {"setPhase", word(z.set_phase)}, {"fan", z.fan_percent}, {"fanPhase", word(z.fan_phase)},
                                 {"readOnly", z.problem == AIR_READ_ONLY}});
    }
    return {{"zones", zones}};
}

// What a test does with `call`: it is the hand on the knob, the car, and also who asks without Nina.
std::optional<QVariantMap> TestAirInView::act(Ref& plugin, const ivx::ViewCall& call, const Tell& tell) {
    const QVariantMap no{{"done", false}};
    const int celsius = call.arguments["celsius"].toInt();
    if (call.operation == QLatin1String("hand")) {
        AirHand m{};
        m.celsius = celsius;
        return named(m, call) ? asked(plugin, m, tell) : no;
    }
    if (call.operation == QLatin1String("set")) {
        AirSet m{};
        m.celsius = celsius;
        return named(m, call) ? asked(plugin, m, tell) : no;
    }
    if (call.operation == QLatin1String("fan")) {
        AirFan m{};
        m.percent = call.arguments["percent"].toInt();
        return named(m, call) ? asked(plugin, m, tell) : no;
    }
    if (call.operation == QLatin1String("off")) {
        AirOff m{};
        return named(m, call) ? asked(plugin, m, tell) : no;
    }
    if (call.operation != QLatin1String("car")) return no;
    const auto takes = call.arguments["takes"].toString();
    AirCar m{};
    for (const auto phase : {AIR_CONFIRMED, AIR_REFUSED, AIR_NOT_SEEN})
        if (takes == word(phase)) m.takes = phase;
    return asked(plugin, m, tell);
}

void TestAirView::init(TestAirViewState& s) { s.view.init(*this); }
void TestAirView::handle_cast(const AirState& m, TestAirViewState& s) { s.view.event(m); }
void TestAirView::handle_info(const char* info, TestAirViewState& s) { s.view.info(*this, info); }

}  // namespace system_test_air
