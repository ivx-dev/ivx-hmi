// Apache-2.0. See Bus.hh.
#include "impl/Bus.hh"

#include <poll.h>
#include <sys/eventfd.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>

namespace wifi {

int read_variant(sd_bus_message* m, Value& out) {
    char type = 0;
    const char* contents = nullptr;
    int r = sd_bus_message_peek_type(m, &type, &contents);
    if (r <= 0) return r;
    if (type != SD_BUS_TYPE_VARIANT) return sd_bus_message_skip(m, nullptr);
    r = sd_bus_message_enter_container(m, SD_BUS_TYPE_VARIANT, contents);
    if (r < 0) return r;
    switch (contents[0]) {
        case 'b': { int x = 0; r = sd_bus_message_read_basic(m, 'b', &x); out.v = bool(x); break; }
        case 'y': { uint8_t x = 0; r = sd_bus_message_read_basic(m, 'y', &x); out.v = int64_t(x); break; }
        case 'n': { int16_t x = 0; r = sd_bus_message_read_basic(m, 'n', &x); out.v = int64_t(x); break; }
        case 'q': { uint16_t x = 0; r = sd_bus_message_read_basic(m, 'q', &x); out.v = int64_t(x); break; }
        case 'i': { int32_t x = 0; r = sd_bus_message_read_basic(m, 'i', &x); out.v = int64_t(x); break; }
        case 'u': { uint32_t x = 0; r = sd_bus_message_read_basic(m, 'u', &x); out.v = int64_t(x); break; }
        case 'x': { int64_t x = 0; r = sd_bus_message_read_basic(m, 'x', &x); out.v = x; break; }
        case 't': { uint64_t x = 0; r = sd_bus_message_read_basic(m, 't', &x); out.v = x; break; }
        case 'd': { double x = 0; r = sd_bus_message_read_basic(m, 'd', &x); out.v = x; break; }
        case 's': case 'o': case 'g': {
            const char* x = nullptr;
            r = sd_bus_message_read_basic(m, contents[0], &x);
            out.v = std::string(x ? x : "");
            break;
        }
        default:
            if (!std::strcmp(contents, "as") || !std::strcmp(contents, "ao")) {
                std::vector<std::string> list;
                r = sd_bus_message_enter_container(m, 'a', contents + 1);
                if (r < 0) return r;
                const char* x = nullptr;
                while ((r = sd_bus_message_read_basic(m, contents[1], &x)) > 0) list.emplace_back(x);
                if (r < 0) return r;
                r = sd_bus_message_exit_container(m);
                out.v = std::move(list);
            } else {
                r = sd_bus_message_skip(m, contents);
            }
    }
    if (r < 0) return r;
    return sd_bus_message_exit_container(m);
}

int read_props(sd_bus_message* m, Props& out) {
    int r = sd_bus_message_enter_container(m, 'a', "{sv}");
    if (r < 0) return r;
    while ((r = sd_bus_message_enter_container(m, 'e', "sv")) > 0) {
        const char* key = nullptr;
        r = sd_bus_message_read_basic(m, 's', &key);
        if (r < 0) return r;
        char type = 0;
        const char* contents = nullptr;
        if (sd_bus_message_peek_type(m, &type, &contents) > 0 && type == SD_BUS_TYPE_VARIANT && !std::strcmp(contents, "a{sv}")) {
            Props inner;
            if ((r = sd_bus_message_enter_container(m, 'v', "a{sv}")) < 0 || (r = read_props(m, inner)) < 0 ||
                (r = sd_bus_message_exit_container(m)) < 0 || (r = sd_bus_message_exit_container(m)) < 0)
                return r;
            for (auto& [name, value] : inner) out[std::string(key) + "." + name] = std::move(value);
            continue;
        }
        Value v;
        r = read_variant(m, v);
        if (r < 0) return r;
        out[key] = std::move(v);
        r = sd_bus_message_exit_container(m);
        if (r < 0) return r;
    }
    if (r < 0) return r;
    return sd_bus_message_exit_container(m);
}

int read_objects(sd_bus_message* m, std::vector<std::pair<std::string, Props>>& out) {
    int r = sd_bus_message_enter_container(m, 'a', "(oa{sv})");
    if (r < 0) return r;
    while ((r = sd_bus_message_enter_container(m, 'r', "oa{sv}")) > 0) {
        const char* path = nullptr;
        r = sd_bus_message_read_basic(m, 'o', &path);
        if (r < 0) return r;
        Props p;
        r = read_props(m, p);
        if (r < 0) return r;
        out.emplace_back(path, std::move(p));
        r = sd_bus_message_exit_container(m);
        if (r < 0) return r;
    }
    if (r < 0) return r;
    return sd_bus_message_exit_container(m);
}

Bus::Bus(std::string where, Fn on_connect, Fn on_lost)
    : where_(std::move(where)), on_connect_(std::move(on_connect)), on_lost_(std::move(on_lost)) {
    wake_ = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
}

void Bus::start() {
    if (!thread_.joinable()) thread_ = std::thread([this] { loop(); });
}

Bus::~Bus() {
    stop_ = true;
    const uint64_t one = 1;
    if (write(wake_, &one, sizeof one) < 0) {}
    if (thread_.joinable()) thread_.join();
    close(wake_);
}

void Bus::run(Fn f) {
    {
        std::lock_guard<std::mutex> lk(mu_);
        queue_.push_back(std::move(f));
    }
    const uint64_t one = 1;
    if (write(wake_, &one, sizeof one) < 0) {}
}

uint64_t Bus::after(int ms, Fn f) {
    const uint64_t id = next_timer_++;
    timers_[id] = Timer{std::chrono::steady_clock::now() + std::chrono::milliseconds(ms), std::move(f)};
    return id;
}

void Bus::cancel(uint64_t id) { timers_.erase(id); }

bool Bus::connect_once() {
    sd_bus* b = nullptr;
    int r;
    if (where_ == "system") {
        r = sd_bus_open_system(&b);
    } else {
        r = sd_bus_new(&b);
        if (r >= 0) r = sd_bus_set_address(b, where_.c_str());
        if (r >= 0) r = sd_bus_set_bus_client(b, 1);
        if (r >= 0) r = sd_bus_start(b);
    }
    if (r < 0) {
        if (b) sd_bus_unref(b);
        return false;
    }
    bus_ = b;
    for (const auto& o : objects_) {
        sd_bus_slot* s = nullptr;
        if (sd_bus_add_object_vtable(bus_, &s, o.path.c_str(), o.iface.c_str(), o.vtable, o.data) >= 0) slots_.push_back(s);
    }
    if (on_connect_) on_connect_();
    return true;
}

void Bus::drop() {
    for (auto* s : slots_) sd_bus_slot_unref(s);
    slots_.clear();
    if (bus_) {
        sd_bus_flush_close_unref(bus_);
        bus_ = nullptr;
    }
}

void Bus::loop() {
    auto retry = std::chrono::steady_clock::now();
    while (!stop_) {
        if (!bus_ && std::chrono::steady_clock::now() >= retry) {
            if (!connect_once()) retry = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
        }
        // What was asked of us, then the bus's own work, then the timers that are due.
        std::vector<Fn> jobs;
        {
            std::lock_guard<std::mutex> lk(mu_);
            jobs.swap(queue_);
        }
        for (auto& j : jobs) j();
        if (bus_) {
            int r;
            while ((r = sd_bus_process(bus_, nullptr)) > 0) {}
            if (r < 0) {
                drop();       // the bus went away: everything of it is gone, and it is tried again
                if (on_lost_) on_lost_();
                retry = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
                continue;
            }
        }
        const auto now = std::chrono::steady_clock::now();
        std::vector<uint64_t> due;
        for (const auto& [id, t] : timers_) if (t.at <= now) due.push_back(id);
        for (auto id : due) {
            auto it = timers_.find(id);
            if (it == timers_.end()) continue;
            Fn f = std::move(it->second.f);
            timers_.erase(it);
            f();
        }
        if (bus_) while (sd_bus_process(bus_, nullptr) > 0) {}
        {
            std::lock_guard<std::mutex> lk(mu_);
            if (!queue_.empty()) continue;
        }
        // Sleep until the bus, a job or the next timer.
        int wait = 1000;
        for (const auto& [id, t] : timers_) {
            const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(t.at - std::chrono::steady_clock::now()).count();
            wait = std::min<int>(wait, std::max<int64_t>(0, ms));
        }
        if (!bus_) wait = std::min<int>(wait, 500);
        pollfd fds[2] = {{wake_, POLLIN, 0}, {-1, 0, 0}};
        nfds_t n = 1;
        if (bus_) {
            fds[1].fd = sd_bus_get_fd(bus_);
            fds[1].events = short(sd_bus_get_events(bus_));
            uint64_t usec = 0;
            if (sd_bus_get_timeout(bus_, &usec) >= 0 && usec != UINT64_MAX) {
                timespec ts{};
                clock_gettime(CLOCK_MONOTONIC, &ts);
                const uint64_t nowu = uint64_t(ts.tv_sec) * 1000000 + uint64_t(ts.tv_nsec) / 1000;
                wait = std::min<int>(wait, usec <= nowu ? 0 : int((usec - nowu + 999) / 1000));
            }
            n = 2;
        }
        poll(fds, n, wait);
        uint64_t drain = 0;
        if (read(wake_, &drain, sizeof drain) < 0) {}
    }
    drop();
}

namespace {
struct Pending { std::function<void(const Reply&)> done; };

int replied(sd_bus_message* m, void* data, sd_bus_error*) {
    std::unique_ptr<Pending> p(static_cast<Pending*>(data));
    Reply r;
    r.m = m;
    if (const sd_bus_error* e = sd_bus_message_get_error(m)) {
        r.error = e->name ? e->name : "unknown";
        r.message = e->message ? e->message : "";
    }
    if (p->done) p->done(r);
    return 0;
}

int signalled(sd_bus_message* m, void* data, sd_bus_error*) {
    (*static_cast<std::function<void(sd_bus_message*)>*>(data))(m);
    return 0;
}
}  // namespace

void Bus::call(const std::string& dest, const std::string& path, const std::string& iface, const std::string& member,
               std::function<int(sd_bus_message*)> append, std::function<void(const Reply&)> done, uint64_t timeout_ms) {
    auto fail = [&](const char* why) { if (done) { Reply r; r.error = "org.ivx.wifi.Error.NoBus"; r.message = why; done(r); } };
    if (!bus_) return fail("no bus");
    sd_bus_message* m = nullptr;
    int r = sd_bus_message_new_method_call(bus_, &m, dest.c_str(), path.c_str(), iface.c_str(), member.c_str());
    if (r >= 0 && append) r = append(m);
    if (r < 0) {
        if (m) sd_bus_message_unref(m);
        return fail(std::strerror(-r));
    }
    auto* p = new Pending{std::move(done)};
    r = sd_bus_call_async(bus_, nullptr, m, replied, p, timeout_ms * 1000);
    sd_bus_message_unref(m);
    if (r < 0) {
        std::unique_ptr<Pending> owned(p);
        Reply e;
        e.error = "org.ivx.wifi.Error.NoBus";
        e.message = std::strerror(-r);
        if (owned->done) owned->done(e);
    }
}

void Bus::on_signal(const std::string& sender, const std::string& iface, const std::string& member,
                    std::function<void(sd_bus_message*)> f) {
    if (!bus_) return;
    auto* held = new std::function<void(sd_bus_message*)>(std::move(f));
    sd_bus_slot* s = nullptr;
    // Asynchronous: the bus driver's answer to AddMatch is not waited for on this thread, which serves the node's asks. A
    // synchronous match held the thread for seconds on a bus that answers late (ivx-hmi's empty system bus): every ask
    // behind it timed out. A match the driver refuses is said once, on stderr.
    const auto installed = [](sd_bus_message* m, void*, sd_bus_error*) -> int {
        if (sd_bus_message_is_method_error(m, nullptr))
            std::fprintf(stderr, "wifi: a signal match was refused: %s\n", sd_bus_message_get_error(m)->name);
        return 0;
    };
    if (sd_bus_match_signal_async(bus_, &s, sender.empty() ? nullptr : sender.c_str(), nullptr, iface.c_str(), member.c_str(),
                                  signalled, installed, held) < 0) {
        delete held;
        return;
    }
    sd_bus_slot_set_destroy_callback(s, [](void* d) { delete static_cast<std::function<void(sd_bus_message*)>*>(d); });
    slots_.push_back(s);
}

void Bus::add_object(const std::string& path, const std::string& iface, const sd_bus_vtable* vtable, void* data) {
    objects_.push_back(Obj{path, iface, vtable, data});
    if (!bus_) return;
    sd_bus_slot* s = nullptr;
    if (sd_bus_add_object_vtable(bus_, &s, path.c_str(), iface.c_str(), vtable, data) >= 0) slots_.push_back(s);
}

}  // namespace wifi
