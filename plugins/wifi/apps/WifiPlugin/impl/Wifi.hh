// What the presenter does with connman 2.0 (net.connman on the system bus): the Wi-Fi's switch, its networks, and one attempt at a time to
// join one. Apache-2.0.
//
// The passphrase: it comes in a Secret, is held for the attempt alone, goes to connman in the answer to its agent's RequestInput for the
// network that is being joined and for no other, and is wiped as soon as that answer is written or the attempt ends. It is in no state,
// answer, log or error text. The agent answers nobody but the owner of net.connman.
#pragma once

#include "impl/Bus.hh"
#include "system/wifi/wifi.pb.h"

#include <cstring>

namespace wifi {

struct Secret {
    char text[sizeof(system_wifi_WifiConnect::passphrase)] = {};
    Secret() = default;
    Secret(const Secret&) = delete;
    Secret& operator=(const Secret&) = delete;
    ~Secret() { wipe(); }
    void set(const char* from) { std::memcpy(text, from, strnlen(from, sizeof text - 1)); }
    bool empty() const { return !text[0]; }
    void wipe() { explicit_bzero(text, sizeof text); }
};

class Wifi {
public:
    using Problem = system_wifi_WifiProblem;
    using State = system_wifi_WifiState;  // without its stamp, which is the node's

    // where: "system", or a bus address. changed: from the bus thread, each time state() became another.
    Wifi(std::string where, std::function<void()> changed);
    ~Wifi();
    void start() { bus_.start(); }
    State state() const;

    // From the node's thread. WIFI_PROBLEM_NONE: taken; what comes of it is in the state.
    Problem power(bool on);
    Problem scan();
    Problem connect(const std::string& network, std::shared_ptr<Secret> secret);
    Problem join(const std::string& name, std::shared_ptr<Secret> secret);
    Problem disconnect(const std::string& network);
    Problem forget(const std::string& network);

private:
    struct Service {
        std::string path, name, state, error, address;
        std::vector<std::string> security;
        uint32_t strength = 0;
        bool known = false, fixed = false;
    };
    struct Attempt {
        uint64_t number = 0;
        std::string path, name, reported;
        std::shared_ptr<Secret> secret;
        bool hidden = false, known = false, asked = false, twice = false, wanted = false, done = false;
        uint64_t timer = 0;
    };

    Problem on_thread(std::function<Problem()> f);
    void connected();
    void lost();
    void appeared(const std::string& owner);
    void refresh_soon();
    void refresh();
    void check();
    void publish();
    void begin(Attempt a, const Service& s);
    void call_connect(uint64_t number);
    void replied(uint64_t number, const std::string& error);
    void decide(uint64_t number, const std::string& error);
    void fail(Problem why, bool disconnect);
    void finish();
    const Service* service(const std::string& path) const;
    const Service* named(const std::string& name) const;
    void tell_service(const std::string& path, const char* method);

    static int request_input(sd_bus_message* m, void* self, sd_bus_error* error);
    static int report_error(sd_bus_message* m, void* self, sd_bus_error* error);
    static int nothing(sd_bus_message* m, void* self, sd_bus_error* error);
    static const sd_bus_vtable Agent[];

    std::function<void()> changed_;
    std::string owner_;  // of net.connman; empty: it is not there
    bool adapter_ = false, powered_ = false, scanning_ = false, refreshing_ = false;
    std::vector<Service> services_;
    std::optional<Attempt> attempt_;
    uint64_t numbers_ = 0;
    Problem problem_ = system_wifi_WifiProblem_WifiProblem_WIFI_PROBLEM_NONE;
    std::string problem_name_, problem_path_;
    mutable std::mutex mutex_;
    State told_{};
    Bus bus_;  // the last: its thread ends before what it calls is gone
};

}  // namespace wifi
