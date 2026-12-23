#include "module.h"

#include "json.h"

#include <wasm_export.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <ctime>
#include <deque>
#include <mutex>
#include <poll.h>
#include <pthread.h>
#include <sys/eventfd.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>

namespace {
constexpr size_t kLine = 64 * 1024, kQueue = 64, kSockets = 4;
constexpr size_t kStack = 512 * 1024;
using Clock = std::chrono::steady_clock;

struct Event { int kind; std::string text; };  // 1 open, 2 a line, 3 closed

// One service's stream, line by line, on a thread of its own.
class Lines {
public:
    explicit Lines(std::string path) : wake(eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK)), thread([this, path] { run(path); }) {}
    ~Lines() {
        { std::lock_guard l(mutex); closing = true; }
        room.notify_all();
        eventfd_write(wake, 1);
        thread.join();
        ::close(wake);
    }
    int send(std::string_view line) {
        std::lock_guard l(mutex);
        if (closed) return -1;
        if (line.size() > kLine || line.find('\n') != line.npos || out.size() >= kQueue) return -2;
        out.emplace_back(std::string(line) + '\n');
        eventfd_write(wake, 1);
        return int(line.size());
    }
    // Waits until `until` or `stop`. False: nothing came.
    bool take(Event* event, Clock::time_point until, const std::atomic<bool>& stop) {
        std::unique_lock l(mutex);
        if (!came.wait_until(l, until, [&] { return !in.empty() || stop; }) || in.empty()) return false;
        *event = std::move(in.front());
        in.pop_front();
        room.notify_all();
        return true;
    }
    void nudge() { std::lock_guard l(mutex); came.notify_all(); }

private:
    void put(int kind, std::string text) {
        std::unique_lock l(mutex);
        room.wait(l, [&] { return in.size() < kQueue || closing; });
        if (kind == 3) closed = true;
        in.push_back({kind, std::move(text)});
        came.notify_all();
    }
    void run(const std::string& path) {
        const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        sockaddr_un a{};
        a.sun_family = AF_UNIX;
        if (fd < 0 || path.size() >= sizeof a.sun_path) { put(3, "not reached"); if (fd >= 0) ::close(fd); return; }
        std::memcpy(a.sun_path, path.data(), path.size());
        if (connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) { put(3, "not reached"); ::close(fd); return; }
        put(1, "");
        std::string have;
        const char* why = nullptr;
        while (!why) {
            std::string send;
            bool last;
            {
                std::lock_guard l(mutex);
                for (auto& s : out) send += s;
                out.clear();
                last = closing;
            }
            for (size_t n = 0; n < send.size();) {
                const ssize_t k = ::send(fd, send.data() + n, send.size() - n, MSG_NOSIGNAL);
                if (k < 0 && errno == EINTR) continue;
                if (k <= 0) { why = "the service ended the connection"; break; }
                n += size_t(k);
            }
            if (last || why) break;
            pollfd p[2] = {{fd, POLLIN, 0}, {wake, POLLIN, 0}};
            if (poll(p, 2, -1) < 0 && errno != EINTR) break;
            eventfd_t n;
            if (p[1].revents) eventfd_read(wake, &n);
            if (!p[0].revents) continue;
            char b[4096];
            const ssize_t k = read(fd, b, sizeof b);
            if (k < 0 && errno == EINTR) continue;
            if (k <= 0) { why = "the service ended the connection"; break; }
            have.append(b, size_t(k));
            for (size_t end; (end = have.find('\n')) != have.npos; have.erase(0, end + 1)) put(2, have.substr(0, end));
            if (have.size() > kLine) why = "a line over 64 KiB";
        }
        ::close(fd);
        put(3, why ? why : "closed");
    }

    std::mutex mutex;
    std::condition_variable came, room;
    std::deque<Event> in;
    std::deque<std::string> out;
    bool closed = false, closing = false;
    int wake;
    std::thread thread;
};

std::string localTime(int64_t ms) {
    const time_t t = time_t(ms / 1000);
    tm local{};
    localtime_r(&t, &local);
    char b[64];
    const size_t n = std::strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%S%z", &local);  // +0200
    std::string s(b, n);
    s.insert(s.size() - 2, ":");
    char link[256];
    const ssize_t k = readlink("/etc/localtime", link, sizeof link);
    const std::string_view to(link, k > 0 ? size_t(k) : 0);
    const size_t at = to.find("zoneinfo/");
    return s + ' ' + (at == to.npos ? std::string() : std::string(to.substr(at + 9)));
}

struct Import { const char *module, *name, *signature; };
constexpr Import kImports[] = {
    {"wasi_snapshot_preview1", "fd_write", "(iiii)i"}, {"wasi_snapshot_preview1", "clock_time_get", "(iIi)i"},
    {"wasi_snapshot_preview1", "fd_prestat_get", "(ii)i"}, {"wasi_snapshot_preview1", "fd_prestat_dir_name", "(iii)i"},
    {"wasi_snapshot_preview1", "environ_sizes_get", "(ii)i"}, {"wasi_snapshot_preview1", "environ_get", "(ii)i"},
    {"wasi_snapshot_preview1", "random_get", "(ii)i"}, {"wasi_snapshot_preview1", "proc_exit", "(i)"},
    {"nina", "log", "(ii)"}, {"nina", "clock", "(ii)i"}, {"nina", "json", "(iiiiii)i"}, {"nina", "tell", "(iiiiii)i"},
    {"nina", "audio", "(iiiiii)i"}, {"nina", "sock_open", "(iiii)i"}, {"nina", "sock_send", "(iii)i"},
    {"nina", "sock_recv", "(iiii)I"}, {"nina", "sock_close", "(i)i"}};
constexpr size_t kCount = sizeof kImports / sizeof *kImports;
}

struct Module::Inside {
    ModuleConfig config;
    // the module, only touched on its thread
    std::vector<uint8_t> bytes;  // the loader writes into them
    wasm_module_t module = nullptr;
    wasm_exec_env_t env = nullptr;
    std::map<uint32_t, std::unique_ptr<Lines>> sockets;
    uint32_t nextSocket = 1;
    std::atomic<unsigned> pages{0};
    std::atomic<bool> stop{false};
    std::mutex instanceMutex;  // stop() from outside against its end
    wasm_module_inst_t instance = nullptr;

    // one call at a time, on a thread whose stack is as small as the interpreter needs
    std::mutex callers;
    std::mutex mutex;
    std::condition_variable changed;
    std::function<ModuleAnswer()> job;
    ModuleAnswer answer;
    bool busy = false, ending = false;
    pthread_t thread{};

    // ---- memory
    uint8_t* memory(size_t* size) {
        auto* m = wasm_runtime_get_default_memory(instance);
        *size = size_t(wasm_memory_get_cur_page_count(m)) * 65536;
        return static_cast<uint8_t*>(wasm_memory_get_base_address(m));
    }
    bool in(uint32_t at, uint32_t n, std::string_view* out) {
        size_t size;
        const auto* m = memory(&size);
        if (uint64_t(at) + n > size) return false;
        *out = {reinterpret_cast<const char*>(m) + at, n};
        return true;
    }
    bool put(uint32_t at, const void* from, size_t n) {
        size_t size;
        auto* m = memory(&size);
        if (uint64_t(at) + n > size) return false;
        if (n) std::memcpy(m + at, from, n);
        return true;
    }
    int32_t fail(uint32_t at, uint32_t cap, std::string_view why) {
        why = why.substr(0, cap);
        return why.empty() || !put(at, why.data(), why.size()) ? -1 : -int32_t(why.size());
    }
    int32_t give(uint32_t at, uint32_t cap, std::string_view text) {
        if (text.size() > cap) return fail(at, cap, "needs " + std::to_string(text.size()) + " bytes");
        return put(at, text.data(), text.size()) ? int32_t(text.size()) : -1;
    }

    // ---- the imports
    uint64_t import(size_t which, const uint64_t* a) {
        const auto u = [&](int k) { return uint32_t(a[k]); };
        const auto r = [](int32_t v) { return uint64_t(uint32_t(v)); };
        std::string_view x, y;
        switch (which) {
        case 0: {  // fd_write
            if (u(0) != 1 && u(0) != 2) return 8;
            uint32_t total = 0;
            std::string text;
            for (uint32_t k = 0; k < u(2); ++k) {
                uint32_t v[2];
                if (!in(u(1) + 8 * k, 8, &x)) return 21;
                std::memcpy(v, x.data(), 8);
                if (!in(v[0], v[1], &x)) return 21;
                text.append(x.substr(0, 4096 - std::min<size_t>(4096, text.size())));
                total += v[1];
            }
            config.log(text);
            return put(u(3), &total, 4) ? 0 : 21;
        }
        case 1: {  // clock_time_get
            if (u(0) > 1) return 28;
            timespec t;
            clock_gettime(u(0) == 0 ? CLOCK_REALTIME : CLOCK_MONOTONIC, &t);
            const uint64_t ns = uint64_t(t.tv_sec) * 1000000000 + uint64_t(t.tv_nsec);
            return put(u(2), &ns, 8) ? 0 : 21;
        }
        case 2: case 3: return 8;
        case 4: { const uint32_t none = 0; return put(u(0), &none, 4) && put(u(1), &none, 4) ? 0 : 21; }
        case 5: return 0;
        case 6: {  // random_get
            if (!in(u(0), u(1), &x)) return 21;
            auto* to = const_cast<char*>(x.data());
            for (size_t n = 0; n < x.size();) { const ssize_t k = getrandom(to + n, x.size() - n, 0); if (k < 0) return 29; n += size_t(k); }
            return 0;
        }
        case 7: wasm_runtime_set_exception(instance, "proc_exit"); return 0;
        case 8: if (in(u(0), u(1), &x)) config.log(x); return 0;
        case 9: return r(give(u(0), u(1), localTime(config.now_ms())));
        case 10: {  // json
            if (!in(u(0), u(1), &x) || !in(u(2), u(3), &y)) return r(fail(u(4), u(5), "outside the memory"));
            if (y == "#" || (y.size() > 1 && y.substr(y.size() - 2) == ".#")) {
                const auto n = json::count(x, y.substr(0, y.size() - std::min<size_t>(2, y.size())));
                return r(n ? give(u(4), u(5), std::to_string(*n)) : fail(u(4), u(5), "json: nothing to count there"));
            }
            const auto v = json::at(x, y);
            if (!v) return r(fail(u(4), u(5), "json: no such path"));
            return r(give(u(4), u(5), v->kind == json::Kind::String ? *json::unquoted(*v) : std::string(v->text)));
        }
        case 11:
            if (!in(u(0), u(1), &x) || !in(u(2), u(3), &y)) return r(fail(u(4), u(5), "outside the memory"));
            config.tell(x, y);
            return 0;
        case 12: {  // audio
            if (!in(u(0), u(1), &x) || !in(u(2), u(3), &y)) return r(fail(u(4), u(5), "outside the memory"));
            if (x != "focus" && x != "release" && x != "intent" && x != "state") return r(fail(u(4), u(5), "audio: no op " + std::string(x)));
            if (x == "intent" && y != "playing" && y != "paused" && y != "stopped" && y != "source_changed") return r(fail(u(4), u(5), "audio: no intent " + std::string(y)));
            if (!config.audio) return r(fail(u(4), u(5), "audio: no audio service here"));
            std::string text;
            return r(config.audio(x, y, &text) ? give(u(4), u(5), text) : fail(u(4), u(5), text));
        }
        case 13: {  // sock_open
            if (!in(u(0), u(1), &x)) return r(fail(u(2), u(3), "outside the memory"));
            constexpr std::string_view scheme = "service://", rest = "\n\nFrame: line\nPull: yes\n";
            const size_t end = x.find('\n');
            if (x.substr(0, scheme.size()) != scheme || end == x.npos || x.substr(end) != rest)
                return r(fail(u(2), u(3), "a socket here is service://NAME with Frame: line and Pull: yes"));
            const auto s = config.services.find(std::string(x.substr(scheme.size(), end - scheme.size())));
            if (s == config.services.end()) return r(fail(u(2), u(3), "no such service here"));
            if (sockets.size() >= kSockets) return r(fail(u(2), u(3), "no more than 4 sockets"));
            sockets[nextSocket] = std::make_unique<Lines>(s->second);
            return nextSocket++;
        }
        case 14: {  // sock_send
            const auto s = sockets.find(u(0));
            if (s == sockets.end() || !in(u(1), u(2), &x)) return r(-1);
            const int n = s->second->send(x);
            if (n == -2) config.log("a line refused: it is too long, has a newline, or too many wait");
            return r(n);
        }
        case 15: {  // sock_recv
            const auto bad = [&](std::string_view why) { return uint64_t(int64_t(fail(u(2), u(3), why))); };
            const auto s = sockets.find(u(0));
            if (s == sockets.end()) return bad("no such socket");
            Event e;
            if (!s->second->take(&e, Clock::now() + std::chrono::milliseconds(std::min(u(1), 60000u)), stop)) return bad("timeout");
            if (e.kind == 3) sockets.erase(s);
            if (e.text.size() > u(3)) return bad("needs " + std::to_string(e.text.size()) + " bytes");
            if (!put(u(2), e.text.data(), e.text.size())) return bad("outside the memory");
            return uint64_t(e.kind) << 32 | uint32_t(e.text.size());
        }
        case 16: sockets.erase(u(0)); return 0;
        }
        return 0;
    }
    template <size_t I> static void native(wasm_exec_env_t env, uint64_t* a) {
        auto* self = static_cast<Inside*>(wasm_runtime_get_custom_data(wasm_runtime_get_module_inst(env)));
        const uint64_t v = self->import(I, a);
        constexpr std::string_view s = kImports[I].signature;
        if constexpr (s.back() == 'I') a[0] = v;
        else if constexpr (s.back() == 'i') { const uint32_t w = uint32_t(v); std::memcpy(a, &w, 4); }
    }
    template <size_t... I> static bool registerAll(std::index_sequence<I...>) {
        static NativeSymbol all[] = {{kImports[I].name, reinterpret_cast<void*>(native<I>), kImports[I].signature, nullptr}...};
        return wasm_runtime_register_natives_raw("wasi_snapshot_preview1", all, 8) && wasm_runtime_register_natives_raw("nina", all + 8, kCount - 8);
    }

    // ---- its exports, on its thread
    ModuleAnswer fault(std::string why) { return {ModuleAnswer::Fault, std::move(why)}; }
    bool call(const char* name, std::initializer_list<uint64_t> args, uint64_t* out, std::string* why) {
        auto* f = wasm_runtime_lookup_function(instance, name);
        if (!f || wasm_func_get_param_count(f, instance) != args.size()) { *why = std::string("no export ") + name; return false; }
        wasm_valkind_t kinds[4];
        wasm_val_t v[4], r[1];
        wasm_func_get_param_types(f, instance, kinds);
        size_t n = 0;
        for (const uint64_t a : args) {
            v[n].kind = kinds[n];
            if (kinds[n] == WASM_I64) v[n].of.i64 = int64_t(a); else v[n].of.i32 = int32_t(a);
            ++n;
        }
        const uint32_t results = wasm_func_get_result_count(f, instance);
        const bool ok = wasm_runtime_call_wasm_a(env, f, results, r, uint32_t(n), v);
        size_t size;
        memory(&size);
        if (const unsigned now = unsigned(size / 65536); now > pages) {
            pages = now;
            config.log("module_memory pages=" + std::to_string(now) + " of " + std::to_string(config.memory_pages));
        }
        if (!ok) { const char* e = wasm_runtime_get_exception(instance); *why = stop ? "it overran its time" : e ? e : "a fault"; return false; }
        *out = !results ? 0 : r[0].kind == WASM_I64 ? uint64_t(r[0].of.i64) : uint64_t(uint32_t(r[0].of.i32));
        return true;
    }
    ModuleAnswer read(uint64_t v) {
        std::string_view text;
        if (!in(uint32_t(v >> 32) & 0x7fffffff, uint32_t(v), &text)) return {ModuleAnswer::Refused, "its answer is outside its memory"};
        return {v >> 63 ? ModuleAnswer::Refused : ModuleAnswer::Done, std::string(text)};
    }
    void unload() {
        sockets.clear();
        if (env) wasm_runtime_destroy_exec_env(env);
        env = nullptr;
        { std::lock_guard l(instanceMutex); if (instance) wasm_runtime_deinstantiate(instance); instance = nullptr; }
        if (module) wasm_runtime_unload(module);
        module = nullptr;
    }
    ModuleAnswer loadHere() {
        unload();
        pages = 0;
        bytes = config.wasm;
        char e[256] = "";
        module = wasm_runtime_load(bytes.data(), uint32_t(bytes.size()), e, sizeof e);
        if (!module) return fault(e);
        for (int32_t i = 0; i < wasm_runtime_get_import_count(module); ++i) {
            wasm_import_t import;
            wasm_runtime_get_import_type(module, i, &import);
            if (!import.linked) return fault(std::string("it imports ") + import.module_name + "." + import.name + ", which this host does not give");
        }
        InstantiationArgs args{};
        args.default_stack_size = 64 * 1024;
        args.max_memory_pages = config.memory_pages;
        { std::lock_guard l(instanceMutex); instance = wasm_runtime_instantiate_ex(module, &args, e, sizeof e); }
        if (!instance) return fault(e);
        wasm_runtime_set_custom_data(instance, this);
        env = wasm_runtime_create_exec_env(instance, 64 * 1024);
        if (!env) return fault("no room for its stack");
        uint64_t v;
        std::string why;
        if (!call("_initialize", {}, &v, &why) || !call("nina_start", {}, &v, &why)) return fault(why);
        return read(v);
    }
    ModuleAnswer given(const char* name, std::string_view a, std::string_view b, int form) {
        if (!instance) return fault("not loaded");
        uint64_t at, v;
        std::string why;
        const size_t n = a.size() + b.size();
        if (!call("nina_in", {n}, &at, &why)) return fault(why);
        if (!at) return {ModuleAnswer::Refused, "the request is too large for it"};
        if (!put(uint32_t(at), a.data(), a.size()) || !put(uint32_t(at + a.size()), b.data(), b.size())) return fault("its buffer is outside its memory");
        const bool ok = form == 0 ? call(name, {n}, &v, &why) : form == 1 ? call(name, {a.size(), b.size()}, &v, &why) : call(name, {0, 7, n}, &v, &why);
        return ok ? read(v) : fault(why);
    }

    // ---- from outside: one at a time, each within its time
    ModuleAnswer run(std::function<ModuleAnswer()> what) {
        std::lock_guard one(callers);
        std::unique_lock l(mutex);
        stop = false;
        job = std::move(what);
        busy = true;
        changed.notify_all();
        if (!changed.wait_for(l, std::chrono::milliseconds(config.call_ms), [&] { return !busy; })) {
            stop = true;
            { std::lock_guard i(instanceMutex); if (instance) wasm_runtime_terminate(instance); }
            changed.wait(l, [&] { return !busy; });
            answer.what = ModuleAnswer::Fault;
        }
        return std::move(answer);
    }
    static void* main(void* p) {
        auto* self = static_cast<Inside*>(p);
        wasm_runtime_init_thread_env();
        std::unique_lock l(self->mutex);
        for (;;) {
            self->changed.wait(l, [&] { return self->busy || self->ending; });
            if (self->ending) break;
            auto what = std::move(self->job);
            l.unlock();
            auto a = what();
            if (a.what == ModuleAnswer::Fault) self->unload();
            l.lock();
            self->answer = std::move(a);
            self->busy = false;
            self->changed.notify_all();
        }
        self->unload();
        wasm_runtime_destroy_thread_env();
        return nullptr;
    }
};

Module::Module(ModuleConfig config) : in(std::make_unique<Inside>()) {
    static const bool ready = wasm_runtime_init() && (wasm_runtime_set_log_level(WASM_LOG_LEVEL_FATAL), true) && Inside::registerAll(std::make_index_sequence<kCount>());
    (void)ready;
    in->config = std::move(config);
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, kStack);
    pthread_create(&in->thread, &a, Inside::main, in.get());
    pthread_attr_destroy(&a);
}
Module::~Module() {
    { std::lock_guard l(in->mutex); in->ending = true; }
    in->changed.notify_all();
    pthread_join(in->thread, nullptr);
}
ModuleAnswer Module::load() { return in->run([this] { return in->loadHere(); }); }
ModuleAnswer Module::tick() {
    return in->run([this]() -> ModuleAnswer {
        uint64_t v;
        std::string why;
        if (!in->instance) return in->fault("not loaded");
        return in->call("nina_tick", {uint64_t(in->config.now_ms())}, &v, &why) ? ModuleAnswer{ModuleAnswer::Done, ""} : in->fault(why);
    });
}
ModuleAnswer Module::tool(std::string_view name, std::string_view arguments) {
    return in->run([&] { return in->given("nina_tool", name, arguments, 1); });
}
ModuleAnswer Module::ui(std::string_view method, std::string_view path, std::string_view body, int* status) {
    *status = 0;
    auto a = in->run([&] { return in->given("nina_ui", std::string(method) + ' ' + std::string(path) + '\n', body, 0); });
    if (a.what != ModuleAnswer::Done) return a;
    const size_t end = a.text.find('\n');
    if (end != 3) return {ModuleAnswer::Refused, "its answer has no status"};
    for (size_t i = 0; i < 3; ++i) *status = *status * 10 + (a.text[i] - '0');
    a.text.erase(0, 4);
    return a;
}
ModuleAnswer Module::audioEvent(std::string_view event) {
    return in->run([&] { return in->given("nina_recv", event, "", 2); });
}
unsigned Module::pages() const { return in->pages; }
