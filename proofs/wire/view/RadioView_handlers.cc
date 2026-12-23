// The view's node: it reads the state when a connection is made, passes events on, and makes the calls. Everything it
// has for the view is posted to Qt's thread, in the order it came.
#include "lib/RadioView.hh"

#include "RadioModel.h"
#include "trace.h"

#include "TimerService.hh"

namespace system_ivxlayer {
namespace {
constexpr int kConnect = 500, kAgain = 500, kRead = 1000, kAct = 3000;  // an act: the plugin's call_ms and a second

template <class F> void toQt(RadioModel* m, F f) { QMetaObject::invokeMethod(m, std::move(f), Qt::QueuedConnection); }

void lose(RadioViewState& s) {
    if (!s.radio) return;
    s.radio.reset();
    toQt(s.model, [m = s.model] { m->lost(); });
}
bool read(RadioViewState& s) {
    const auto r = ::theia::runtime::call<RadioState>(*s.radio, RadioStateRead{}, 0, kRead);
    if (r.tag != ::theia::runtime::CallTag::Reply) { lose(s); return false; }
    toQt(s.model, [m = s.model, v = r.reply] { m->snapshot(v); });
    return true;
}
bool reach(RadioViewState& s) {
    if (s.radio) return true;
    if (!s.present) return false;
    auto ref = std::make_unique<netgraph::RadioPluginRef>();
    if (!ref->connect(kConnect)) return false;
    s.radio = std::move(ref);
    return read(s);
}
}

void RadioView::init(RadioViewState& s) {
    s.model = RadioModel::instance;
    const auto g = pg_join<RadioState>();
    ::wire::trace("view", "init", "\"group\":%s", g.ok ? "true" : "false");
    // The kernel says when the plugin's address appears and when it goes; nothing is asked for in a loop.
    const uint32_t here = netgraph::RadioPluginRef::tipc_instance + ::theia::runtime::stack_instance_offset();
    s.topology.subscribe(netgraph::RadioPluginRef::tipc_type, here, here);
    s.topology.start([this](const ::theia::runtime::TopologyEvent& e) { ::theia::runtime::post_info(*this, e.present ? "up" : "down"); });
}

void RadioView::handle_info(const char* info, RadioViewState& s) {
    const std::string_view what = info;
    if (what == "up" || what == "retry") {
        if (what == "up") { lose(s); s.present = true; }
        // There, and not reached: a process that is stopped, or busy for longer than we wait.
        if (!reach(s) && s.present) ::theia::runtime::send_after(::theia::runtime::process_timers(), kAgain, *this, "retry");
    } else if (what == "down") {
        s.present = false;
        lose(s);
    } else if (what == "again") {
        if (reach(s)) read(s);
    } else if (Ask a; what == "ask" && s.model->next(&a)) {
        if (!reach(s)) { toQt(s.model, [m = s.model] { m->unknown("not sent: the plugin is not there"); }); return; }
        const auto done = [&](const auto& r) {
            if (r.tag == ::theia::runtime::CallTag::Reply) { toQt(s.model, [m = s.model, v = r.reply] { m->answer(v); }); return; }
            toQt(s.model, [m = s.model] { m->unknown("no answer in time"); });
            lose(s);
            ::theia::runtime::send_after(::theia::runtime::process_timers(), kAgain, *this, "retry");
        };
        if (a.what == Ask::Play) {
            RadioPlay q{};
            qstrncpy(q.station, a.station.constData(), sizeof q.station);
            done(::theia::runtime::call<RadioAnswer>(*s.radio, q, 0, kAct));
        } else if (a.what == Ask::Next) {
            done(::theia::runtime::call<RadioAnswer>(*s.radio, RadioNext{}, 0, kAct));
        } else {
            done(::theia::runtime::call<RadioAnswer>(*s.radio, RadioStop{}, 0, kAct));
        }
    }
}

void RadioView::handle_cast(const RadioState& e, RadioViewState& s) {
    toQt(s.model, [m = s.model, e] { m->event(e); });
}
}
