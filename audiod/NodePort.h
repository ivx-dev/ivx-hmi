#pragma once

#include "AudioService.h"
#include "CallCard.h"
#include "CallMute.h"
#include "node/AudioNode.h"
#include <QObject>
#include <atomic>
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
    bool listen(QString* error);
    // Where a call is heard: the card this service sets (README.md). None: a call's route is answered NoDevice.
    void callCard(CallCard* card) { card_ = card; }
    // A call's mute, the car's own side (README.md). Set at the start: unmuted, so no call begins muted.
    void callMute(CallMute* mute);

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
    };

    std::optional<PluginAnswer> asked(const PluginAsk& ask) override;  // the node's thread
    Heard heard(uint64_t begins, uint64_t ends) override;              // a second node's
    void gone(uint32_t plugin) override;                               // another one
    PluginAnswer answer(const PluginAsk& ask);
    PluginAnswer reply(const PluginAsk& ask);
    PluginAnswer request(Client& client, const PluginAsk& ask);
    std::string part(const PluginAsk& ask) const;
    PluginAnswer route(Client& client, const PluginAsk& ask);
    PluginAnswer mute(Client& client, const PluginAsk& ask);
    void settle();  // a mute ends with its turn
    std::unique_ptr<Teller> teller(Client& client);
    void leave(std::unique_ptr<Teller> teller);
    void drop(uint32_t plugin, const QString& why);
    void focus(const FocusEvent& event);

    AudioService& service_;
    const std::map<uint32_t, QString> plugins_;
    const std::string seatFile_;
    std::map<uint32_t, Client> clients_;            // by plugin
    std::set<uint32_t> before_;  // of these the process before is still to leave the name table
    std::vector<std::unique_ptr<Teller>> leaving_;  // closed; their last message may be under way
    uint64_t next_ = 0;
    std::atomic<bool> closing_ = false;
    std::unique_ptr<AudioNode> node_;
    CallCard* card_ = nullptr;
    CallMute* mute_ = nullptr;
    struct Muting {
        uint32_t plugin = 0;
        StreamId stream = 0;  // the Call part whose turn the mute lasts for
    };
    std::optional<Muting> muting_;
};

}  // namespace ivx::audio
