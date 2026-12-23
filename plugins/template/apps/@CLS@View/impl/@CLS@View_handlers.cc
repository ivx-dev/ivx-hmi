#include "lib/@CLS@View.hh"

#include "SettingsView.h"
#include "settings.hh"

namespace system_@NAME@ {

namespace rt = ::theia::runtime;

std::optional<@CLS@State> @CLS@InView::read(Ref& plugin) {
    const auto r = rt::call<@CLS@State>(plugin, @CLS@Now{}, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    return r.reply;
}

QVariantMap @CLS@InView::map(const State& s) { return {{"count", s.count}}; }

std::optional<QVariantMap> @CLS@InView::act(Ref& plugin, const ivx::ViewCall& call, const Tell& tell) {
    if (ivx::isSettings(call))
        return ivx::settings<@CLS@SettingsGet, @CLS@SettingsSet, @CLS@SettingsNow, @CLS@SettingsAnswer>(plugin, call);
    @CLS@Add m{};
    m.more = call.arguments["more"].toUInt();
    const auto r = rt::call<@CLS@Answer>(plugin, m, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    tell(r.reply.state);
    return QVariantMap{{"done", true}};
}

void @CLS@View::init(@CLS@ViewState& s) { s.view.init(*this); }
void @CLS@View::handle_cast(const @CLS@State& m, @CLS@ViewState& s) { s.view.event(m); }
void @CLS@View::handle_info(const char* info, @CLS@ViewState& s) { s.view.info(*this, info); }

}  // namespace system_@NAME@
