#pragma once

#include "lib/VideosPlugin_netgraph.hh"

#include "Attach.h"
#include "PageSound.h"

#include <cstdint>
#include <memory>
#include <string>

namespace system_videos {

class VideosPlugin;

struct VideosPluginState {
    std::string start;
    uint64_t revision = 1;
    ivx::plugin::PageWord order = ivx::plugin::PageWord::Stop;
    uint32_t number = 0;  // of the order; 0: none yet
    std::unique_ptr<ivx::plugin::PageSound<VideosPlugin, netgraph::AudioPortRef>> sound;
    std::unique_ptr<ivx::plugin::Attach> attach;
};

}  // namespace system_videos
