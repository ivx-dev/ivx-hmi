#pragma once
#include "AudioNode.h"

namespace system_heard_from {
struct SeatPortState {
    ivx::audio::AudioNode::Host* host = nullptr;
};
}  // namespace system_heard_from
