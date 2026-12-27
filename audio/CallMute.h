#pragma once

// A call's mute (IVX-IMP-003, the call's sound): the car's own side, what goes to the phone. oFono 2.19's hands-free
// driver has no mute (drivers/hfpmodem/call-volume.c: `.mute = NULL`), so CallVolume.Muted is NotImplemented on every
// phone; the car mutes it instead. Behind the seam CallMute: PipeWire in the service, a stand-in in tests.
//
// What is muted: the echo canceller's source `ivx.call.source` (meta-ivx, 62-ivx-call.conf) when it is there; else the
// call's own recording streams (a phone's `bluez_output.*`, a part's capture stream of the role Call). Always by the
// node's own Props mute, never by unlinking. The canceller's source lives in WirePlumber's process from the start, and
// goes and comes again when WirePlumber restarts: a mute asked during a call is set again on the new node.

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace ivx::audio {

class CallMute {
public:
    enum class Outcome { Done, Failed };  // Failed: there is no audio graph to set it on
    virtual ~CallMute() = default;
    // on: what goes to the phone is silent; off: heard again. Set now on what is there, and on what comes later.
    virtual Outcome mute(bool on) = 0;
    // Whether the graph has a call's microphone (the canceller's source or a call's recording stream). Unknown: the
    // graph is not known yet. A mute kept over the service's restart ends when there is none (audiod/README.md).
    enum class Presence { Unknown, None, Some };
    virtual Presence present() { return Presence::Unknown; }
};

// Which nodes carry a call's microphone, and what each must be set to. Plain bookkeeping, no PipeWire: the backend
// does what it returns.
class CallMicrophones {
public:
    enum class Kind { None, Canceller, Stream };
    using Sets = std::vector<std::pair<uint32_t, bool>>;  // node id -> its mute

    static constexpr const char* CancellerSource = "ivx.call.source";
    static constexpr const char* CaptureClass = "Stream/Input/Audio";

    // A node, by its node.name, media.class and media.role.
    static Kind kind(const std::string& name, const std::string& mediaClass, const std::string& role) {
        if (name == CancellerSource) return Kind::Canceller;
        if (mediaClass != CaptureClass) return Kind::None;
        if (name.rfind("bluez_output.", 0) == 0 || role == "Call") return Kind::Stream;
        return Kind::None;
    }

    Sets want(bool on) {
        muted_ = on;
        return all();
    }
    Sets appeared(uint32_t id, Kind kind) {
        if (kind == Kind::None) return {};
        nodes_[id] = kind;
        if (kind == Kind::Canceller) return all();  // the streams behind it are heard again
        return {{id, wanted(kind)}};
    }
    Sets gone(uint32_t id) {
        const auto it = nodes_.find(id);
        if (it == nodes_.end()) return {};
        const bool canceller = it->second == Kind::Canceller;
        nodes_.erase(it);
        return canceller ? all() : Sets{};  // without the canceller, the streams carry the mute
    }
    void clear() { nodes_.clear(); }  // the graph is gone; the mute wanted stays
    bool muted() const { return muted_; }
    bool any() const { return !nodes_.empty(); }

private:
    bool canceller() const {
        for (const auto& [id, kind] : nodes_)
            if (kind == Kind::Canceller) return true;
        return false;
    }
    bool wanted(Kind kind) const { return muted_ && (kind == Kind::Canceller || !canceller()); }
    Sets all() const {
        Sets out;
        for (const auto& [id, kind] : nodes_) out.emplace_back(id, wanted(kind));
        return out;
    }

    std::map<uint32_t, Kind> nodes_;
    bool muted_ = false;
};

}  // namespace ivx::audio
