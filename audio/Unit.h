#pragma once

// Which systemd system service a process belongs to, from its control group: how
// AUD knows a caller and the owner of a stream. An unprivileged process cannot
// move itself into another service's group; a name in a message proves nothing.

#include <pwd.h>

#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>

namespace ivx::audio {

// The unit of a /proc/PID/cgroup text (cgroup v2), or empty: the outermost service
// under system.slice. Below it a service may make groups of its own, with any name.
inline std::string unitOf(const std::string& cgroup) {
    std::istringstream lines(cgroup);
    for (std::string line; std::getline(lines, line);) {
        if (line.rfind("0::/system.slice/", 0) != 0) continue;
        std::istringstream path(line.substr(4));
        for (std::string part; std::getline(path, part, '/');) {
            const auto ends = [&part](const std::string& suffix) {
                return part.size() > suffix.size() && part.compare(part.size() - suffix.size(), suffix.size(), suffix) == 0;
            };
            if (ends(".service")) return part;
            if (!ends(".slice")) return {};
        }
    }
    return {};
}

// Whose a process is that has this /proc/PID/cgroup text and runs as this user (its name): the unit; or, for a child of Theia's
// supervisor, "user:NAME" (ivx-docs, IVX-PLT-SUP §5b). The groups below the supervisor prove nothing, for they are its own user's, and a
// process of that user can move itself from one into another. A child of a user of its own cannot become another user.
inline std::string ownerOf(const std::string& cgroup, const std::string& user) {
    const auto unit = unitOf(cgroup);
    if (unit != "theia-supervisor.service") return unit;
    return user.empty() || user == "root" || user == "theia" ? std::string() : "user:" + user;
}

constexpr uint32_t Nobody = UINT32_MAX;  // no user is known

inline std::string userName(uint32_t uid) {
    if (uid == Nobody) return {};
    passwd entry{}, *found = nullptr;
    char room[4096];
    return ::getpwuid_r(uid, &entry, room, sizeof room, &found) == 0 && found ? found->pw_name : std::string();
}

// uid: as the kernel says it of the process's socket, never as the process does.
inline std::string ownerOfProcess(uint64_t pid, uint32_t uid) {
    if (!pid) return {};
    std::ifstream file("/proc/" + std::to_string(pid) + "/cgroup");
    std::ostringstream text;
    text << file.rdbuf();
    return ownerOf(text.str(), userName(uid));
}

}  // namespace ivx::audio
