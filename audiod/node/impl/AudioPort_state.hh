#pragma once
#include "AudioNode.h"

namespace system_ivxaudio {
struct AudioPortState {
    ivx::audio::AudioNode::Host* host = nullptr;
};
}  // namespace system_ivxaudio
