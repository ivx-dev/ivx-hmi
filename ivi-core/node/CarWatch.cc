#include "CarWatch.h"

#include "NodeRef.hh"
#include "system/services/sm/sm.pb.h"

#include <chrono>

THEIA_DECLARE_REMOTE_CODEC(system_services_sm_SmEmpty)
THEIA_DECLARE_REMOTE_CODEC(system_services_sm_SmStateMsg)

namespace ivx {
namespace {

namespace rt = ::theia::runtime;

struct StateManagement { static constexpr const char* kNodeName = "sm_daemon"; };

CarState ask() {
    rt::RemoteRef<StateManagement, 0x8001000Du, 0u> sm;  // Theia's system/services/sm
    if (!sm.connect(300)) return CarState::Unknown;
    const auto r = rt::call<system_services_sm_SmStateMsg>(sm, system_services_sm_SmEmpty{}, 0, 700);
    if (r.tag != rt::CallTag::Reply) return CarState::Unknown;
    switch (r.reply.state) {
    case system_services_sm_SmState_SmState_PARKED: return CarState::Parked;
    case system_services_sm_SmState_SmState_READY: return CarState::Ready;
    case system_services_sm_SmState_SmState_DRIVING: return CarState::Driving;
    default: return CarState::Unknown;
    }
}

}  // namespace

CarWatch::CarWatch(std::function<void(CarState)> changed)
    : thread_([this, changed = std::move(changed)] {
          auto last = CarState::Unknown;
          std::unique_lock lock(mutex_);
          while (!stop_) {
              lock.unlock();
              if (const auto now = ask(); now != last) changed(last = now);
              lock.lock();
              wake_.wait_for(lock, std::chrono::milliseconds(500), [this] { return stop_; });
          }
      }) {}

CarWatch::~CarWatch() {
    {
        const std::lock_guard lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    thread_.join();
}

}  // namespace ivx
