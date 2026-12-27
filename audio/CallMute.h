#pragma once

// A call's mute (IVX-IMP-003, the call's sound): the car's own side, what goes to the phone. oFono 2.19's hands-free
// driver has no mute (drivers/hfpmodem/call-volume.c: `.mute = NULL`), so CallVolume.Muted is NotImplemented on every
// phone; the car mutes it instead. Behind the seam CallMute: PipeWire in the service, a stand-in in tests.
//
// What is muted: the echo canceller's source `ivx.call.source` (meta-ivx, 62-ivx-call.conf), a phone's `bluez_output.*`
// and a part's capture stream of the role Call, each once the session manager's hook has muted and marked it; all of
// them to the same state. Always by the node's own Props mute, never by unlinking. The canceller's source lives in
// WirePlumber's process, and goes and comes again (born muted) when WirePlumber restarts.

#include <cstdint>
#include <map>
#include <set>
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
// does what it returns. A call's microphone is born muted: the session manager's hook (ivx-image) mutes it when it appears
// and then marks it (metadata `ivx-aud`, key `muted`, the node's serial). Only a marked node is touched; every marked node
// is set to the state wanted, which is muted until a Call turn is granted. The mark may come before the node is seen or
// after; a new mark for a known node (WirePlumber restarted, its new hook muted it again) has the state set again.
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
    // A call's node, by its id and serial: set now if its mark came first, else left alone until it comes.
    Sets appeared(uint32_t id, uint64_t serial) {
        const bool marked = marks_.count(serial) > 0;
        nodes_[id] = {serial, marked};
        if (!marked) return {};
        return {{id, muted_}};
    }
    // The hook's mark (a serial): the node set to the state wanted, again if it was marked before.
    Sets mark(uint64_t serial) {
        marks_.insert(serial);
        Sets out;
        for (auto& [id, n] : nodes_)
            if (n.serial == serial) {
                n.marked = true;
                out.emplace_back(id, muted_);
            }
        return out;
    }
    void gone(uint32_t id) {
        const auto it = nodes_.find(id);
        if (it == nodes_.end()) return;
        marks_.erase(it->second.serial);
        nodes_.erase(it);
    }
    void clear() {  // the graph is gone; the state wanted stays
        nodes_.clear();
        marks_.clear();
    }
    bool muted() const { return muted_; }
    bool any() const { return !nodes_.empty(); }
    bool marked(uint32_t id) const {
        const auto it = nodes_.find(id);
        return it != nodes_.end() && it->second.marked;
    }

private:
    Sets all() const {
        Sets out;
        for (const auto& [id, n] : nodes_)
            if (n.marked) out.emplace_back(id, muted_);
        return out;
    }

    struct Node {
        uint64_t serial = 0;
        bool marked = false;
    };
    std::map<uint32_t, Node> nodes_;
    std::set<uint64_t> marks_;
    bool muted_ = true;  // born muted, and kept so until a Call turn is granted
};

}  // namespace ivx::audio
