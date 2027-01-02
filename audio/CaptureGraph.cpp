#include "CaptureGraph.h"
#include "Unit.h"

#include <pipewire/extensions/metadata.h>
#include <pipewire/pipewire.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <sstream>

namespace ivx::audio {

namespace {

constexpr Millis Again = 500;   // between two attempts to connect
constexpr Millis Settle = 500;  // a device that goes with the sound's services is not unplugged

std::string text(const spa_dict* props, const char* key) {
    const char* s = props ? spa_dict_lookup(props, key) : nullptr;
    return s ? s : "";
}
uint64_t number(const std::string& s) { return std::strtoull(s.c_str(), nullptr, 10); }
bool microphone(const std::string& mediaClass) { return mediaClass.rfind("Audio/Source", 0) == 0 || mediaClass == "Audio/Duplex"; }

}  // namespace

struct CaptureGraph::Impl {
    std::map<std::string, std::string> units;
    const Clock& clock;
    std::function<void(const std::string&)> note;
    std::function<std::string(uint64_t, uint32_t)> unitOf;
    Capture* capture = nullptr;

    pw_loop* loop = nullptr;
    pw_context* context = nullptr;
    pw_core* core = nullptr;
    pw_registry* registry = nullptr;
    pw_proxy* metadata = nullptr;
    uint32_t metadataId = SPA_ID_INVALID, self = SPA_ID_INVALID;
    spa_hook coreListener{}, registryListener{}, clientListener{}, metadataListener{};
    bool down = false;  // the connection has failed; put away outside its own callback
    Millis tried = 0;

    struct Client { uint64_t pid = 0; std::string socket; uint32_t uid = Nobody; };
    struct Node { uint64_t serial = 0; std::string mediaClass, name; uint32_t client = SPA_ID_INVALID; };
    struct Link { uint32_t from = 0, to = 0; bool cut = false; };
    std::map<uint32_t, Client> clients;
    std::map<uint32_t, Node> nodes;
    std::map<uint32_t, Link> links;
    std::map<uint32_t, uint32_t> called;  // metadata of the hook's name: whose it is

    struct Route { std::string app; uint64_t since = 0; bool told = false; };
    std::map<RouteId, Route> open, closing;  // since: the revision that says so
    uint64_t revision = 0, held = 0;         // said, and in force
    std::string said;                        // the streams, as last said
    bool allClosing = false;
    uint64_t allSince = 0;
    bool device = false;
    std::optional<Millis> unplugged;

    explicit Impl(const Clock& c) : clock(c) {}
    void say(const std::string& line) const { if (note) note("capture: " + line); }

    // --- who may hear ------------------------------------------------------------

    std::string appOf(const Node& n) const {
        const auto c = clients.find(n.client);
        const auto unit = c == clients.end() ? std::string() : unitOf(c->second.pid, c->second.uid);
        if (!unit.empty()) for (const auto& [app, its] : units) if (its == unit) return app;
        return {};
    }
    bool may(const Node& n) const {
        if (n.mediaClass != "Stream/Input/Audio") return false;
        const auto app = appOf(n);
        if (app.empty()) return false;
        for (const auto& [id, r] : open) if (r.app == app) return true;
        return false;
    }

    // Tells the hook who may hear. `anew`: a number of its own, to be confirmed, also when the streams are the same.
    void tell(bool anew) {
        std::string streams;
        for (const auto& [id, n] : nodes) if (may(n)) streams += " " + std::to_string(n.serial);
        if (!anew && streams == said) return;
        said = streams;
        ++revision;
        send();
    }
    void send() {
        if (!metadata || self == SPA_ID_INVALID) return;
        const auto value = std::to_string(self) + " " + std::to_string(revision) + said;
        pw_metadata_set_property(reinterpret_cast<pw_metadata*>(metadata), PW_ID_CORE, "permit", "Spa:String", value.c_str());
    }

    // Takes away what nobody has granted.
    void cut() {
        for (auto& [id, l] : links) {
            const auto from = nodes.find(l.from), to = nodes.find(l.to);
            if (l.cut || from == nodes.end() || !microphone(from->second.mediaClass)) continue;
            if (to != nodes.end() && may(to->second)) continue;
            l.cut = true;
            say("link " + std::to_string(id) + " to " + (to == nodes.end() ? "?" : to->second.name) + " taken away");
            pw_registry_destroy(registry, id);
        }
    }
    bool heardBy(const std::string& app) const {  // empty: by anybody
        for (const auto& [id, l] : links) {
            const auto from = nodes.find(l.from), to = nodes.find(l.to);
            if (from == nodes.end() || !microphone(from->second.mediaClass)) continue;
            if (app.empty() || (to != nodes.end() && appOf(to->second) == app)) return true;
        }
        return false;
    }

    // What has come true, told once the graph's own callbacks are over.
    void settle() {
        if (!capture || !core) return;
        if (allClosing && metadata && held >= allSince && allSince && !heardBy({})) {
            allClosing = false;
            capture->allClosed();
        }
        std::vector<RouteId> opened, closed;
        for (auto& [id, r] : open) if (!r.told && held >= r.since) { r.told = true; opened.push_back(id); }
        for (const auto& [id, r] : closing) {
            bool other = false;
            for (const auto& [o, its] : open) other |= its.app == r.app;
            if (held >= r.since && (other || !heardBy(r.app))) closed.push_back(id);
        }
        for (const auto id : closed) closing.erase(id);
        for (const auto id : opened) capture->opened(id);
        for (const auto id : closed) capture->closed(id);

        bool there = false;
        // A virtual source inside the graph (the image's echo canceller for a call, Audio/Source/Internal) is held like any
        // other, and is no microphone that is there: it stays when the real one is unplugged.
        for (const auto& [id, n] : nodes) there |= microphone(n.mediaClass) && n.mediaClass != "Audio/Source/Internal";
        if (there) unplugged.reset();
        if (there && !device) {
            device = true;
            capture->device(true);
        } else if (!there && device && !unplugged) {
            unplugged = clock.now();
        } else if (!there && device && clock.now() - *unplugged > Settle) {
            device = false;
            unplugged.reset();
            capture->device(false);
        }
    }

    // --- the graph ---------------------------------------------------------------

    void connect() {
        tried = clock.now();
        core = pw_context_connect(context, nullptr, 0);
        if (!core) return;
        static const pw_core_events coreEvents = [] {
            pw_core_events e{};
            e.version = PW_VERSION_CORE_EVENTS;
            e.error = [](void* data, uint32_t id, int, int res, const char*) {
                if (id == PW_ID_CORE && res == -EPIPE) static_cast<Impl*>(data)->down = true;
            };
            return e;
        }();
        pw_core_add_listener(core, &coreListener, &coreEvents, this);
        static const pw_client_events clientEvents = [] {
            pw_client_events e{};
            e.version = PW_VERSION_CLIENT_EVENTS;
            e.info = [](void* data, const pw_client_info* info) {
                auto& i = *static_cast<Impl*>(data);
                if (i.self != SPA_ID_INVALID) return;
                i.self = info->id;
                i.bind();
            };
            return e;
        }();
        pw_client_add_listener(pw_core_get_client(core), &clientListener, &clientEvents, this);
        registry = pw_core_get_registry(core, PW_VERSION_REGISTRY, 0);
        static const pw_registry_events registryEvents = [] {
            pw_registry_events e{};
            e.version = PW_VERSION_REGISTRY_EVENTS;
            e.global = [](void* data, uint32_t id, uint32_t, const char* type, uint32_t, const spa_dict* props) {
                static_cast<Impl*>(data)->global(id, type, props);
            };
            e.global_remove = [](void* data, uint32_t id) { static_cast<Impl*>(data)->globalRemove(id); };
            return e;
        }();
        pw_registry_add_listener(registry, &registryListener, &registryEvents, this);
    }

    void unbind() {
        if (!metadata) return;
        spa_hook_remove(&metadataListener);
        pw_proxy_destroy(metadata);
        metadata = nullptr;
        metadataId = SPA_ID_INVALID;
        held = 0;
    }

    void disconnect() {
        down = false;
        unbind();
        if (registry) {
            spa_hook_remove(&registryListener);
            pw_proxy_destroy(reinterpret_cast<pw_proxy*>(registry));
            registry = nullptr;
        }
        if (core) {
            spa_hook_remove(&clientListener);
            spa_hook_remove(&coreListener);
            pw_core_disconnect(core);
            core = nullptr;
        }
        self = SPA_ID_INVALID;
        clients.clear();
        nodes.clear();
        links.clear();
        called.clear();
    }

    // The graph or the hook has gone: whatever was granted is over, and nothing is until every route is known to be shut.
    void lost() {
        open.clear();
        closing.clear();
        device = false;
        unplugged.reset();
        if (capture) capture->lost();
    }

    // The hook's metadata is one whose maker came by the same door as we did, which is closed to applications.
    void bind() {
        const auto us = clients.find(self);
        if (metadata || us == clients.end()) return;
        for (const auto& [id, whose] : called) {
            const auto maker = clients.find(whose);
            if (maker == clients.end() || maker->second.socket != us->second.socket) continue;
            metadata = static_cast<pw_proxy*>(pw_registry_bind(registry, id, PW_TYPE_INTERFACE_Metadata, PW_VERSION_METADATA, 0));
            if (!metadata) return;
            metadataId = id;
            static const pw_metadata_events events = [] {
                pw_metadata_events e{};
                e.version = PW_VERSION_METADATA_EVENTS;
                e.property = [](void* data, uint32_t, const char* key, const char*, const char* value) -> int {
                    if (key && value && std::strcmp(key, "holds") == 0) static_cast<Impl*>(data)->holds(value);
                    return 0;
                };
                return e;
            }();
            pw_metadata_add_listener(reinterpret_cast<pw_metadata*>(metadata), &metadataListener, &events, this);
            say("the session manager holds the microphones");
            tell(true);
            if (allClosing) allSince = revision;
            return;
        }
    }

    void holds(const char* value) {
        std::istringstream words(value);
        uint32_t whose = 0;
        uint64_t which = 0;
        if (words >> whose >> which && whose == self) held = which;  // an earlier one of us is not this one
    }

    void global(uint32_t id, const char* type, const spa_dict* props) {
        if (std::strcmp(type, PW_TYPE_INTERFACE_Client) == 0) {
            const auto uid = text(props, PW_KEY_SEC_UID);
            clients[id] = {number(text(props, PW_KEY_SEC_PID)), text(props, PW_KEY_SEC_SOCKET), uid.empty() ? Nobody : uint32_t(number(uid))};
            bind();
        } else if (std::strcmp(type, PW_TYPE_INTERFACE_Node) == 0) {
            const auto client = text(props, PW_KEY_CLIENT_ID);
            nodes[id] = {number(text(props, PW_KEY_OBJECT_SERIAL)), text(props, PW_KEY_MEDIA_CLASS), text(props, PW_KEY_NODE_NAME),
                         client.empty() ? SPA_ID_INVALID : uint32_t(number(client))};
            tell(false);
            cut();
        } else if (std::strcmp(type, PW_TYPE_INTERFACE_Link) == 0) {
            links[id] = {uint32_t(number(text(props, PW_KEY_LINK_OUTPUT_NODE))), uint32_t(number(text(props, PW_KEY_LINK_INPUT_NODE)))};
            cut();
        } else if (std::strcmp(type, PW_TYPE_INTERFACE_Metadata) == 0 && text(props, PW_KEY_METADATA_NAME) == "ivx-capture") {
            const auto client = text(props, PW_KEY_CLIENT_ID);
            called[id] = client.empty() ? SPA_ID_INVALID : uint32_t(number(client));
            bind();
        }
    }

    void globalRemove(uint32_t id) {
        clients.erase(id);
        links.erase(id);
        called.erase(id);
        if (nodes.erase(id)) tell(false);
        if (id != metadataId) return;
        say("the session manager's hold is gone");
        unbind();
        lost();
        for (auto& [link, l] : links) l.cut = false;
        cut();
    }

    void poll() {
        if (!loop) return;
        while (pw_loop_iterate(loop, 0) > 0) {}
        if (down) {
            say("the sound's services are gone");
            disconnect();
            lost();
        }
        settle();
        while (pw_loop_iterate(loop, 0) > 0) {}
    }
};

CaptureGraph::CaptureGraph(std::map<std::string, std::string> units, const Clock& clock, std::function<void(const std::string&)> note,
                           std::function<std::string(uint64_t, uint32_t)> unitOf)
    : impl_(std::make_unique<Impl>(clock)) {
    impl_->units = std::move(units);
    impl_->note = std::move(note);
    impl_->unitOf = unitOf ? std::move(unitOf) : ownerOfProcess;
    pw_init(nullptr, nullptr);
    impl_->loop = pw_loop_new(nullptr);
    if (!impl_->loop) return;
    pw_loop_enter(impl_->loop);
    impl_->context = pw_context_new(impl_->loop, nullptr, 0);
}

CaptureGraph::~CaptureGraph() {
    impl_->capture = nullptr;
    if (impl_->context) {
        impl_->disconnect();
        pw_context_destroy(impl_->context);
    }
    if (impl_->loop) {
        pw_loop_leave(impl_->loop);
        pw_loop_destroy(impl_->loop);
    }
    pw_deinit();
}

void CaptureGraph::attach(Capture& capture) {
    impl_->capture = &capture;
    tick();
}

int CaptureGraph::fd() const { return impl_->context ? pw_loop_get_fd(impl_->loop) : -1; }
void CaptureGraph::dispatch() { impl_->poll(); }

void CaptureGraph::tick() {
    if (!impl_->context) return;
    if (!impl_->core && (!impl_->tried || impl_->clock.now() - impl_->tried >= Again)) impl_->connect();
    impl_->poll();
}

void CaptureGraph::open(RouteId route, const std::string& app) {
    impl_->open[route] = {app};
    impl_->tell(true);
    impl_->open[route].since = impl_->revision;
}

void CaptureGraph::close(RouteId route) {
    const auto it = impl_->open.find(route);
    const auto app = it == impl_->open.end() ? std::string() : it->second.app;
    if (it != impl_->open.end()) impl_->open.erase(it);
    impl_->tell(true);
    impl_->closing[route] = {app, impl_->revision};
    impl_->cut();  // at once, not when the hook has come to it
}

void CaptureGraph::closeAll() {
    impl_->open.clear();
    impl_->closing.clear();
    impl_->allClosing = true;
    impl_->tell(true);
    impl_->allSince = impl_->revision;
    impl_->cut();
}

}  // namespace ivx::audio
