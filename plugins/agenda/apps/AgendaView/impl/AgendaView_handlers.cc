#include "lib/AgendaView.hh"

namespace system_nina_agenda {

namespace rt = ::theia::runtime;

std::optional<AgendaState> AgendaInView::read(Ref& nina) {
    const auto r = rt::call<AgendaState>(nina, AgendaNow{}, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    return r.reply;
}

namespace {
// As Nina Live's card calls them; one that is not known here gets its general sign.
QString word(AgendaKind k) {
    switch (k) {
    case AGENDA_EVENT: return "event";
    case AGENDA_TASK: return "task";
    case AGENDA_TIMER: return "timer";
    case AGENDA_ROUTINE: return "routine";
    default: return "other";
    }
}
QString word(AgendaAccount a) {
    switch (a) {
    case AGENDA_SIGNED_IN: return "signedIn";
    case AGENDA_UNREACHABLE: return "unreachable";
    default: return "notSignedIn";
    }
}
}  // namespace

QVariantMap AgendaInView::map(const State& s) {
    QVariantList coming;
    for (pb_size_t i = 0; i < s.coming_count; ++i) {
        const auto& c = s.coming[i];
        coming.append(QVariantMap{{"kind", word(c.kind)},
                                  {"what", QString::fromUtf8(c.what)},
                                  {"at", qint64(c.at)},
                                  {"end", qint64(c.end)},
                                  {"allDay", c.all_day}});
    }
    return {{"coming", coming}, {"more", int(s.more)}, {"account", word(s.account)}};
}

// Only what the page asks.
std::optional<QVariantMap> AgendaInView::act(Ref& nina, const ivx::ViewCall& call, const Tell&) { return ivx::PageCard<Ref>::act(nina, call, {}); }

void AgendaView::init(AgendaViewState& s) { s.view.init(*this); }
void AgendaView::handle_cast(const AgendaState& m, AgendaViewState& s) { s.view.event(m); }
void AgendaView::handle_cast(const PageState&, AgendaViewState&) {}  // the Agenda's own says it
void AgendaView::handle_cast(const PageEvent& m, AgendaViewState& s) { s.view.event(m); }
void AgendaView::handle_info(const char* info, AgendaViewState& s) { s.view.info(*this, info); }

}  // namespace system_nina_agenda
