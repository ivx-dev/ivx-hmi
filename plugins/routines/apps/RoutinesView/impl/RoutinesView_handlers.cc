#include "lib/RoutinesView.hh"

#include <algorithm>

namespace system_nina_routines {

namespace rt = ::theia::runtime;

std::optional<RoutinesState> RoutinesInView::read(Ref& nina) {
    const auto r = rt::call<RoutinesState>(nina, RoutinesNow{}, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    return r.reply;
}

QVariantMap RoutinesInView::map(const State& s) {
    QVariantList routines;
    for (pb_size_t i = 0; i < s.routines_count; ++i) {
        const auto& r = s.routines[i];
        routines.append(QVariantMap{{"id", QString::fromUtf8(r.id)},
                                    {"name", QString::fromUtf8(r.name)},
                                    {"when", QString::fromUtf8(r.when)},
                                    {"what", QString::fromUtf8(r.what)},
                                    {"on", r.on},
                                    {"last", qint64(r.last)}});
    }
    return {{"routines", routines}, {"more", int(s.more)}};
}

// `press` {id, press: on, off or forget}: her rules decide, and she tells the list anew. Her answer waits for them: a few s at most.
std::optional<QVariantMap> RoutinesInView::act(Ref& nina, const ivx::ViewCall& call, const Tell&) {
    if (call.operation != QLatin1String("press")) return QVariantMap{{"done", false}};
    const auto id = call.arguments["id"].toString().toUtf8();
    const auto press = call.arguments["press"].toString();
    RoutinePressed m{};
    if (id.isEmpty() || id.size() >= qsizetype(sizeof m.id)) return QVariantMap{{"done", false}};
    std::copy(id.begin(), id.end(), m.id);
    m.press = press == "on" ? ROUTINE_ON : press == "off" ? ROUTINE_OFF : press == "forget" ? ROUTINE_FORGET : ROUTINE_PRESS_UNKNOWN;
    if (m.press == ROUTINE_PRESS_UNKNOWN) return QVariantMap{{"done", false}};
    const auto r = rt::call<RoutineAnswer>(nina, m, 0, 4000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    return QVariantMap{{"done", r.reply.done}, {"why", QString::fromUtf8(r.reply.why)}};
}

void RoutinesView::init(RoutinesViewState& s) { s.view.init(*this); }
void RoutinesView::handle_cast(const RoutinesState& m, RoutinesViewState& s) { s.view.event(m); }
void RoutinesView::handle_info(const char* info, RoutinesViewState& s) { s.view.info(*this, info); }

}  // namespace system_nina_routines
