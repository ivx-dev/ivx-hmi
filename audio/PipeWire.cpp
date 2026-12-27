#include "PipeWire.h"
#include "Backoff.h"
#include "Unit.h"

#include <algorithm>
#include <pipewire/extensions/metadata.h>
#include <pipewire/pipewire.h>
#include <spa/param/profile.h>
#include <spa/param/props.h>
#include <spa/pod/builder.h>
#include <spa/pod/iter.h>
#include <spa/pod/parser.h>
#include <spa/utils/result.h>

#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <set>

namespace ivx::audio {

namespace {

bool same(double a, double b) { return std::fabs(a - b) < 1e-4; }
uint64_t number(const char* s) { return s ? std::strtoull(s, nullptr, 10) : 0; }
std::string text(const char* s) { return s ? s : ""; }

const char* const StreamClass = "Stream/Output/Audio";
const char* const SinkClass = "Audio/Sink";
const char* const TokenKey = "ivx.aud.stream";
constexpr auto UnmarkedCallWait = std::chrono::seconds(1);  // a call's node without the hook's mark by then: said

}  // namespace

struct PipeWireBackend::Impl {
    explicit Impl(PipeWireBackend& o, std::string r) : owner(o), remote(std::move(r)) {}

    PipeWireBackend& owner;
    std::string remote;
    std::function<void()> wake;
    std::function<void(const PlumbingNode&)> plumbing;

    pw_thread_loop* loop = nullptr;
    pw_context* context = nullptr;
    pw_core* core = nullptr;
    pw_registry* registry = nullptr;
    spa_hook coreListener{}, registryListener{};
    spa_source* retry = nullptr;

    std::atomic<uint64_t> epoch{0};
    std::atomic<bool> ready{false};
    std::atomic<size_t> staleCount{0};
    std::atomic<size_t> attempts{0};
    bool lost = false;      // connection gone; torn down from the retry timer, not its own callback
    std::string lastError;  // under the loop lock

    struct Node {
        Impl* impl = nullptr;
        uint32_t id = 0;
        pw_proxy* proxy = nullptr;
        spa_hook proxyListener{}, nodeListener{};
        uint64_t serial = 0;
        std::string name, mediaClass;
        int priority = 0;  // priority.session
        uint32_t client = 0;
        StreamInfo info;
        bool announced = false;
        std::chrono::steady_clock::time_point unmarkedUntil{};  // set: waits for the hook's mark
        bool internal = false;  // node.link-group: part of the graph's plumbing
        bool haveVolume = false, haveMute = false;
        double volume = 1;
        bool mute = false;
        bool device = false;    // a sound device's: it splits the volume, see apply()
        bool softMute = false;
        std::vector<float> channelVolumes;
        bool stream() const { return mediaClass == StreamClass && !internal; }
        bool sink() const { return mediaClass == SinkClass; }
    };
    std::map<uint32_t, std::unique_ptr<Node>> nodes;  // by global id (ids are reused: never exposed)
    struct Peer { uint64_t pid = 0; uint32_t uid = Nobody; };
    std::map<uint32_t, Peer> clientPeer;              // client global id -> pipewire.sec.pid and .uid

    struct Metadata {
        Impl* impl = nullptr;
        uint32_t id = 0;
        bool marks = false;
        pw_proxy* proxy = nullptr;
        spa_hook listener{};
    };
    std::unique_ptr<Metadata> metadata, marks;  // "default", and the hook's "ivx-aud"

    // The phones' Bluetooth cards, and the profiles each names (EnumProfile: name -> index).
    struct Card {
        Impl* impl = nullptr;
        pw_proxy* proxy = nullptr;
        spa_hook listener{};
        std::map<std::string, int32_t> profiles;
    };
    std::map<uint32_t, std::unique_ptr<Card>> cards;  // by global id
    // The nodes that carry a call's microphone (CallMute.h), bound only to set their mute; and what each must be.
    struct Mic {
        pw_proxy* proxy = nullptr;
        std::string name;
        std::chrono::steady_clock::time_point unmarkedUntil{};  // set: not marked yet; said once if it stays so
    };
    std::map<uint32_t, Mic> mics;  // by global id
    std::function<void(const std::string&)> unmarkedCall;
    Backoff backoff;
    CallMicrophones callMics;
    std::string carProfile = "audio-gateway";  // the card's hands-free profile when a phone is the gateway (PipeWire bluez5)
    std::set<uint64_t> marked;                  // serials (never used again) the hook has muted
    std::string defaultSink;  // node.name from default.audio.sink
    uint64_t master = 0;      // serial of the default sink, 0 if none

    int birthMs = 1000;
    std::function<void(const StreamInfo&)> unmarked;
    std::function<void(bool)> marksChanged;
    bool marksLost = false;
    spa_source* birth = nullptr;  // timer

    int listSync = -1, graphSync = -1;
    std::map<int, uint32_t> nodeSync;  // core sync seq -> node waiting to be announced

    struct Pending {
        uint64_t request = 0;
        double value = 0;
        int seq = 0;
    };
    std::map<std::pair<uint64_t, Property>, Pending> pending;  // node: MasterNode for the master

    std::mutex queueMutex;
    std::deque<std::function<void(BackendEvents&)>> queue;

    // --- delivery -----------------------------------------------------------

    void post(std::function<void(BackendEvents&)> event) {
        {
            std::lock_guard<std::mutex> lock(queueMutex);
            queue.push_back(std::move(event));
        }
        if (wake) wake();
    }

    // --- connection ---------------------------------------------------------

    void connect() {
        pw_properties* props = remote.empty() ? nullptr : pw_properties_new(PW_KEY_REMOTE_NAME, remote.c_str(), nullptr);
        ++attempts;
        core = pw_context_connect(context, props, 0);
        if (!core) {
            lastError = std::string("cannot connect to PipeWire: ") + std::strerror(errno);
            scheduleRetry(backoff.next());
            return;
        }
        ++epoch;
        ready = false;
        static const pw_core_events coreEvents = [] {
            pw_core_events e{};
            e.version = PW_VERSION_CORE_EVENTS;
            e.done = [](void* data, uint32_t id, int seq) { static_cast<Impl*>(data)->done(id, seq); };
            e.error = [](void* data, uint32_t id, int seq, int res, const char* message) {
                static_cast<Impl*>(data)->coreError(id, seq, res, message);
            };
            return e;
        }();
        pw_core_add_listener(core, &coreListener, &coreEvents, this);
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
        listSync = pw_core_sync(core, PW_ID_CORE, 0);
        graphSync = -1;
    }

    void disconnect() {
        ready = false;
        for (auto& [id, n] : nodes) destroy(*n);
        nodes.clear();
        clientPeer.clear();
        for (auto* m : {&metadata, &marks}) drop(*m);
        for (auto& [id, c] : cards) drop(*c);
        cards.clear();
        for (auto& [id, m] : mics) pw_proxy_destroy(m.proxy);
        mics.clear();
        callMics.clear();  // the mute wanted stays: set again on what the next graph has
        marked.clear();
        defaultSink.clear();
        master = 0;
        pending.clear();  // lost with the epoch, as AUD expects
        nodeSync.clear();
        if (registry) {
            spa_hook_remove(&registryListener);
            pw_proxy_destroy(reinterpret_cast<pw_proxy*>(registry));
            registry = nullptr;
        }
        if (core) {
            spa_hook_remove(&coreListener);
            pw_core_disconnect(core);
            core = nullptr;
        }
    }

    void scheduleRetry(long ms) {
        pw_loop* l = pw_thread_loop_get_loop(loop);
        if (!retry)
            retry = pw_loop_add_timer(l, [](void* data, uint64_t) {
                auto* self = static_cast<Impl*>(data);
                if (self->lost) {
                    self->lost = false;
                    self->disconnect();
                    self->scheduleRetry(self->backoff.next());
                    return;
                }
                if (!self->core) self->connect();
            }, this);
        timespec t{0, ms * 1000 * 1000};
        pw_loop_update_timer(l, retry, &t, nullptr, false);
    }

    void coreError(uint32_t id, int seq, int res, const char* message) {
        (void)seq;
        if (id == PW_ID_CORE && res == -EPIPE) {
            lastError = std::string("PipeWire connection lost: ") + text(message);
            ready = false;
            lost = true;
            scheduleRetry(1);  // tear down at once, outside this callback; then reconnect, from 50 ms on (Backoff.h)
        }
    }

    void done(uint32_t id, int seq) {
        if (id != PW_ID_CORE) return;
        if (seq == listSync) {
            // Every global is listed and bound; one more round trip and every
            // bound node has sent its info and Props.
            listSync = -1;
            graphSync = pw_core_sync(core, PW_ID_CORE, 0);
        } else if (seq == graphSync) {
            graphSync = -1;
            nodeSync.clear();
            for (auto& [nid, n] : nodes) {
                if (waits(*n)) wait(*n);
                else n->announced = true;
            }
            chooseMaster(false);
            BackendSnapshot snap;
            for (auto& [nid, n] : nodes)
                if (n->stream() && n->announced) snap.streams.push_back(streamInfo(*n));
            if (const Node* m = bySerial(master)) {
                snap.values.push_back({MasterNode, Property::MasterGain, m->volume});
                snap.values.push_back({MasterNode, Property::MasterMute, m->mute ? 1.0 : 0.0});
            }
            const uint64_t e = epoch;
            ready = true;
            backoff.reset();
            lastError.clear();
            post([e, snap](BackendEvents& ev) { ev.restarted(e, snap); });
        } else if (auto it = nodeSync.find(seq); it != nodeSync.end()) {
            const uint32_t nid = it->second;
            nodeSync.erase(it);
            auto n = nodes.find(nid);
            if (n == nodes.end() || !ready) return;
            Node& node = *n->second;
            if (waits(node)) wait(node);
            else announce(node);
        }
    }

    bool waits(const Node& n) const { return n.stream() && birthMs > 0 && !marked.count(n.serial); }

    void wait(Node& n) {
        n.unmarkedUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(birthMs);
        watchBirths();
    }

    // The hook has muted this one: from here on every write is AUD's.
    void mark(uint64_t serial) {
        marked.insert(serial);
        setMutes(callMics.mark(serial));  // a call's microphone: the state wanted, again on a new mark
        Node* n = bySerial(serial);
        if (n && n->unmarkedUntil != std::chrono::steady_clock::time_point{}) announce(*n);
    }

    void announce(Node& n) {
        n.announced = true;
        n.unmarkedUntil = {};
        if (!n.stream()) return chooseMaster(true);
        const uint64_t e = epoch;
        const StreamInfo info = streamInfo(n);
        post([e, info](BackendEvents& ev) { ev.appeared(e, info); });
    }

    // Nobody marked it in time: AUD has to know of it all the same, and mutes it itself.
    void watchBirths() {
        pw_loop* l = pw_thread_loop_get_loop(loop);
        if (!birth)
            birth = pw_loop_add_timer(l, [](void* data, uint64_t) {
                auto* self = static_cast<Impl*>(data);
                bool more = false;
                for (auto& [id, n] : self->nodes) {
                    if (n->unmarkedUntil == std::chrono::steady_clock::time_point{}) continue;
                    if (n->unmarkedUntil > std::chrono::steady_clock::now()) {
                        more = true;
                        continue;
                    }
                    if (self->unmarked)
                        self->post([report = self->unmarked, info = self->streamInfo(*n)](BackendEvents&) { report(info); });
                    self->announce(*n);
                }
                for (auto& [id, m] : self->mics) {  // a call's node that the hook has not marked: left alone, said once
                    if (m.unmarkedUntil == std::chrono::steady_clock::time_point{}) continue;
                    if (self->callMics.marked(id)) {
                        m.unmarkedUntil = {};
                    } else if (m.unmarkedUntil > std::chrono::steady_clock::now()) {
                        more = true;
                    } else {
                        m.unmarkedUntil = {};
                        if (self->unmarkedCall) self->post([report = self->unmarkedCall, name = m.name](BackendEvents&) { report(name); });
                    }
                }
                if (more) self->watchBirths();
            }, this);
        timespec t{0, 20 * 1000 * 1000};
        pw_loop_update_timer(l, birth, &t, nullptr, false);
    }

    // --- registry -----------------------------------------------------------

    void global(uint32_t id, const char* type, const spa_dict* props) {
        if (std::strcmp(type, PW_TYPE_INTERFACE_Client) == 0) {
            const char* uid = spa_dict_lookup(props, PW_KEY_SEC_UID);
            clientPeer[id] = {number(spa_dict_lookup(props, PW_KEY_SEC_PID)), uid && *uid ? uint32_t(number(uid)) : Nobody};
        } else if (std::strcmp(type, PW_TYPE_INTERFACE_Metadata) == 0) {
            const std::string called = text(spa_dict_lookup(props, PW_KEY_METADATA_NAME));
            if (called == "default" && !metadata) bindMetadata(id, metadata);
            if (called == "ivx-aud" && !marks) {
                bindMetadata(id, marks);
                if (marks && marksLost) reportMarks(true);
            }
        } else if (std::strcmp(type, PW_TYPE_INTERFACE_Device) == 0) {
            if (text(spa_dict_lookup(props, PW_KEY_DEVICE_API)) == "bluez5") bindCard(id);
        } else if (std::strcmp(type, PW_TYPE_INTERFACE_Node) == 0) {
            const std::string cls = text(spa_dict_lookup(props, PW_KEY_MEDIA_CLASS));
            const auto kind = CallMicrophones::kind(text(spa_dict_lookup(props, PW_KEY_NODE_NAME)), cls,
                                                    text(spa_dict_lookup(props, PW_KEY_MEDIA_ROLE)));
            if (kind != CallMicrophones::Kind::None) return bindMic(id, props);
            if (cls != StreamClass && cls != SinkClass) return;
            bindNode(id, props);
        }
    }

    void reportMarks(bool there) {
        marksLost = !there;
        if (marksChanged) post([report = marksChanged, there](BackendEvents&) { report(there); });
    }

    void globalRemove(uint32_t id) {
        clientPeer.erase(id);
        if (auto c = cards.find(id); c != cards.end()) {
            drop(*c->second);
            cards.erase(c);
        }
        if (auto m = mics.find(id); m != mics.end()) {
            pw_proxy_destroy(m->second.proxy);
            mics.erase(m);
            callMics.gone(id);
            return;
        }
        if (metadata && metadata->id == id) {
            drop(metadata);
            defaultSink.clear();
            chooseMaster(true);
        }
        if (marks && marks->id == id) {  // the session manager is gone; its next one marks new streams only
            drop(marks);
            reportMarks(false);
        }
        auto it = nodes.find(id);
        if (it == nodes.end()) return;
        marked.erase(it->second->serial);
        std::unique_ptr<Node> n = std::move(it->second);
        nodes.erase(it);
        const uint64_t e = epoch, serial = n->serial;
        if (n->stream()) {
            pending.erase({serial, Property::StreamGain});
            pending.erase({serial, Property::StreamMute});
            if (n->announced && ready) post([e, serial](BackendEvents& ev) { ev.gone(e, serial); });
        }
        destroy(*n);
        if (n->sink() && serial == master) chooseMaster(true);
    }

    void bindNode(uint32_t id, const spa_dict* props) {
        auto n = std::make_unique<Node>();
        n->impl = this;
        n->id = id;
        n->serial = number(spa_dict_lookup(props, PW_KEY_OBJECT_SERIAL));
        n->mediaClass = text(spa_dict_lookup(props, PW_KEY_MEDIA_CLASS));
        n->name = text(spa_dict_lookup(props, PW_KEY_NODE_NAME));
        n->priority = int(number(spa_dict_lookup(props, PW_KEY_PRIORITY_SESSION)));
        n->device = spa_dict_lookup(props, PW_KEY_DEVICE_ID) != nullptr;
        n->proxy = static_cast<pw_proxy*>(pw_registry_bind(registry, id, PW_TYPE_INTERFACE_Node, PW_VERSION_NODE, 0));
        if (!n->proxy) return;
        static const pw_proxy_events proxyEvents = [] {
            pw_proxy_events e{};
            e.version = PW_VERSION_PROXY_EVENTS;
            e.error = [](void* data, int seq, int res, const char* message) {
                auto* node = static_cast<Node*>(data);
                node->impl->nodeError(*node, seq, res, message);
            };
            return e;
        }();
        static const pw_node_events nodeEvents = [] {
            pw_node_events e{};
            e.version = PW_VERSION_NODE_EVENTS;
            e.info = [](void* data, const pw_node_info* info) {
                auto* node = static_cast<Node*>(data);
                node->impl->nodeInfo(*node, info);
            };
            e.param = [](void* data, int, uint32_t id, uint32_t, uint32_t, const spa_pod* param) {
                auto* node = static_cast<Node*>(data);
                if (id == SPA_PARAM_Props) node->impl->nodeProps(*node, param);
            };
            return e;
        }();
        pw_proxy_add_listener(n->proxy, &n->proxyListener, &proxyEvents, n.get());
        auto* node = reinterpret_cast<pw_node*>(n->proxy);
        pw_node_add_listener(node, &n->nodeListener, &nodeEvents, n.get());
        uint32_t ids[] = {SPA_PARAM_Props};
        pw_node_subscribe_params(node, ids, 1);
        nodeSync[pw_core_sync(core, PW_ID_CORE, 0)] = id;
        nodes[id] = std::move(n);
    }

    void destroy(Node& n) {
        if (!n.proxy) return;
        spa_hook_remove(&n.nodeListener);
        spa_hook_remove(&n.proxyListener);
        pw_proxy_destroy(n.proxy);
        n.proxy = nullptr;
    }

    static void drop(std::unique_ptr<Metadata>& m) {
        if (!m) return;
        spa_hook_remove(&m->listener);
        pw_proxy_destroy(m->proxy);
        m.reset();
    }

    static void drop(Card& c) {
        if (!c.proxy) return;
        spa_hook_remove(&c.listener);
        pw_proxy_destroy(c.proxy);
        c.proxy = nullptr;
    }

    void bindCard(uint32_t id) {
        auto c = std::make_unique<Card>();
        c->impl = this;
        c->proxy = static_cast<pw_proxy*>(pw_registry_bind(registry, id, PW_TYPE_INTERFACE_Device, PW_VERSION_DEVICE, 0));
        if (!c->proxy) return;
        static const pw_device_events events = [] {
            pw_device_events e{};
            e.version = PW_VERSION_DEVICE_EVENTS;
            e.param = [](void* data, int, uint32_t id, uint32_t, uint32_t, const spa_pod* param) {
                if (id != SPA_PARAM_EnumProfile || !param) return;
                int32_t index = -1;
                const char* name = nullptr;
                if (spa_pod_parse_object(param, SPA_TYPE_OBJECT_ParamProfile, nullptr, SPA_PARAM_PROFILE_index, SPA_POD_Int(&index),
                                         SPA_PARAM_PROFILE_name, SPA_POD_String(&name)) >= 0 && name)
                    static_cast<Card*>(data)->profiles[name] = index;
            };
            return e;
        }();
        auto* device = reinterpret_cast<pw_device*>(c->proxy);
        pw_device_add_listener(device, &c->listener, &events, c.get());
        uint32_t ids[] = {SPA_PARAM_EnumProfile};
        pw_device_subscribe_params(device, ids, 1);
        pw_device_enum_params(device, 0, SPA_PARAM_EnumProfile, 0, UINT32_MAX, nullptr);
        cards[id] = std::move(c);
    }

    void bindMic(uint32_t id, const spa_dict* props) {
        auto* proxy = static_cast<pw_proxy*>(pw_registry_bind(registry, id, PW_TYPE_INTERFACE_Node, PW_VERSION_NODE, 0));
        if (!proxy) return;
        mics[id] = {proxy, text(spa_dict_lookup(props, PW_KEY_NODE_NAME)), std::chrono::steady_clock::now() + UnmarkedCallWait};
        setMutes(callMics.appeared(id, number(spa_dict_lookup(props, PW_KEY_OBJECT_SERIAL))));
        if (!callMics.marked(id)) watchBirths();
    }

    // Props mute on each node, as the sets say: never a link.
    void setMutes(const CallMicrophones::Sets& sets) {
        for (const auto& [id, on] : sets) {
            const auto m = mics.find(id);
            if (m == mics.end()) continue;
            uint8_t buffer[128];
            spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof buffer);
            const auto* pod = static_cast<const spa_pod*>(
                spa_pod_builder_add_object(&b, SPA_TYPE_OBJECT_Props, SPA_PARAM_Props, SPA_PROP_mute, SPA_POD_Bool(on)));
            pw_node_set_param(reinterpret_cast<pw_node*>(m->second.proxy), SPA_PARAM_Props, 0, pod);
        }
    }

    CallCard::Outcome route(bool car) {
        if (cards.empty()) return CallCard::Outcome::NoCard;
        const std::string name = car ? carProfile : "off";
        for (auto& [id, c] : cards) {
            const auto p = c->profiles.find(name);
            if (p == c->profiles.end()) continue;
            uint8_t buffer[256];
            spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof buffer);
            const auto* pod = static_cast<const spa_pod*>(spa_pod_builder_add_object(
                &b, SPA_TYPE_OBJECT_ParamProfile, SPA_PARAM_Profile, SPA_PARAM_PROFILE_index, SPA_POD_Int(p->second),
                SPA_PARAM_PROFILE_save, SPA_POD_Bool(false)));
            pw_device_set_param(reinterpret_cast<pw_device*>(c->proxy), SPA_PARAM_Profile, 0, pod);
            return CallCard::Outcome::Done;
        }
        return CallCard::Outcome::Failed;
    }

    void bindMetadata(uint32_t id, std::unique_ptr<Metadata>& into) {
        auto m = std::make_unique<Metadata>();
        m->impl = this;
        m->id = id;
        m->marks = &into == &marks;
        m->proxy = static_cast<pw_proxy*>(pw_registry_bind(registry, id, PW_TYPE_INTERFACE_Metadata, PW_VERSION_METADATA, 0));
        if (!m->proxy) return;
        static const pw_metadata_events events = [] {
            pw_metadata_events e{};
            e.version = PW_VERSION_METADATA_EVENTS;
            e.property = [](void* data, uint32_t subject, const char* key, const char*, const char* value) -> int {
                auto* meta = static_cast<Metadata*>(data);
                if (meta->marks) {
                    if (key && value && std::strcmp(key, "muted") == 0) meta->impl->mark(number(value));
                } else if (subject == PW_ID_CORE && (!key || std::strcmp(key, "default.audio.sink") == 0))
                    meta->impl->setDefaultSink(value);
                return 0;
            };
            return e;
        }();
        pw_metadata_add_listener(reinterpret_cast<pw_metadata*>(m->proxy), &m->listener, &events, m.get());
        into = std::move(m);
    }

    // value: JSON such as {"name":"alsa_output.pci..."}; null clears.
    void setDefaultSink(const char* value) {
        std::string name;
        if (value) {
            const std::string v = value;
            const auto k = v.find("\"name\"");
            const auto a = k == std::string::npos ? k : v.find('"', v.find(':', k) + 1);
            const auto b = a == std::string::npos ? a : v.find('"', a + 1);
            if (b != std::string::npos) name = v.substr(a + 1, b - a - 1);
        }
        defaultSink = name;
        chooseMaster(true);
    }

    void chooseMaster(bool announce) {
        const Node* best = nullptr;
        for (auto& [id, n] : nodes) {
            if (!n->sink() || !n->announced) continue;
            if (!defaultSink.empty() && n->name == defaultSink) {  // the session manager's choice
                best = n.get();
                break;
            }
            if (n->internal) continue;
            if (!best || n->priority > best->priority || (n->priority == best->priority && n->serial < best->serial))
                best = n.get();
        }
        const uint64_t chosen = best ? best->serial : 0;
        if (chosen == master) return;
        master = chosen;
        pending.erase({MasterNode, Property::MasterGain});
        pending.erase({MasterNode, Property::MasterMute});
        if (!announce || !ready || !best) return;
        // A different sink is the master now: its values are what AUD sees.
        const uint64_t e = epoch;
        const PropertyValue gain{MasterNode, Property::MasterGain, best->volume};
        const PropertyValue mute{MasterNode, Property::MasterMute, best->mute ? 1.0 : 0.0};
        post([e, gain, mute](BackendEvents& ev) {
            ev.observed(e, gain);
            ev.observed(e, mute);
        });
    }

    // --- nodes --------------------------------------------------------------

    StreamInfo streamInfo(const Node& n) const {
        StreamInfo s = n.info;
        s.node = n.serial;
        const auto peer = clientPeer.find(n.client);
        if (peer != clientPeer.end()) s.pid = peer->second.pid, s.uid = peer->second.uid;
        s.unit = ownerOfProcess(s.pid, s.uid);
        s.gain = n.volume;
        s.muted = n.mute;
        return s;
    }

    Node* bySerial(uint64_t serial) {
        if (!serial) return nullptr;
        for (auto& [id, n] : nodes)
            if (n->serial == serial) return n.get();
        return nullptr;
    }

    void nodeInfo(Node& n, const pw_node_info* info) {
        if ((info->change_mask & PW_NODE_CHANGE_MASK_PROPS) && info->props) {
            const spa_dict* p = info->props;
            n.info.app = text(spa_dict_lookup(p, PW_KEY_APP_NAME));
            n.info.mediaRole = text(spa_dict_lookup(p, PW_KEY_MEDIA_ROLE));
            n.info.token = text(spa_dict_lookup(p, TokenKey));
            n.client = uint32_t(number(spa_dict_lookup(p, PW_KEY_CLIENT_ID)));
            if (const char* s = spa_dict_lookup(p, PW_KEY_OBJECT_SERIAL)) n.serial = number(s);
            n.internal = spa_dict_lookup(p, PW_KEY_NODE_LINK_GROUP) != nullptr;
        }
        if (info->change_mask & PW_NODE_CHANGE_MASK_STATE) {
            const bool running = info->state == PW_NODE_STATE_RUNNING;
            if (running != n.info.running) {
                n.info.running = running;
                if (n.stream() && n.announced && ready) {
                    const uint64_t e = epoch, serial = n.serial;
                    post([e, serial, running](BackendEvents& ev) { ev.running(e, serial, running); });
                }
            }
        }
    }

    void nodeProps(Node& n, const spa_pod* param) {
        if (!param || !spa_pod_is_object_type(param, SPA_TYPE_OBJECT_Props)) return;
        const auto* obj = reinterpret_cast<const spa_pod_object*>(param);
        const spa_pod_prop* prop;
        SPA_POD_OBJECT_FOREACH(obj, prop) {
            switch (prop->key) {
            case SPA_PROP_volume: {
                float f;
                if (spa_pod_get_float(&prop->value, &f) == 0) {
                    const bool first = !n.haveVolume;
                    n.haveVolume = true;
                    if (first || !same(f, n.volume)) {
                        n.volume = f;
                        changed(n, n.sink() ? Property::MasterGain : Property::StreamGain, f);
                    }
                }
                break;
            }
            case SPA_PROP_mute: {
                bool b;
                if (spa_pod_get_bool(&prop->value, &b) == 0) {
                    const bool first = !n.haveMute;
                    n.haveMute = true;
                    if (first || b != n.mute) {
                        n.mute = b;
                        changed(n, n.sink() ? Property::MasterMute : Property::StreamMute, b ? 1.0 : 0.0);
                    }
                }
                break;
            }
            case SPA_PROP_softMute:
                spa_pod_get_bool(&prop->value, &n.softMute);
                break;
            case SPA_PROP_channelVolumes: {
                float v[64];
                const uint32_t count = spa_pod_copy_array(&prop->value, SPA_TYPE_Float, v, 64);
                n.channelVolumes.assign(v, v + count);
                const double own = count ? *std::max_element(v, v + count) : 1.0;
                if (same(own, n.info.own)) break;
                n.info.own = own;
                if (n.stream() && !n.internal && n.announced && ready) {
                    const uint64_t e = epoch, serial = n.serial;
                    post([e, serial, own](BackendEvents& ev) { ev.ownVolume(e, serial, own); });
                }
                break;
            }
            default:
                break;
            }
        }
    }

    // A reported value: the confirmation of AUD's command, or another writer.
    void changed(Node& n, Property p, double value) {
        if (n.internal && plumbing) {
            const PlumbingNode state{n.serial, n.name, n.volume, n.mute};
            post([report = plumbing, state](BackendEvents&) { report(state); });
        }
        if (n.mediaClass == StreamClass && n.internal) return;  // not an application's stream
        const bool isMaster = n.sink();
        if (isMaster && n.serial != master) return;
        const uint64_t key = isMaster ? MasterNode : n.serial;
        const uint64_t e = epoch;
        auto it = pending.find({key, p});
        if (it != pending.end()) {
            if (!same(it->second.value, value)) return;  // an earlier value on its way
            const uint64_t request = it->second.request;
            pending.erase(it);
            post([e, request, value](BackendEvents& ev) { ev.applied(e, request, value); });
            return;
        }
        if (!n.announced || !ready) return;  // part of the snapshot or of appeared()
        const PropertyValue v{key, p, value};
        post([e, v](BackendEvents& ev) { ev.observed(e, v); });
    }

    void nodeError(Node& n, int seq, int res, const char* message) {
        const uint64_t key = n.sink() ? MasterNode : n.serial;
        for (auto it = pending.begin(); it != pending.end(); ++it) {
            if (it->first.first != key || it->second.seq != seq) continue;
            const uint64_t e = epoch, request = it->second.request;
            const std::string why = text(message) + " (" + spa_strerror(res) + ")";
            pending.erase(it);
            post([e, request, why](BackendEvents& ev) { ev.failed(e, request, why); });
            return;
        }
    }

    // --- commands -----------------------------------------------------------

    void apply(const Command& c) {
        if (c.epoch != epoch || !core || !ready) {
            ++staleCount;  // lost with its epoch, like a queued command at a restart
            return;
        }
        const bool masterProp = c.property == Property::MasterGain || c.property == Property::MasterMute;
        const uint64_t e = epoch, request = c.request;
        Node* n = nullptr;
        if (masterProp == (c.node == MasterNode)) n = masterProp ? bySerial(master) : bySerial(c.node);
        if (n && !masterProp && !n->stream()) n = nullptr;
        if (!n) {
            post([e, request](BackendEvents& ev) { ev.failed(e, request, "no such node"); });
            return;
        }
        const bool gain = c.property == Property::StreamGain || c.property == Property::MasterGain;
        const double value = gain ? c.value : (c.value > 0.5 ? 1.0 : 0.0);
        const std::pair<uint64_t, Property> key{c.node, c.property};
        const double current = gain ? n->volume : (n->mute ? 1.0 : 0.0);
        const bool known = gain ? n->haveVolume : n->haveMute;
        if (!pending.count(key) && known && same(current, value)) {
            // Already so: no Props event would come.
            post([e, request, value](BackendEvents& ev) { ev.applied(e, request, value); });
            return;
        }
        uint8_t buffer[256];
        spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof buffer);
        spa_pod_frame f;
        spa_pod_builder_push_object(&b, &f, SPA_TYPE_OBJECT_Props, SPA_PARAM_Props);
        if (gain) {
            spa_pod_builder_prop(&b, SPA_PROP_volume, 0);
            spa_pod_builder_float(&b, float(value));
        } else {
            spa_pod_builder_prop(&b, SPA_PROP_mute, 0);
            spa_pod_builder_bool(&b, value > 0.5);
            // A sound device gives its node the whole volume as channelVolumes, does
            // what it can in hardware and leaves the rest as softVolumes. A mute alone
            // makes the node apply channelVolumes instead: the volume twice, for good.
            // Any other node has no softVolumes to go by, so there it is left out.
            if (n->sink() && n->device) {
                spa_pod_builder_prop(&b, SPA_PROP_softMute, 0);
                spa_pod_builder_bool(&b, value > 0.5);
            }
        }
        auto* pod = static_cast<spa_pod*>(spa_pod_builder_pop(&b, &f));
        const int seq = pw_node_set_param(reinterpret_cast<pw_node*>(n->proxy), SPA_PARAM_Props, 0, pod);
        pending[key] = {request, value, seq};
    }
};

PipeWireBackend::PipeWireBackend(std::string remote) : impl_(std::make_unique<Impl>(*this, std::move(remote))) {
    pw_init(nullptr, nullptr);
}

PipeWireBackend::~PipeWireBackend() {
    if (impl_->loop) {
        pw_thread_loop_stop(impl_->loop);
        impl_->disconnect();
        if (impl_->birth) pw_loop_destroy_source(pw_thread_loop_get_loop(impl_->loop), impl_->birth);
        if (impl_->retry) pw_loop_destroy_source(pw_thread_loop_get_loop(impl_->loop), impl_->retry);
        if (impl_->context) pw_context_destroy(impl_->context);
        pw_thread_loop_destroy(impl_->loop);
    }
    pw_deinit();
}

void PipeWireBackend::onWake(std::function<void()> wake) { impl_->wake = std::move(wake); }

void PipeWireBackend::birthMute(int ms) { impl_->birthMs = ms; }

size_t PipeWireBackend::attempts() const { return impl_->attempts; }

void PipeWireBackend::onUnmarkedCall(std::function<void(const std::string&)> report) { impl_->unmarkedCall = std::move(report); }

void PipeWireBackend::onUnmarked(std::function<void(const StreamInfo&)> unmarked) { impl_->unmarked = std::move(unmarked); }

void PipeWireBackend::onMarks(std::function<void(bool)> changed) { impl_->marksChanged = std::move(changed); }

void PipeWireBackend::onPlumbing(std::function<void(const PlumbingNode&)> plumbing) { impl_->plumbing = std::move(plumbing); }

bool PipeWireBackend::start() {
    if (impl_->loop) return true;
    impl_->loop = pw_thread_loop_new("ivx-aud-pw", nullptr);
    if (!impl_->loop) {
        impl_->lastError = "cannot create the PipeWire thread loop";
        return false;
    }
    impl_->context = pw_context_new(pw_thread_loop_get_loop(impl_->loop), nullptr, 0);
    if (!impl_->context) {
        impl_->lastError = std::string("cannot create a PipeWire context: ") + std::strerror(errno);
        return false;
    }
    if (pw_thread_loop_start(impl_->loop) < 0) {
        impl_->lastError = "cannot start the PipeWire thread loop";
        return false;
    }
    pw_thread_loop_lock(impl_->loop);
    impl_->connect();
    pw_thread_loop_unlock(impl_->loop);
    return true;
}

CallCard::Outcome PipeWireBackend::route(bool car) {
    if (!impl_->loop) return CallCard::Outcome::NoCard;
    pw_thread_loop_lock(impl_->loop);
    const auto outcome = impl_->route(car);  // no cards while the daemon is away: disconnect() forgets them
    pw_thread_loop_unlock(impl_->loop);
    return outcome;
}

void PipeWireBackend::carProfile(std::string name) { impl_->carProfile = std::move(name); }

CallMute::Outcome PipeWireBackend::mute(bool on) {
    if (!impl_->loop) return CallMute::Outcome::Failed;
    pw_thread_loop_lock(impl_->loop);
    impl_->setMutes(impl_->callMics.want(on));  // none there yet: set when one comes
    pw_thread_loop_unlock(impl_->loop);
    return CallMute::Outcome::Done;
}

CallMute::Presence PipeWireBackend::present() {
    if (!impl_->loop) return CallMute::Presence::Unknown;
    pw_thread_loop_lock(impl_->loop);
    const auto p = !impl_->ready ? CallMute::Presence::Unknown : impl_->callMics.any() ? CallMute::Presence::Some : CallMute::Presence::None;
    pw_thread_loop_unlock(impl_->loop);
    return p;
}

void PipeWireBackend::apply(const Command& command) {
    if (!impl_->loop) {
        ++impl_->staleCount;
        return;
    }
    pw_thread_loop_lock(impl_->loop);
    impl_->apply(command);
    pw_thread_loop_unlock(impl_->loop);
}

size_t PipeWireBackend::pump() {
    std::deque<std::function<void(BackendEvents&)>> batch;
    {
        std::lock_guard<std::mutex> lock(impl_->queueMutex);
        batch.swap(impl_->queue);
    }
    if (events_)
        for (auto& event : batch) event(*events_);
    return batch.size();
}

uint64_t PipeWireBackend::epoch() const { return impl_->epoch; }
bool PipeWireBackend::connected() const { return impl_->ready; }
size_t PipeWireBackend::stale() const { return impl_->staleCount; }

std::string PipeWireBackend::error() const {
    if (!impl_->loop) return impl_->lastError;
    pw_thread_loop_lock(impl_->loop);
    std::string e = impl_->lastError;
    pw_thread_loop_unlock(impl_->loop);
    return e;
}

std::string PipeWireBackend::masterName() const {
    if (!impl_->loop) return {};
    pw_thread_loop_lock(impl_->loop);
    std::string name;
    if (const auto* n = impl_->bySerial(impl_->master)) name = n->name;
    pw_thread_loop_unlock(impl_->loop);
    return name;
}

bool PipeWireBackend::masterSoftMute() const {
    if (!impl_->loop) return false;
    pw_thread_loop_lock(impl_->loop);
    const auto* n = impl_->bySerial(impl_->master);
    const bool on = n && n->softMute;
    pw_thread_loop_unlock(impl_->loop);
    return on;
}

bool PipeWireBackend::masterIsDevice() const {
    if (!impl_->loop) return false;
    pw_thread_loop_lock(impl_->loop);
    const auto* n = impl_->bySerial(impl_->master);
    const bool device = n && n->device;
    pw_thread_loop_unlock(impl_->loop);
    return device;
}

std::vector<float> PipeWireBackend::channelVolumes(uint64_t node) const {
    if (!impl_->loop) return {};
    pw_thread_loop_lock(impl_->loop);
    std::vector<float> v;
    if (const auto* n = impl_->bySerial(node == MasterNode ? impl_->master : node)) v = n->channelVolumes;
    pw_thread_loop_unlock(impl_->loop);
    return v;
}

}  // namespace ivx::audio
