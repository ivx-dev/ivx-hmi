#pragma once

#include "Attach.h"
#include "lib/navigation_codecs.hh"

#include <chrono>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace system_navigation {

using Clock = std::chrono::steady_clock;

struct Point { double latitude = 0, longitude = 0; };

// A route of the stand-in router: its points, and its manoeuvres by their distance from the start.
struct Route {
    uint32_t number = 0;
    std::string destination;
    std::vector<Point> points;
    std::vector<system_navigation_NavManoeuvre> manoeuvres;
    uint32_t metres = 0;
};

struct Waiting {  // a prompt that waits for the focus
    system_navigation_NavPrompt prompt;
    Clock::time_point until;
};

struct NavigationPluginState {
    std::string start;
    uint64_t revision = 1;
    // The position, as its stand-in gave it.
    bool fixed = false;
    Point at;
    Clock::time_point fixUntil;
    // Search.
    uint32_t query = 0;
    std::string searched;
    bool found = false;
    std::vector<system_navigation_NavPlace> results;
    // A preview, and what is guided.
    uint32_t routes = 0;
    Route preview, route;
    bool guiding = false, arrived = false;
    uint32_t routeRevision = 0, travelled = 0;
    std::vector<Waiting> prompts;
    std::set<std::pair<uint32_t, uint32_t>> prompted;  // route revision, manoeuvre
    // A remote display.
    bool remote = false;
    Clock::time_point remoteUntil;
    std::unique_ptr<ivx::plugin::Attach> attach;
};

}  // namespace system_navigation
