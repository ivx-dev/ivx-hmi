#include "lib/GoogleView.hh"

namespace system_google {

namespace rt = ::theia::runtime;

namespace {

const char* word(int phase) {
    switch (phase) {
    case system_google_GooglePhase_GooglePhase_GOOGLE_NO_SIGN_IN: return "no sign-in";
    case system_google_GooglePhase_GooglePhase_GOOGLE_OFF: return "off";
    case system_google_GooglePhase_GooglePhase_GOOGLE_NOT_GRANTED: return "not granted";
    case system_google_GooglePhase_GooglePhase_GOOGLE_WELL: return "well";
    case system_google_GooglePhase_GooglePhase_GOOGLE_UNREACHABLE: return "unreachable";
    case system_google_GooglePhase_GooglePhase_GOOGLE_REFUSED: return "refused";
    case system_google_GooglePhase_GooglePhase_GOOGLE_ENDED: return "ended";
    default: return "asking";
    }
}

template <class S> QVariantMap service(const S& s) {
    QVariantMap out{{"phase", word(s.phase)}, {"count", s.count}};
    if (s.minutes_ago_count) out["minutes_ago"] = s.minutes_ago[0];
    return out;
}

}  // namespace

std::optional<GoogleState> GoogleInView::read(Ref& plugin) {
    const auto r = rt::call<GoogleState>(plugin, GoogleNow{}, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    return r.reply;
}

QVariantMap GoogleInView::map(const State& s) {
    return {{"phase", word(s.phase)}, {"calendar", service(s.calendar)}, {"tasks", service(s.tasks)}};
}

std::optional<QVariantMap> GoogleInView::act(Ref& plugin, const ivx::ViewCall& call, const Tell& tell) {
    if (call.operation != QLatin1String("again")) return QVariantMap{{"done", false}};
    const auto r = rt::call<GoogleState>(plugin, GoogleAgain{}, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    tell(r.reply);
    return QVariantMap{{"done", true}};
}

void GoogleView::init(GoogleViewState& s) { s.view.init(*this); }
void GoogleView::handle_cast(const GoogleState& m, GoogleViewState& s) { s.view.event(m); }
void GoogleView::handle_info(const char* info, GoogleViewState& s) { s.view.info(*this, info); }

}  // namespace system_google
