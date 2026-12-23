// Made by plugins/generate from system/feeds/package.art.
// keys: bbc dw guardian npr
#pragma once

#include "SettingsFields.h"
#include "system/feeds/feeds.pb.h"

namespace ivx::plugin {

template <> struct SettingsOf<system_feeds_FeedsSettings> {
    template <class M, class F> static void each(M& m, F&& f) {
        f("bbc", m.bbc, Toggle{true});
        f("dw", m.dw, Toggle{true});
        f("guardian", m.guardian, Toggle{true});
        f("npr", m.npr, Toggle{true});
    }
};

}  // namespace ivx::plugin
