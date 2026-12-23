#include "Attach.h"

#include "Logger.hh"
#include "MachineInstance.hh"
#include "NodeRef.hh"
#include "RemoteCodec.hh"
#include "system/ivx_plugin/ivx_plugin.pb.h"

#include <chrono>

#ifndef THEIA_CODEC_system_ivx_plugin_PluginAttach
#define THEIA_CODEC_system_ivx_plugin_PluginAttach
THEIA_DECLARE_REMOTE_CODEC(system_ivx_plugin_PluginAttach)
#endif
#ifndef THEIA_CODEC_system_ivx_plugin_PluginAttached
#define THEIA_CODEC_system_ivx_plugin_PluginAttached
THEIA_DECLARE_REMOTE_CODEC(system_ivx_plugin_PluginAttached)
#endif

namespace ivx::plugin {
namespace {

namespace rt = ::theia::runtime;

struct Core {
    static constexpr const char* kNodeName = "core_port";
};
using CoreRef = rt::RemoteRef<Core, 0xd0495302, 0>;  // role `ivi-core`
constexpr int Wait = 500, Again = 1000, Unknown = 5000;

template <size_t N> void put(char (&to)[N], const std::string& from) { to[from.copy(to, N - 1)] = '\0'; }

}  // namespace

std::string newStart() {
    using namespace std::chrono;
    auto n = uint64_t(duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count());
    std::string out;
    for (; n; n /= 36) out.insert(out.begin(), "0123456789abcdefghijklmnopqrstuvwxyz"[n % 36]);
    return out;
}

Attach::Attach(Identity me) : me_(std::move(me)) {
    const uint32_t core = CoreRef::tipc_instance + rt::stack_instance_offset();
    core_.subscribe(CoreRef::tipc_type, core, core);
    thread_ = std::thread([this] { run(); });
    core_.start([this](const rt::TopologyEvent& e) {
        {
            const std::lock_guard lock(mutex_);
            present_ = due_ = e.present;
        }
        changed_.notify_one();
    });
}

Attach::~Attach() {
    core_.stop();
    {
        const std::lock_guard lock(mutex_);
        closing_ = true;
    }
    changed_.notify_one();
    thread_.join();
}

void Attach::run() {
    std::unique_lock lock(mutex_);
    for (;;) {
        changed_.wait(lock, [this] { return closing_ || due_; });
        if (closing_) return;
        due_ = false;
        lock.unlock();
        const int again = once();
        lock.lock();
        if (!again) continue;
        changed_.wait_for(lock, std::chrono::milliseconds(again), [this] { return closing_ || due_; });
        due_ = present_;
    }
}

int Attach::once() {
    CoreRef core;
    if (!core.connect(Wait)) return Again;
    system_ivx_plugin_PluginAttach m{};
    m.plugin = me_.id;
    put(m.name, me_.name);
    put(m.start, me_.start);
    put(m.version, me_.version);
    put(m.model, me_.model);
    const auto r = rt::call<system_ivx_plugin_PluginAttached>(core, m, 0, Wait);
    if (r.tag != rt::CallTag::Reply) return Again;
    if (r.reply.reason == system_ivx_plugin_PluginReason_PluginReason_PLUGIN_OK) {
        rt::process_logger().info("IVI Core knows this plugin now");
        refused_ = false;
        return 0;
    }
    if (!refused_) rt::process_logger().warn("IVI Core knows no plugin " + std::to_string(me_.id) + ", " + me_.name);
    refused_ = true;
    return Unknown;
}

}  // namespace ivx::plugin
