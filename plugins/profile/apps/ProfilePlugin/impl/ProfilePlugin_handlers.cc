// The active profile (IVX-INF 4.6, IVX-SEC 4.1; ivx manifests/profile.art): the account's at every start; a switch only
// from the epoch the caller saw, kept before it is told. Nothing here reads a seat or a turn (IVX-SEC :79).
#include "lib/ProfilePlugin.hh"

#include "ProfileSettings.h"
#include "Settings.h"
#include "lib/ivx_plugin_codecs.hh"

#include <sys/stat.h>

#include <charconv>
#include <cstring>
#include <string_view>
#include <vector>

namespace system_profile {
namespace {

namespace rt = ::theia::runtime;
using namespace system_ivx_plugin;

constexpr const char* Name = "profile";
constexpr const char* Account = "default";  // the logged account's: one account in the car (README.md)

template <size_t N> void put(char (&to)[N], std::string_view from) { to[from.copy(to, N - 1)] = '\0'; }
template <size_t N> std::string text(const char (&v)[N]) { return std::string(v, ::strnlen(v, N)); }

ActiveProfile active(const ProfilePluginState& s) {
    ActiveProfile m{};
    put(m.profile, s.profile);
    m.epoch = s.epoch;
    return m;
}

ProfileAnswer answer(PluginReason reason, const ProfilePluginState& s) {
    ProfileAnswer m{};
    m.reason = reason;
    m.has_active = true;
    m.active = active(s);
    return m;
}

uint64_t keptEpoch() {
    std::vector<std::string> said;
    const auto stored = ivx::plugin::SettingsFile(Name).read(said);
    for (const auto& line : said) rt::process_logger().warn(line);
    uint64_t epoch = 0;
    if (const auto it = stored.find("epoch"); it != stored.end())
        std::from_chars(it->second.data(), it->second.data() + it->second.size(), epoch);
    return epoch;
}

// Whole or not at all, also when the power goes: an epoch is never told before it is kept.
bool keep(uint64_t epoch) {
    ::mkdir(ivx::plugin::folder(ivx::plugin::Folder::State, Name).c_str(), 0700);
    return ivx::plugin::SettingsFile(Name).write("epoch=" + std::to_string(epoch) + "\n");
}

}  // namespace

void ProfilePlugin::init(ProfilePluginState& s) {
    s.start = ivx::plugin::newStart();
    s.profile = Account;
    s.epoch = keptEpoch() + 1;
    if (!keep(s.epoch)) rt::process_logger().error("the epoch was not kept: no switch is taken until it can be");
    pg_watch<ActiveProfile>([this] { rt::post_info(*this, "listeners"); });
    s.attach = std::make_unique<ivx::plugin::Attach>(ivx::plugin::Peer::Core, ivx::plugin::Identity{tipc_instance(), Name, s.start, "0.1.0", ""});
}

void ProfilePlugin::handle_info(const char* info, ProfilePluginState& s) {
    if (std::string_view(info) == "listeners") broadcast_events_active_profile(active(s));
}

ActiveProfile ProfilePlugin::handle_call(const ProfileNow&, ProfilePluginState& s) { return active(s); }

ProfileAnswer ProfilePlugin::handle_call(const ProfileSwitch& m, ProfilePluginState& s) {
    const std::string name = text(m.profile);
    if (!ivx::plugin::profileName(name)) return answer(PLUGIN_INVALID, s);
    if (m.expected_epoch != s.epoch) return answer(PLUGIN_REFUSED, s);
    if (name == s.profile) return answer(PLUGIN_OK, s);
    if (!keep(s.epoch + 1)) {
        rt::process_logger().error("a switch refused: its epoch could not be kept");
        return answer(PLUGIN_REFUSED, s);
    }
    ++s.epoch;
    s.profile = name;
    rt::process_logger().info("the active profile is " + name + ", epoch " + std::to_string(s.epoch));
    broadcast_events_active_profile(active(s));
    return answer(PLUGIN_OK, s);
}

}  // namespace system_profile
