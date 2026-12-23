// The radio's node: its module, and what the module told during a call, sent when the call is over.
#pragma once
#include "lib/RadioPlugin_netgraph.hh"
#include "module.h"

#include <memory>
#include <string>
#include <vector>

namespace system_ivxlayer {
struct RadioPluginState {
    std::unique_ptr<Module> module;
    std::unique_ptr<netgraph::AudioServiceExampleRef> audio;
    std::vector<std::string> told;
    uint32_t starts = 0;
    uint64_t lease = 0;
};
}
