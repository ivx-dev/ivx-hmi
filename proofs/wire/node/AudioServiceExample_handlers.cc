// A stand-in for the audio service: it grants every request. The real port as an Artheia interface is step 2.
#include "lib/AudioServiceExample.hh"

#include "trace.h"

namespace system_ivxlayer {
void AudioServiceExample::init(AudioServiceExampleState&) { ::wire::trace("audiod", "init"); }
void AudioServiceExample::handle_info(const char*, AudioServiceExampleState&) {}
FocusLease AudioServiceExample::handle_call(const FocusRequest& q, AudioServiceExampleState&) {
    static uint64_t last = 0;
    FocusLease r{};
    r.reason = 1;
    r.lease = ++last;
    r.state = 1;
    ::wire::trace("audiod", "focus", "\"plugin\":\"%s\",\"lease\":%llu", q.plugin, (unsigned long long)r.lease);
    return r;
}
FocusReleased AudioServiceExample::handle_call(const FocusRelease& q, AudioServiceExampleState&) {
    ::wire::trace("audiod", "release", "\"plugin\":\"%s\",\"lease\":%llu", q.plugin, (unsigned long long)q.lease);
    FocusReleased r{};
    r.reason = 1;
    return r;
}
}
