// aud-access-check: what the process that runs it may write in the audio graph.
//
//   aud-access-check [--stream NAME]   try to flip the mute of another client's stream
//                                      (NAME, or the first one), of a role loopback and
//                                      of the hardware sink. Exit 0: all three refused;
//                                      1: one was done (it is put back); 2: not measured.
//   aud-access-check --list            the playback streams and sinks, one per line
//
// Run it as the user, and on the socket (PIPEWIRE_REMOTE), that the question is about.
// A target has no Python: this is what the emulator's cases read the graph with.

#include <pipewire/pipewire.h>
#include <spa/param/props.h>
#include <spa/pod/builder.h>
#include <spa/pod/iter.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>

namespace {

std::string refusal;  // the server's last word against one of our calls

struct Node {
    uint32_t id = 0;
    std::string serial, name, kind;
    const char* state = "?";
    float volume = 1, own = 1;
    bool muted = false, known = false, device = false;
    int flips = 0;  // changes of the mute seen: another writer may put it back at once
    pw_proxy* proxy = nullptr;
    spa_hook listener{};

    bool stream() const { return kind == "Stream/Output/Audio" && name.find("loopback") == std::string::npos; }
    bool loopback() const { return name.find("loopback.sink.role.") != std::string::npos; }
    bool sink() const { return kind == "Audio/Sink" && device; }
};

struct Graph {
    pw_main_loop* main = nullptr;
    pw_context* context = nullptr;
    pw_core* core = nullptr;
    pw_registry* registry = nullptr;
    spa_hook coreListener{}, registryListener{};
    std::map<uint32_t, std::unique_ptr<Node>> nodes;

    bool open() {
        main = pw_main_loop_new(nullptr);
        context = pw_context_new(pw_main_loop_get_loop(main), nullptr, 0);
        core = pw_context_connect(context, nullptr, 0);
        if (!core) return false;
        static const pw_core_events coreEvents = [] {
            pw_core_events e{};
            e.version = PW_VERSION_CORE_EVENTS;
            e.error = [](void*, uint32_t, int, int, const char* message) { refusal = message ? message : "error"; };
            return e;
        }();
        pw_core_add_listener(core, &coreListener, &coreEvents, this);
        registry = pw_core_get_registry(core, PW_VERSION_REGISTRY, 0);
        static const pw_registry_events events = [] {
            pw_registry_events e{};
            e.version = PW_VERSION_REGISTRY_EVENTS;
            e.global = [](void* data, uint32_t id, uint32_t, const char* type, uint32_t, const spa_dict* props) {
                if (props && !std::strcmp(type, PW_TYPE_INTERFACE_Node)) static_cast<Graph*>(data)->bind(id, props);
            };
            return e;
        }();
        pw_registry_add_listener(registry, &registryListener, &events, this);
        run(700);
        return true;
    }
    void bind(uint32_t id, const spa_dict* props) {
        const auto text = [&](const char* key) {
            const char* v = spa_dict_lookup(props, key);
            return std::string(v ? v : "");
        };
        auto n = std::make_unique<Node>();
        n->id = id;
        n->serial = text(PW_KEY_OBJECT_SERIAL);
        n->name = text(PW_KEY_NODE_NAME);
        n->kind = text(PW_KEY_MEDIA_CLASS);
        n->device = !text(PW_KEY_DEVICE_ID).empty();
        n->proxy = static_cast<pw_proxy*>(pw_registry_bind(registry, id, PW_TYPE_INTERFACE_Node, PW_VERSION_NODE, 0));
        if (!n->proxy) return;
        static const pw_node_events events = [] {
            pw_node_events e{};
            e.version = PW_VERSION_NODE_EVENTS;
            e.info = [](void* data, const pw_node_info* info) {
                static_cast<Node*>(data)->state = pw_node_state_as_string(info->state);
            };
            e.param = [](void* data, int, uint32_t what, uint32_t, uint32_t, const spa_pod* param) {
                auto* node = static_cast<Node*>(data);
                if (what != SPA_PARAM_Props || !param || !spa_pod_is_object(param)) return;
                const auto* object = reinterpret_cast<const spa_pod_object*>(param);
                const spa_pod_prop* p;
                SPA_POD_OBJECT_FOREACH(object, p) {
                    float v[64];
                    bool on;
                    if (p->key == SPA_PROP_mute && spa_pod_get_bool(&p->value, &on) == 0) {
                        node->flips += node->known && on != node->muted;
                        node->muted = on;
                        node->known = true;
                    }
                    if (p->key == SPA_PROP_volume) spa_pod_get_float(&p->value, &node->volume);
                    if (p->key == SPA_PROP_channelVolumes)
                        if (const auto n = spa_pod_copy_array(&p->value, SPA_TYPE_Float, v, 64)) node->own = *std::max_element(v, v + n);
                }
            };
            return e;
        }();
        auto* node = reinterpret_cast<pw_node*>(n->proxy);
        pw_node_add_listener(node, &n->listener, &events, n.get());
        uint32_t ids[] = {SPA_PARAM_Props};
        pw_node_subscribe_params(node, ids, 1);
        nodes[id] = std::move(n);
    }
    void run(int ms) {
        pw_loop* loop = pw_main_loop_get_loop(main);
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        pw_loop_enter(loop);
        while (std::chrono::steady_clock::now() < until) pw_loop_iterate(loop, 20);
        pw_loop_leave(loop);
    }
    void mute(const Node& n, bool on) {
        uint8_t buffer[256];
        spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof buffer);
        spa_pod_frame f;
        spa_pod_builder_push_object(&b, &f, SPA_TYPE_OBJECT_Props, SPA_PARAM_Props);
        spa_pod_builder_prop(&b, SPA_PROP_mute, 0);
        spa_pod_builder_bool(&b, on);
        pw_node_set_param(reinterpret_cast<pw_node*>(n.proxy), SPA_PARAM_Props, 0, static_cast<spa_pod*>(spa_pod_builder_pop(&b, &f)));
        run(400);
    }
};

// 0 refused, 1 done, 2 not measured: no change, and no refusal either.
int attempt(Graph& graph, const char* what, const Node* n) {
    if (!n || !n->known) {
        std::printf("NOT MEASURED %s: none seen\n", what);
        return 2;
    }
    const bool before = n->muted;
    const int flips = n->flips;
    refusal.clear();
    graph.mute(*n, !before);
    const bool changed = n->flips != flips;
    const std::string why = n->muted == before && changed ? "and somebody put it back" : refusal;
    if (n->muted != before) graph.mute(*n, before);
    std::printf("%s mute of %s (%s) %s\n", changed ? "DONE" : why.empty() ? "NOT MEASURED" : "REFUSED", what, n->name.c_str(), why.c_str());
    return changed ? 1 : why.empty() ? 2 : 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::string wanted;
    bool list = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--list") list = true;
        else if (a == "--stream" && i + 1 < argc) wanted = argv[++i];
        else return std::fprintf(stderr, "usage: aud-access-check [--list | --stream NAME]\n"), 2;
    }
    pw_init(&argc, &argv);
    Graph graph;
    if (!graph.open()) return std::perror("PipeWire"), 2;
    if (list) {
        for (const auto& [id, n] : graph.nodes)
            if (n->stream() || n->sink())
                std::printf("node=%s %s %s %s volume=%.4f mute=%d own=%.4f\n", n->serial.c_str(), n->name.c_str(),
                            n->kind.c_str(), n->state, n->volume, n->muted, n->own);
        return 0;
    }
    const auto find = [&](auto fits) -> const Node* {
        for (const auto& [id, n] : graph.nodes)
            if (fits(*n)) return n.get();
        return nullptr;
    };
    const int all[] = {
        attempt(graph, "another client's stream", find([&](const Node& n) { return n.stream() && (wanted.empty() || n.name == wanted); })),
        attempt(graph, "a role loopback", find([](const Node& n) { return n.loopback(); })),
        attempt(graph, "the hardware sink", find([](const Node& n) { return n.sink(); }))};
    if (std::count(std::begin(all), std::end(all), 1)) return 1;
    return std::count(std::begin(all), std::end(all), 2) ? 2 : 0;
}
