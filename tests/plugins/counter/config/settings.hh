// Made by plugins/generate from system/counter/package.art.
// keys: step down
#pragma once

#include "SettingsFields.h"
#include "system/counter/counter.pb.h"

namespace ivx::plugin {

template <> struct SettingsOf<system_counter_CounterSettings> {
    template <class M, class F> static void each(M& m, F&& f) {
        f("step", m.step, Number{1, 1, 100, 0});
        f("down", m.down, Toggle{false});
    }
};

}  // namespace ivx::plugin
