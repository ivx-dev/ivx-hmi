#pragma once

// The product's token source: the operating system's random generator.
// (Tests inject a deterministic Entropy instead.)

#include "Audio.h"
#include <random>

namespace ivx::audio {

class RandomEntropy final : public Entropy {
public:
    uint64_t next() override { return (uint64_t(device_()) << 32) | device_(); }

private:
    std::random_device device_;
};

}  // namespace ivx::audio
