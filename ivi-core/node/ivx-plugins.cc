// ivx-plugins add|replace|remove NAME: the installer (ivx-bundle) tells IVI Core that it has laid a plugin, laid another version of it, or
// takes it away (ivx-docs, IVX-HMI-LIVE); a plugin that a person switches off or on is told as `replace`,
// when that is written down. 0: it can be shown now, or is gone; 1: not, and stderr says why; 2: that is no such command;
// 3: nothing is changed, for this plugin changes only with a new start of the System UI (view.restart in its plugin.yaml).
#include "NodeRef.hh"
#include "TipcMux.hh"

#include "system/ivx_plugin/ivx_plugin.pb.h"  // the generated header names its types and does not include it
#include "system/ivi_core/ivi_core.pb.h"

#include <cstdio>
#include <cstring>
#include <string>

THEIA_DECLARE_REMOTE_CODEC(system_ivi_core_CarPluginLive)
THEIA_DECLARE_REMOTE_CODEC(system_ivi_core_CarPluginAnswer)

namespace rt = ::theia::runtime;

struct Core {
    static constexpr const char* kNodeName = "core_port";
};

int tell(const system_ivi_core_CarPluginLive& m) {
    rt::RemoteRef<Core, 0xd0495302, 0> core;
    if (!core.connect(5000)) return std::fprintf(stderr, "ivx-plugins: %s %s: the System UI is not there\n", m.what, m.name), 1;
    const auto r = rt::call<system_ivi_core_CarPluginAnswer>(core, m, 0, 12000);  // IVI Core's own limit is 10 s
    const bool answered = r.tag == rt::CallTag::Reply;
    if (answered && r.reply.reason == system_ivx_plugin_PluginReason_PluginReason_PLUGIN_OK) return 0;
    std::fprintf(stderr, "ivx-plugins: %s %s: %s\n", m.what, m.name, answered ? r.reply.said : "the System UI does not answer");
    return answered && r.reply.anew ? 3 : 1;
}

int main(int argc, char** argv) {
    system_ivi_core_CarPluginLive m{};
    const std::string what = argc == 3 ? argv[1] : "", name = argc == 3 ? argv[2] : "";
    if ((what != "add" && what != "replace" && what != "remove") || name.empty() || name.size() >= sizeof m.name) {
        std::fprintf(stderr, "usage: ivx-plugins add|replace|remove NAME\n");
        return 2;
    }
    std::strcpy(m.what, what.c_str());
    std::strcpy(m.name, name.c_str());
    rt::TipcMux mux;  // it is what hears the answer
    rt::set_process_mux(&mux);
    mux.start();
    const int done = tell(m);
    rt::set_process_mux(nullptr);
    mux.stop();
    return done;
}
