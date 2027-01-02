#pragma once

#include "AudioService.h"
#include "CallCard.h"
#include "CallMute.h"
#include "CaptureService.h"
#include "node/AudioNode.h"
#include <QObject>
#include <QTimer>
#include <atomic>
#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <vector>

namespace ivx::audio {

// ivx-audiod's port for plugins that are Theia nodes (README.md), beside the
// socket. A request names the plugin's id and the start of its process; that
// process is the client. Its leases end when its address leaves TIPC's name
// table, when another start of the plugin asks, or when it cannot be told.
class NodePort : public QObject, private AudioNode::Host {
public:
    // `plugins`: the installed ones that may ask, by id. `seatFile`: what stands in for a microphone that knows where a
    // voice comes from (README.md); empty: nothing does, and no seat is ever determined.
    NodePort(AudioService& service, std::map<uint32_t, QString> plugins, std::string seatFile = {}, QObject* parent = nullptr);
    ~NodePort() override;
    // What the microphone array heard a voice from, between two moments of CLOCK_MONOTONIC in ms (README.md); before listen,
    // and called on the node's threads. None: no array says it.
    using Directions = std::function<std::vector<Heard::Reading>(uint64_t begins, uint64_t ends)>;
    void directions(Directions from) { directions_ = std::move(from); }
    bool listen(QString* error);
    // Where a call is heard: the card this service sets (README.md). None: a call's route is answered NoDevice.
    void callCard(CallCard* card) { card_ = card; }
    // Who decides about the microphone: told of a ring and a call (Phase). None (the switch off): the phase is answered and
    // in the snapshot, and no more.
    void capture(CaptureService* capture) { capture_ = capture; }
    // A call's mute, the car's own side (README.md). `folder`: where a marker says, over this service's restart, that a
    // call is muted (the port's folder, which the unit keeps over a restart); empty: none is kept. A call's microphone is
    // born muted, and stays so while no Call turn is granted; with a turn, the holder's state (unmuted unless it said on).
    // A marker at the start keeps it muted, also with a turn, until the Call holder says, or no turn within 10 s, or no
    // call's microphone (fail closed: the driver is never heard who believes they are muted).
    void callMute(CallMute* mute, std::string folder = {});

private:
    struct Client {
        uint64_t id = 0;  // towards the policy; never reused
        uint32_t plugin = 0;
        std::string start;
        std::unique_ptr<Teller> teller;
        uint64_t telling = 0;  // which teller: a word about an earlier one is old
        std::map<std::string, Registered> streams;  // by service name
        std::map<LeaseId, std::string> leases;      // lease -> token, the most recent ones
        std::optional<FocusEvent> last;             // told, or on its way
        CallPhase phase = CallPhase::None;          // of its link with the phone, as it told
        uint64_t link = 0, revision = 0;            // the revision of the last phase taken
    };

    std::optional<PluginAnswer> asked(const PluginAsk& ask) override;  // the node's thread
    Heard heard(uint64_t begins, uint64_t ends) override;              // a second node's
    void gone(uint32_t plugin) override;                               // another one
    PluginAnswer answer(const PluginAsk& ask);
    PluginAnswer reply(const PluginAsk& ask);
    PluginAnswer request(Client& client, const PluginAsk& ask);
    std::string part(const PluginAsk& ask) const;
    Client& client(const PluginAsk& ask);
    PluginAnswer phase(const PluginAsk& ask);
    PluginAnswer refusedPhase(uint32_t plugin, Reason why);
    void phases(bool told = true);  // the strongest phase of all tellers, to who needs it; told false: a teller is gone
    PluginAnswer route(Client& client, const PluginAsk& ask);
    PluginAnswer mute(Client& client, const PluginAsk& ask);
    void settle();  // a mute ends with its turn
    bool callGranted() const;
    CallMute::Outcome apply();  // the state wanted, to the graph when it changes
    void look();    // a mute kept over a restart: its 10 s, and whether a call's microphone is left
    void unkeep(const QString& why);
    void mark(bool on);  // the marker that outlives this process
    std::unique_ptr<Teller> teller(Client& client);
    void leave(std::unique_ptr<Teller> teller);
    void drop(uint32_t plugin, const QString& why);
    void focus(const FocusEvent& event);

    AudioService& service_;
    const std::map<uint32_t, QString> plugins_;
    const std::string seatFile_;
    Directions directions_;
    std::map<uint32_t, Client> clients_;            // by plugin
    std::set<uint32_t> before_;  // of these the process before is still to leave the name table
    std::vector<std::unique_ptr<Teller>> leaving_;  // closed; their last message may be under way
    uint64_t next_ = 0;
    std::atomic<bool> closing_ = false;
    std::unique_ptr<AudioNode> node_;
    CallCard* card_ = nullptr;
    CallMute* mute_ = nullptr;
    CaptureService* capture_ = nullptr;
    CallPhase phase_ = CallPhase::None;
    std::string call_;
    uint64_t phasesRefused_ = 0;
    struct Muting {
        uint32_t plugin = 0;
        StreamId stream = 0;  // the Call part whose turn the mute lasts for
    };
    std::optional<Muting> muting_;
    std::string folder_, marker_;
    struct Kept {  // a mute the service before this one had
        std::optional<Muting> holder;               // the Call part that took its turn again; it says, or gives it back
        std::chrono::steady_clock::time_point until;  // without one by then: ended
    };
    std::optional<Kept> kept_;
    std::optional<bool> applied_;  // what the graph was told last
    QTimer keeping_;
};

}  // namespace ivx::audio
