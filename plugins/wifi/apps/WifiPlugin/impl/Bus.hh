// The presenter's one D-Bus connection (sd-bus) and the thread that serves it, as the phone's plugin has it (ivx-phone-plugin).
// Everything that speaks to connman runs on that thread; the node's handlers ask it through run()/ask(). Apache-2.0.
#pragma once

#include <systemd/sd-bus.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <future>
#include <map>
#include <mutex>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <variant>
#include <vector>

namespace wifi {

// A D-Bus value as the presenter reads it: what the properties of connman are made of.
struct Value {
    std::variant<std::monostate, bool, int64_t, uint64_t, double, std::string, std::vector<std::string>> v;
    bool b(bool d = false) const { return std::holds_alternative<bool>(v) ? std::get<bool>(v) : d; }
    int64_t i(int64_t d = 0) const {
        if (auto p = std::get_if<int64_t>(&v)) return *p;
        if (auto p = std::get_if<uint64_t>(&v)) return int64_t(*p);
        return d;
    }
    std::string s() const { return std::holds_alternative<std::string>(v) ? std::get<std::string>(v) : std::string(); }
    std::vector<std::string> strings() const {
        return std::holds_alternative<std::vector<std::string>>(v) ? std::get<std::vector<std::string>>(v) : std::vector<std::string>();
    }
};
using Props = std::map<std::string, Value>;

// Reads one variant / one a{sv} / one a(oa{sv}) at the message's position. Types not listed in Value are skipped; of an a{sv}
// inside a variant (connman's IPv4) each entry is taken as "KEY.entry".
int read_variant(sd_bus_message* m, Value& out);
int read_props(sd_bus_message* m, Props& out);
int read_objects(sd_bus_message* m, std::vector<std::pair<std::string, Props>>& out);

// A reply, as a callback sees it: an error name (empty when it went well) and the message to read.
struct Reply {
    sd_bus_message* m = nullptr;
    std::string error, message;
    bool ok() const { return error.empty(); }
};

class Bus {
public:
    using Fn = std::function<void()>;

    // where: "system", or a bus address (a test's private bus). The thread starts at once and keeps trying to connect
    // (the bus may not be up yet: Godwit's retry, kept). on_connect runs on the thread at each connection, on_lost when
    // a connection went away (everything learnt over it is stale).
    Bus(std::string where, Fn on_connect, Fn on_lost);
    // The bus thread starts here, once the owner is ready for its callbacks.
    void start();
    ~Bus();
    Bus(const Bus&) = delete;
    Bus& operator=(const Bus&) = delete;

    // From any thread: f runs on the bus thread.
    void run(Fn f);
    // From any thread but the bus's: f's result, or nothing after ms.
    template <class T> std::optional<T> ask(std::function<T()> f, int ms) {
        auto p = std::make_shared<std::promise<T>>();
        auto fut = p->get_future();
        run([p, f] { p->set_value(f()); });
        if (fut.wait_for(std::chrono::milliseconds(ms)) != std::future_status::ready) return std::nullopt;
        return fut.get();
    }

    // On the bus thread only. ------------------------------------------------------------------------------------
    sd_bus* raw() const { return bus_; }
    bool connected() const { return bus_ != nullptr; }
    // A timer: f after ms. Returns an id for cancel().
    uint64_t after(int ms, Fn f);
    void cancel(uint64_t id);
    // A method call; done gets the reply (or the error). append fills the arguments. timeout_ms 0: sd-bus's default.
    void call(const std::string& dest, const std::string& path, const std::string& iface, const std::string& member,
              std::function<int(sd_bus_message*)> append, std::function<void(const Reply&)> done, uint64_t timeout_ms = 0);
    // A signal match on the given sender's interface and member (path empty: any). Kept for the connection's life.
    void on_signal(const std::string& sender, const std::string& iface, const std::string& member,
                   std::function<void(sd_bus_message*)> f);
    // An object of ours (connman's agent): its vtable stays valid as long as the Bus.
    void add_object(const std::string& path, const std::string& iface, const sd_bus_vtable* vtable, void* data);

private:
    void loop();
    bool connect_once();
    void drop();

    std::string where_;
    Fn on_connect_, on_lost_;
    sd_bus* bus_ = nullptr;
    int wake_ = -1;
    std::atomic<bool> stop_{false};
    std::mutex mu_;
    std::vector<Fn> queue_;
    struct Timer { std::chrono::steady_clock::time_point at; Fn f; };
    std::map<uint64_t, Timer> timers_;
    uint64_t next_timer_ = 1;
    std::vector<sd_bus_slot*> slots_;
    struct Obj { std::string path, iface; const sd_bus_vtable* vtable; void* data; };
    std::vector<Obj> objects_;
    std::thread thread_;
};

}  // namespace wifi
