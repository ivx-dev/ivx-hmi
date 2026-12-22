#pragma once

// Which systemd system service a process belongs to, from its control group: how
// AUD knows a caller and the owner of a stream. An unprivileged process cannot
// move itself into another service's group; a name in a message proves nothing.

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

inline std::string unitOfProcess(uint64_t pid) {
    if (!pid) return {};
    std::ifstream file("/proc/" + std::to_string(pid) + "/cgroup");
    std::ostringstream text;
    text << file.rdbuf();
    return unitOf(text.str());
}

}  // namespace ivx::audio
