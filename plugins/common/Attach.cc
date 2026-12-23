#include "Attach.h"

#include "Logger.hh"
#include "MachineInstance.hh"
#include "NodeRef.hh"
#include "RemoteCodec.hh"
#include "system/ivx_plugin/ivx_plugin.pb.h"

#include <chrono>
#include <optional>

#ifndef THEIA_CODEC_system_ivx_plugin_PluginAttach
#define THEIA_CODEC_system_ivx_plugin_PluginAttach
THEIA_DECLARE_REMOTE_CODEC(system_ivx_plugin_PluginAttach)
#endif
#ifndef THEIA_CODEC_system_ivx_plugin_PluginAttached
#define THEIA_CODEC_system_ivx_plugin_PluginAttached
THEIA_DECLARE_REMOTE_CODEC(system_ivx_plugin_PluginAttached)
#endif
#ifndef THEIA_CODEC_system_ivx_plugin_PluginChanged
#define THEIA_CODEC_system_ivx_plugin_PluginChanged
THEIA_DECLARE_REMOTE_CODEC(system_ivx_plugin_PluginChanged)
#endif

namespace ivx::plugin {
namespace {

namespace rt = ::theia::runtime;

struct CorePort {
    static constexpr const char* kNodeName = "core_port";
};
struct NinaAgent {
    static constexpr const char* kNodeName = "nina_agent";
};
using CoreRef = rt::RemoteRef<CorePort, 0xd0495302, 0>;
using NinaRef = rt::RemoteRef<NinaAgent, 0xd0495305, 0>;
constexpr int Wait = 500, Again = 1000, Refused = 5000;

template <size_t N> void put(char (&to)[N], const std::string& from) { to[from.copy(to, N - 1)] = '\0'; }

const char* name(Peer peer) { return peer == Peer::Core ? "IVI Core" : "Nina"; }

// None: no answer.
template <class Ref> std::optional<system_ivx_plugin_PluginReason> ask(Ref& peer, const Identity& me) {
    if (!peer.connect(Wait)) return {};
    system_ivx_plugin_PluginAttach m{};
    m.plugin = me.id;
    put(m.name, me.name);
    put(m.start, me.start);
    put(m.version, me.version);
    put(m.model, me.model);
    const auto r = rt::call<system_ivx_plugin_PluginAttached>(peer, m, 0, Wait);
    if (r.tag != rt::CallTag::Reply) return {};
    return r.reply.reason;
}

}  // namespace

struct Attach::Nina {
    NinaRef ref;
};

std::string newStart() {
    using namespace std::chrono;
    auto n = uint64_t(duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count());
    std::string out;
    for (; n; n /= 36) out.insert(out.begin(), "0123456789abcdefghijklmnopqrstuvwxyz"[n % 36]);
    return out;
}

Attach::Attach(Peer peer, Identity me) : peer_(peer), me_(std::move(me)) {
    const uint32_t type = peer == Peer::Core ? CoreRef::tipc_type : NinaRef::tipc_type;
    const uint32_t instance = rt::stack_instance_offset();
    there_.subscribe(type, instance, instance);
    thread_ = std::thread([this] { run(); });
    there_.start([this](const rt::TopologyEvent& e) {
        {
            const std::lock_guard lock(mutex_);
            present_ = due_ = e.present;
            attached_ = false;
        }
        changed_.notify_one();
    });
}

Attach::~Attach() {
    there_.stop();
    {
        const std::lock_guard lock(mutex_);
        closing_ = true;
    }
    changed_.notify_one();
    thread_.join();
}

void Attach::changed(uint64_t revision) {
    {
        const std::lock_guard lock(mutex_);
        revision_ = revision;
    }
    changed_.notify_one();
}

void Attach::run() {
    std::unique_lock lock(mutex_);
    for (;;) {
        changed_.wait(lock, [this] { return closing_ || due_ || (attached_ && told_ != revision_); });
        if (closing_) return;
        // Whoever attaches is asked for the state after it: only what comes later is told.
        const auto revision = told_ = revision_;
        if (attached_ && !due_) {
            lock.unlock();
            const bool told = tell(revision);
            lock.lock();
            if (!told) {
                attached_ = false;
                due_ = present_;
            }
            continue;
        }
        due_ = false;
        lock.unlock();
        const int again = attach();
        lock.lock();
        if (!again) {
            attached_ = present_ && !due_;  // else it has gone meanwhile, or is another one
            continue;
        }
        changed_.wait_for(lock, std::chrono::milliseconds(again), [this] { return closing_ || due_; });
        due_ = present_;
    }
}

int Attach::attach() {
    std::optional<system_ivx_plugin_PluginReason> reason;
    if (peer_ == Peer::Nina) {
        nina_ = std::make_unique<Nina>();
        reason = ask(nina_->ref, me_);
    } else {
        CoreRef core;
        reason = ask(core, me_);
    }
    if (!reason) return Again;
    if (*reason == system_ivx_plugin_PluginReason_PluginReason_PLUGIN_OK) {
        rt::process_logger().info(std::string(name(peer_)) + " knows this plugin now");
        refused_ = false;
        return 0;
    }
    if (!refused_) rt::process_logger().warn(std::string(name(peer_)) + " does not take plugin " + std::to_string(me_.id) + ", " + me_.name +
                                             ": PluginReason " + std::to_string(int(*reason)));
    refused_ = true;
    return Refused;
}

bool Attach::tell(uint64_t revision) {
    if (!nina_) return true;  // IVI Core is not told
    system_ivx_plugin_PluginChanged m{};
    m.plugin = me_.id;
    m.has_stamp = true;
    put(m.stamp.start, me_.start);
    m.stamp.revision = revision;
    return nina_->ref.cast_(m);
}

}  // namespace ivx::plugin
