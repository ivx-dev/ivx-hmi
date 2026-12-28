#include "SupervisorWatch.h"
#include "IvxLog.h"

#include "NodeRef.hh"
#include "system/supervisor/supervisor.pb.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

THEIA_DECLARE_REMOTE_CODEC(system_supervisor_GetTreeRequest)
THEIA_DECLARE_REMOTE_CODEC(system_supervisor_TreeSnapshot)
THEIA_DECLARE_REMOTE_CODEC(system_supervisor_ChildSelector)
THEIA_DECLARE_REMOTE_CODEC(system_supervisor_ControlReply)

namespace ivx {
namespace {

namespace rt = ::theia::runtime;

constexpr uint32_t PluginNode = 0xD0495301u;  // the address of every plugin's own node; the instance is its id
constexpr uint32_t GivenUp = 4, OverMemory = 8;  // Theia's NodeFlag, in ChildState.flags

struct Control { static constexpr const char* kNodeName = "supervisor_ctl"; };
using Supervisor = rt::RemoteRef<Control, 0x80020001u, 0u>;  // Theia's system/supervisor

// A node's row says where it is: "tipc=0xD0495301:3".
uint32_t pluginAt(const char* address) {
    if (std::strncmp(address, "tipc=", 5)) return 0;
    char* end = nullptr;
    if (std::strtoul(address + 5, &end, 0) != PluginNode || *end != ':') return 0;
    return uint32_t(std::strtoul(end + 1, nullptr, 0));
}

}  // namespace

void SupervisorWatch::ask() {
    Supervisor supervisor;
    if (!supervisor.connect(300)) return;
    std::map<std::string, PluginProcess> processes;
    Processes now;
    std::map<uint32_t, std::string> names;
    for (uint32_t offset = 0;;) {  // a process's row is before its nodes', but maybe on an earlier page
        system_supervisor_GetTreeRequest request{};
        request.offset = offset;
        const auto r = rt::call<system_supervisor_TreeSnapshot>(supervisor, request, 0, 1500);
        if (r.tag != rt::CallTag::Reply) return;
        const auto& page = r.reply;
        for (pb_size_t i = 0; i < page.children_count; ++i) {
            const auto& row = page.children[i];
            if (row.kind == 0) {
                PluginProcess p;
                p.stopped = row.state == 0;
                // Its restarts are counted, and the end after which there was none is one more.
                if (row.flags & GivenUp) p.failures = row.restart_count + 1;
                p.overMemory = row.flags & OverMemory;
                processes[row.name] = p;
            } else if (const auto id = pluginAt(row.start_cmd)) {
                now[id] = processes[row.parent_name];
                names[id] = row.parent_name;
            }
        }
        if (page.last_frame || !page.children_count) break;
        offset += page.children_count;
    }
    names_ = std::move(names);
    if (now == last_) return;
    last_ = std::move(now);
    changed_(last_);
}

SupervisorWatch::SupervisorWatch(std::function<void(const Processes&)> changed)
    : changed_(std::move(changed)), thread_([this] {
          std::unique_lock lock(mutex_);
          while (!stop_) {
              const auto wanted = std::exchange(wanted_, {});
              lock.unlock();
              for (const auto id : wanted) {
                  const auto name = names_.find(id);
                  Supervisor supervisor;
                  if (name == names_.end() || !supervisor.connect(300)) continue;
                  system_supervisor_ChildSelector which{};
                  std::snprintf(which.name, sizeof which.name, "%s", name->second.c_str());
                  const auto r = rt::call<system_supervisor_ControlReply>(supervisor, which, 0, 1500);
                  if (r.tag != rt::CallTag::Reply || r.reply.status)
                      ivx::log::say(ivx::log::Warn, "the supervisor did not start %s again\n", which.name);
              }
              ask();
              lock.lock();
              wake_.wait_for(lock, std::chrono::seconds(1), [this] { return stop_ || !wanted_.empty(); });
          }
      }) {}

SupervisorWatch::~SupervisorWatch() {
    {
        const std::lock_guard lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    thread_.join();
}

void SupervisorWatch::start(uint32_t id) {
    {
        const std::lock_guard lock(mutex_);
        wanted_.insert(id);
    }
    wake_.notify_all();
}

}  // namespace ivx
