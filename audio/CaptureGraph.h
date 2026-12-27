#pragma once

// The microphone's routes on a live PipeWire graph (IVX-AUD 9). Two hold them:
//   - the session manager's hook (audiod/wireplumber/hold-capture.lua) links a recording stream to a microphone only while
//     that stream is named here, and says so back;
//   - this one takes away any link from a microphone to a stream that is not named, whoever made it.
// What passes between them is the hook's metadata "ivx-capture": key "permit", ours: "CLIENT REVISION SERIAL...", our own
// client's id, a number that grows, and the streams that may hear; key "holds", the hook's: the same words, once it is so.
// We are gone, and the hook holds every stream back. The hook is not there, and nothing is granted.
//
// A stream is its owner's by the unit or the user of its process (Unit.h), never by its name. A recording of what the car plays (a
// sink's monitor) is no microphone and is left alone.
//
// One thread: the loop's descriptor is for the owner's event loop, `dispatch()` when it is readable, `tick()` now and then.

#include "Capture.h"
#include <memory>

namespace ivx::audio {

class CaptureGraph final : public Microphone {
public:
    // units: by app. note: a line for the log.
    CaptureGraph(std::map<std::string, std::string> units, const Clock& clock, std::function<void(const std::string&)> note = {},
                 std::function<std::string(uint64_t pid, uint32_t uid)> unitOf = {});  // the last: for tests
    ~CaptureGraph() override;

    void attach(Capture& capture);  // once, before anything else
    int fd() const;                 // -1: PipeWire could not be set up
    void dispatch();
    void tick();

    void open(RouteId route, const std::string& app) override;
    void close(RouteId route) override;
    void closeAll() override;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

}  // namespace ivx::audio
