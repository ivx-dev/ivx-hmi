// See Wifi.hh. Apache-2.0.
#include "impl/Wifi.hh"

#include <algorithm>
#include <cstdio>

namespace wifi {
namespace {

#define PROBLEM(word) system_wifi_WifiProblem_WifiProblem_WIFI_##word
constexpr auto None = system_wifi_WifiProblem_WifiProblem_WIFI_PROBLEM_NONE;

constexpr const char* Connman = "net.connman";
constexpr const char* Manager = "net.connman.Manager";
constexpr const char* ServiceIface = "net.connman.Service";
constexpr const char* TechnologyIface = "net.connman.Technology";
constexpr const char* Technology = "/net/connman/technology/wifi";
constexpr const char* AgentPath = "/org/ivx/wifi/agent";
constexpr const char* Canceled = "net.connman.Agent.Error.Canceled";
constexpr int AskMs = 2000;
constexpr int ConnectMs = 75000, ScanMs = 30000;  // connman's own association and DHCP are under a minute

// A text into a field of the state, cut at a character's beginning.
template <size_t N> void put(char (&to)[N], const std::string& from) {
    size_t n = std::min(from.size(), N - 1);
    while (n && n < from.size() && (static_cast<unsigned char>(from[n]) & 0xC0) == 0x80) --n;
    std::memcpy(to, from.data(), n);
    std::memset(to + n, 0, N - n);
}

bool has(const std::vector<std::string>& all, const char* one) { return std::find(all.begin(), all.end(), one) != all.end(); }

system_wifi_WifiSecurity security(const std::vector<std::string>& all) {
    if (has(all, "ieee8021x")) return system_wifi_WifiSecurity_WifiSecurity_WIFI_ENTERPRISE;
    if (has(all, "psk") || has(all, "sae")) return system_wifi_WifiSecurity_WifiSecurity_WIFI_PASSWORD;
    if (has(all, "wep")) return system_wifi_WifiSecurity_WifiSecurity_WIFI_WEP;
    return system_wifi_WifiSecurity_WifiSecurity_WIFI_OPEN;
}

system_wifi_WifiLink link(const std::string& state) {
    if (state == "online") return system_wifi_WifiLink_WifiLink_WIFI_LINK_ONLINE;
    if (state == "ready") return system_wifi_WifiLink_WifiLink_WIFI_LINK_CONNECTED;
    if (state == "association" || state == "configuration") return system_wifi_WifiLink_WifiLink_WIFI_LINK_JOINING;
    return system_wifi_WifiLink_WifiLink_WIFI_LINK_NONE;
}

bool up(const std::string& state) { return state == "ready" || state == "online"; }
int bars(uint32_t strength) { return strength >= 70 ? 3 : strength >= 50 ? 2 : strength >= 30 ? 1 : 0; }

// 8 to 63 characters, or the 64 hexadecimal digits of the key itself.
bool fits(const char* p) {
    const size_t n = std::strlen(p);
    if (n >= 8 && n <= 63) return true;
    return n == 64 && std::all_of(p, p + n, [](char c) { return std::isxdigit(static_cast<unsigned char>(c)); });
}

// connman's word of what failed (Service.Error and the agent's ReportError).
Wifi::Problem said(const std::string& word) {
    if (word == "invalid-key" || word == "auth-failed" || word == "login-failed") return PROBLEM(WRONG_PASSWORD);
    if (word == "dhcp-failed") return PROBLEM(NO_ADDRESS);
    if (word == "out-of-range" || word == "connect-failed") return PROBLEM(OUT_OF_REACH);
    return None;
}

}  // namespace

const sd_bus_vtable Wifi::Agent[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD("Release", "", "", &Wifi::nothing, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("Cancel", "", "", &Wifi::nothing, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("ReportError", "os", "", &Wifi::report_error, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("RequestInput", "oa{sv}", "a{sv}", &Wifi::request_input, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_VTABLE_END,
};

Wifi::Wifi(std::string where, std::function<void()> changed)
    : changed_(std::move(changed)), bus_(std::move(where), [this] { connected(); }, [this] { lost(); }) {
    bus_.add_object(AgentPath, "net.connman.Agent", Agent, this);
}

Wifi::~Wifi() = default;

Wifi::State Wifi::state() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return told_;
}

// ---- connman coming and going ----------------------------------------------------------------------------------------

void Wifi::connected() {
    bus_.on_signal("org.freedesktop.DBus", "org.freedesktop.DBus", "NameOwnerChanged", [this](sd_bus_message* m) {
        const char *name = nullptr, *before = nullptr, *now = nullptr;
        if (sd_bus_message_read(m, "sss", &name, &before, &now) >= 0 && !std::strcmp(name, Connman)) appeared(now);
    });
    // What these say is not read: connman is asked for all of it anew.
    for (const auto& [iface, member] : {std::pair{Manager, "ServicesChanged"}, {Manager, "TechnologyAdded"}, {Manager, "TechnologyRemoved"},
                                        {ServiceIface, "PropertyChanged"}, {TechnologyIface, "PropertyChanged"}})
        bus_.on_signal(Connman, iface, member, [this](sd_bus_message*) { refresh_soon(); });
    bus_.call("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "GetNameOwner",
              [](sd_bus_message* m) { return sd_bus_message_append(m, "s", Connman); },
              [this](const Reply& r) {
                  const char* owner = nullptr;
                  if (r.ok() && sd_bus_message_read(r.m, "s", &owner) >= 0) appeared(owner);
                  else publish();
              });
}

void Wifi::lost() { appeared(""); }

void Wifi::appeared(const std::string& owner) {
    if (owner == owner_) return publish();
    owner_ = owner;
    adapter_ = powered_ = scanning_ = false;
    services_.clear();
    if (attempt_) fail(PROBLEM(UNAVAILABLE), false);
    if (!owner_.empty()) {
        bus_.call(Connman, "/", Manager, "RegisterAgent", [](sd_bus_message* m) { return sd_bus_message_append(m, "o", AgentPath); },
                  [](const Reply& r) {
                      if (!r.ok()) std::fprintf(stderr, "wifi: connman took no agent: %s\n", r.error.c_str());
                  });
        refresh();
    }
    publish();
}

void Wifi::refresh_soon() {
    if (refreshing_) return;
    refreshing_ = true;
    bus_.after(100, [this] {
        refreshing_ = false;
        refresh();
    });
}

void Wifi::refresh() {
    if (owner_.empty()) return;
    bus_.call(Connman, "/", Manager, "GetTechnologies", {}, [this](const Reply& r) {
        std::vector<std::pair<std::string, Props>> all;
        if (!r.ok() || read_objects(r.m, all) < 0) return;
        adapter_ = powered_ = false;
        for (auto& [path, props] : all)
            if (path == Technology) {
                adapter_ = true;
                powered_ = props["Powered"].b();
            }
    });
    // Answered after the technologies, on the one connection.
    bus_.call(Connman, "/", Manager, "GetServices", {}, [this](const Reply& r) {
        std::vector<std::pair<std::string, Props>> all;
        if (!r.ok() || read_objects(r.m, all) < 0) return;
        services_.clear();
        for (auto& [path, props] : all) {
            if (props["Type"].s() != "wifi") continue;
            Service s;
            s.path = path;
            s.name = props["Name"].s();
            s.state = props["State"].s();
            s.error = props["Error"].s();
            s.address = props["IPv4.Address"].s();
            s.security = props["Security"].strings();
            s.strength = uint32_t(props["Strength"].i());
            s.known = props["Favorite"].b();
            s.fixed = props["Immutable"].b();
            services_.push_back(std::move(s));
        }
        check();
        publish();
    });
}

const Wifi::Service* Wifi::service(const std::string& path) const {
    for (const auto& s : services_)
        if (s.path == path) return &s;
    return nullptr;
}

const Wifi::Service* Wifi::named(const std::string& name) const {
    const Service* best = nullptr;
    for (const auto& s : services_)
        if (s.name == name && (!best || (link(s.state) && !link(best->state)))) best = &s;
    return best;
}

// ---- what is told ----------------------------------------------------------------------------------------------------

void Wifi::publish() {
    State now;
    std::memset(&now, 0, sizeof now);
    now.status = owner_.empty() ? system_wifi_WifiStatus_WifiStatus_WIFI_NO_SERVICE
                 : !adapter_    ? system_wifi_WifiStatus_WifiStatus_WIFI_NO_ADAPTER
                 : !powered_    ? system_wifi_WifiStatus_WifiStatus_WIFI_OFF
                                : system_wifi_WifiStatus_WifiStatus_WIFI_ON;
    now.scanning = scanning_;
    // Those in use and known are never left out; then the strongest.
    std::vector<const Service*> list;
    for (const auto& s : services_)
        if (!s.name.empty()) list.push_back(&s);  // one that hides its name is joined by it (join)
    std::stable_sort(list.begin(), list.end(), [](const Service* a, const Service* b) {
        const auto first = [](const Service* s) { return link(s->state) ? 2 : s->known ? 1 : 0; };
        return first(a) != first(b) ? first(a) > first(b) : a->strength > b->strength;
    });
    constexpr size_t Most = sizeof now.networks / sizeof now.networks[0];
    if (list.size() > Most) list.resize(Most);
    // By bars, and by name within one: a row does not move under a finger for a little more or less.
    std::stable_sort(list.begin(), list.end(), [](const Service* a, const Service* b) {
        return bars(a->strength) != bars(b->strength) ? bars(a->strength) > bars(b->strength) : a->name < b->name;
    });
    for (const auto* s : list) {
        auto& n = now.networks[now.networks_count++];
        put(n.network, s->path);
        put(n.name, s->name);
        n.strength = s->strength;
        n.security = security(s->security);
        n.link = link(s->state);
        n.known = s->known;
        n.fixed = s->fixed;
    }
    if (attempt_) {
        put(now.connecting, attempt_->hidden ? attempt_->name : attempt_->path);
        put(now.connecting_name, attempt_->name);
    }
    now.problem = problem_;
    put(now.problem_name, problem_name_);
    put(now.problem_network, problem_path_);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!std::memcmp(&now, &told_, sizeof now)) return;
        std::memcpy(&told_, &now, sizeof now);
    }
    changed_();
}

// ---- one attempt ------------------------------------------------------------------------------------------------------

void Wifi::begin(Attempt a, const Service& s) {
    problem_ = None;
    problem_name_.clear();
    problem_path_.clear();
    a.number = ++numbers_;
    a.path = s.path;
    a.known = s.known;
    const uint64_t number = a.number;
    const bool anew = s.known && !s.fixed && a.secret && !a.secret->empty();  // a new password for a known one: connman would use the one it has
    a.timer = bus_.after(ConnectMs, [this, number] {
        if (!attempt_ || attempt_->number != number) return;
        const Service* now = attempt_->hidden ? named(attempt_->name) : service(attempt_->path);
        fail(now && now->state == "configuration" ? PROBLEM(NO_ADDRESS) : PROBLEM(OUT_OF_REACH), true);
        publish();
    });
    attempt_ = std::move(a);
    if (anew) {
        attempt_->known = false;
        tell_service(attempt_->path, "Remove");
    }
    call_connect(number);
    publish();
}

void Wifi::call_connect(uint64_t number) {
    bus_.call(Connman, attempt_->path, ServiceIface, "Connect", {},
              [this, number](const Reply& r) { replied(number, r.ok() ? std::string() : r.error); }, uint64_t(ConnectMs) + 5000);
}

// connman's properties are read once more before it is decided: its Error may not have been read yet.
void Wifi::replied(uint64_t number, const std::string& error) {
    if (!attempt_ || attempt_->number != number) return;  // ended already, or stopped by the person
    refresh();
    bus_.call(Connman, "/", Manager, "GetProperties", {}, [this, number, error](const Reply&) { decide(number, error); });
}

void Wifi::decide(uint64_t number, const std::string& error) {
    if (!attempt_ || attempt_->number != number) return;
    const Service* now = attempt_->hidden ? named(attempt_->name) : service(attempt_->path);
    if (error.empty() || error == "net.connman.Error.AlreadyConnected") {
        attempt_->done = true;  // what is left is connman's state
        check();
        return publish();
    }
    if (attempt_->hidden && now && link(now->state) && !attempt_->twice) return;  // it was found by its name, and goes on
    Problem why = attempt_->wanted ? PROBLEM(NEEDS_PASSWORD) : attempt_->twice ? PROBLEM(WRONG_PASSWORD) : said(attempt_->reported);
    if (!now) now = service(attempt_->path);  // a hidden one that was not found by its name: what the nameless one says
    if (why == None && now) why = said(now->error);
    if (why == None)
        why = error == "org.freedesktop.DBus.Error.NoReply" || error == "org.freedesktop.DBus.Error.Timeout" ? PROBLEM(OUT_OF_REACH) : PROBLEM(FAILED);
    std::fprintf(stderr, "wifi: not connected: %s\n", error.c_str());
    fail(why, false);
    publish();
}

// The attempt has succeeded as soon as connman says its network is ready; without an address of anybody's it has not.
void Wifi::check() {
    if (!attempt_) return;
    const Service* now = attempt_->hidden ? named(attempt_->name) : service(attempt_->path);
    if (!now || !up(now->state)) return;
    if (now->address.rfind("169.254.", 0) == 0) {  // nobody gave one: connman made one up
        attempt_->path = now->path;
        return fail(PROBLEM(NO_ADDRESS), true);
    }
    finish();
}

void Wifi::fail(Problem why, bool disconnect) {
    problem_ = why;
    problem_name_ = attempt_->name;
    problem_path_ = attempt_->hidden ? std::string() : attempt_->path;
    if (!owner_.empty()) {
        if (disconnect) tell_service(attempt_->path, "Disconnect");
        if (!attempt_->known && !attempt_->hidden) tell_service(attempt_->path, "Remove");  // connman forgets what did not work
    }
    finish();
}

void Wifi::finish() {
    bus_.cancel(attempt_->timer);
    if (attempt_->secret) attempt_->secret->wipe();
    attempt_.reset();
}

// A refusal of Disconnect or Remove changes nothing for the person: the state says how it is.
void Wifi::tell_service(const std::string& path, const char* method) {
    bus_.call(Connman, path, ServiceIface, method, {}, [this](const Reply&) { refresh_soon(); });
}

// ---- connman's agent ----------------------------------------------------------------------------------------------------

int Wifi::nothing(sd_bus_message* m, void*, sd_bus_error*) { return sd_bus_reply_method_return(m, ""); }

int Wifi::report_error(sd_bus_message* m, void* self, sd_bus_error*) {
    auto& me = *static_cast<Wifi*>(self);
    const char *path = nullptr, *word = nullptr, *sender = sd_bus_message_get_sender(m);
    if (sd_bus_message_read(m, "os", &path, &word) >= 0 && sender && me.owner_ == sender && me.attempt_ && me.attempt_->path == path)
        me.attempt_->reported = word;
    return sd_bus_reply_method_return(m, "");  // no Retry: the person tries again
}

// The passphrase goes out here and nowhere else: to connman, for the network that is being joined, once.
int Wifi::request_input(sd_bus_message* m, void* self, sd_bus_error*) {
    auto& me = *static_cast<Wifi*>(self);
    const auto no = [m] { return sd_bus_reply_method_errorf(m, Canceled, "not asked for"); };
    const char* path = nullptr;
    const char* sender = sd_bus_message_get_sender(m);
    Props fields;
    if (sd_bus_message_read(m, "o", &path) < 0 || read_props(m, fields) < 0) return no();
    if (!sender || me.owner_ != sender || !me.attempt_ || me.attempt_->path != path) return no();
    Attempt& a = *me.attempt_;
    if (a.asked) {  // what was given did not do
        a.twice = true;
        return no();
    }
    // Each field asked for is named with how it is wanted; an alternative ("alternate", "optional") is let be.
    const auto asked = [&fields](const char* name) { return fields.count(std::string(name) + ".Requirement") || fields.count(name); };
    for (const char* other : {"Identity", "Username"})
        if (fields.count(std::string(other) + ".Requirement") && fields[std::string(other) + ".Requirement"].s() == "mandatory") return no();
    const bool name = a.hidden && asked("Name"), pass = asked("Passphrase");
    if (pass && (!a.secret || a.secret->empty())) {
        a.wanted = true;
        return no();
    }
    sd_bus_message* reply = nullptr;
    int r = sd_bus_message_new_method_return(m, &reply);
    if (r >= 0) r = sd_bus_message_sensitive(reply);  // sd-bus wipes it when it is let go
    if (r >= 0) r = sd_bus_message_open_container(reply, 'a', "{sv}");
    if (r >= 0 && name) r = sd_bus_message_append(reply, "{sv}", "Name", "s", a.name.c_str());
    if (r >= 0 && pass) r = sd_bus_message_append(reply, "{sv}", "Passphrase", "s", a.secret->text);
    if (r >= 0) r = sd_bus_message_close_container(reply);
    if (r >= 0) r = sd_bus_send(nullptr, reply, nullptr);
    sd_bus_message_unref(reply);
    a.asked = true;
    if (a.secret) a.secret->wipe();
    return r < 0 ? r : 1;
}

// ---- what a person asks ---------------------------------------------------------------------------------------------

Wifi::Problem Wifi::on_thread(std::function<Problem()> f) {
    const auto r = bus_.ask<Problem>(std::move(f), AskMs);
    return r ? *r : PROBLEM(UNAVAILABLE);
}

Wifi::Problem Wifi::power(bool on) {
    return on_thread([this, on] {
        if (owner_.empty() || !adapter_) return PROBLEM(UNAVAILABLE);
        if (!on && attempt_) finish();
        problem_ = None;
        problem_name_.clear();
        problem_path_.clear();
        bus_.call(Connman, Technology, TechnologyIface, "SetProperty",
                  [on](sd_bus_message* m) { return sd_bus_message_append(m, "sv", "Powered", "b", int(on)); },
                  [this](const Reply&) { refresh_soon(); });
        publish();
        return None;
    });
}

Wifi::Problem Wifi::scan() {
    return on_thread([this] {
        if (owner_.empty() || !powered_) return PROBLEM(UNAVAILABLE);
        if (scanning_) return None;
        scanning_ = true;
        bus_.call(Connman, Technology, TechnologyIface, "Scan", {}, [this](const Reply&) {
            scanning_ = false;
            refresh();
            publish();
        }, ScanMs);
        publish();
        return None;
    });
}

Wifi::Problem Wifi::connect(const std::string& network, std::shared_ptr<Secret> secret) {
    return on_thread([this, network, secret] {
        if (owner_.empty() || !powered_) return PROBLEM(UNAVAILABLE);
        if (attempt_) return PROBLEM(BUSY);
        const Service* s = service(network);
        if (!s) return PROBLEM(OUT_OF_REACH);
        const auto kind = security(s->security);
        if (kind == system_wifi_WifiSecurity_WifiSecurity_WIFI_WEP || kind == system_wifi_WifiSecurity_WifiSecurity_WIFI_ENTERPRISE) return PROBLEM(NOT_USABLE);
        if (kind == system_wifi_WifiSecurity_WifiSecurity_WIFI_PASSWORD) {
            if (secret->empty() && !s->known) return PROBLEM(NEEDS_PASSWORD);
            if (!secret->empty() && !fits(secret->text)) return PROBLEM(PASSWORD_LENGTH);
        } else {
            secret->wipe();
        }
        Attempt a;
        a.name = s->name;
        a.secret = secret;
        begin(std::move(a), *s);
        return None;
    });
}

Wifi::Problem Wifi::join(const std::string& name, std::shared_ptr<Secret> secret) {
    return on_thread([this, name, secret] {
        if (owner_.empty() || !powered_) return PROBLEM(UNAVAILABLE);
        if (attempt_) return PROBLEM(BUSY);
        if (!secret->empty() && !fits(secret->text)) return PROBLEM(PASSWORD_LENGTH);
        const auto wanted = secret->empty() ? system_wifi_WifiSecurity_WifiSecurity_WIFI_OPEN : system_wifi_WifiSecurity_WifiSecurity_WIFI_PASSWORD;
        const Service* s = nullptr;
        for (const auto& one : services_)
            if (security(one.security) == wanted && (one.name == name || (one.name.empty() && !s))) s = &one;
        if (!s) return PROBLEM(NOT_FOUND);
        Attempt a;
        a.name = name;
        a.secret = secret;
        a.hidden = s->name.empty();
        begin(std::move(a), *s);
        return None;
    });
}

Wifi::Problem Wifi::disconnect(const std::string& network) {
    return on_thread([this, network] {
        if (owner_.empty()) return PROBLEM(UNAVAILABLE);
        std::string path = network;
        if (attempt_ && (attempt_->path == network || (attempt_->hidden && attempt_->name == network))) {
            path = attempt_->path;
            const bool forget = !attempt_->known && !attempt_->hidden;
            finish();
            tell_service(path, "Disconnect");
            if (forget) tell_service(path, "Remove");
        } else {
            if (!service(path)) return PROBLEM(OUT_OF_REACH);
            tell_service(path, "Disconnect");
        }
        publish();
        return None;
    });
}

Wifi::Problem Wifi::forget(const std::string& network) {
    return on_thread([this, network] {
        if (owner_.empty()) return PROBLEM(UNAVAILABLE);
        const Service* s = service(network);
        if (!s) return PROBLEM(OUT_OF_REACH);
        if (s->fixed) return PROBLEM(SET_WITH_THE_CAR);
        if (attempt_ && attempt_->path == network) finish();
        if (problem_path_ == network) {
            problem_ = None;
            problem_name_.clear();
            problem_path_.clear();
        }
        tell_service(network, "Remove");
        publish();
        return None;
    });
}

}  // namespace wifi
