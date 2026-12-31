#pragma once

#include "Attach.h"
#include "lib/nina_intents_codecs.hh"

#include <chrono>
#include <functional>
#include <optional>
#include <set>

namespace ivx::plugin {

// What a plugin asks of Nina for the person: an action on a subject of its plugin.yaml's `intents:` (protocol/INTENTS.md). For the
// plugin's process, its presenter: what a press on its card means is its to know, and the intent is all that goes to her.
//
// It asks on a thread of its own: a plugin never waits for her. Her state comes by her event, which the plugin's node receives
// (`receiver intents requires IntentsEvents`): it joins the event's group (pg_join<IntentsState>), then says joined(), for what
// was told before, and gives each to told().
class Intents {
public:
    struct Now {
        bool able = false;                // she is there and can be asked
        std::string action, subject, id;  // what she does for an intent of this plugin; empty: nothing
        std::set<std::string> lacks;      // its actions that need another plugin's tool, which is not in the car now
        std::string refused;              // why the last intent was not taken, for the person; for a few seconds
        bool offers(const std::string& a) const { return able && !lacks.count(a); }
        bool operator==(const Now& o) const {
            return able == o.able && action == o.action && subject == o.subject && id == o.id && lacks == o.lacks && refused == o.refused;
        }
    };

    // changed: now() is another. On a thread of this, or on told()'s.
    Intents(Identity me, std::function<void()> changed);
    ~Intents();

    // Asks her, and returns at once. Of what she does already it is her stop. One waits at most: it is a person's wish, and no queue.
    void send(const std::string& action, const std::string& subject, const std::string& id = {}, const std::string& text = {});
    // The plugin's page is before the person and shows this, by default what `intents.page` names; left(): it is no more.
    void showing(const std::string& subject = {}, const std::string& id = {});
    void left();
    void joined();
    void told(const system_nina_intents_IntentsState& state);
    Now now() const;

private:
    void run();
    void refuse(const std::string& why);
    void show(const system_nina_intents_IntentShown& page);

    const Identity me_;
    const std::function<void()> change_;
    ::theia::runtime::TipcTopology there_;
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    Now now_;
    std::optional<system_nina_intents_Intent> wish_;
    std::optional<system_nina_intents_IntentShown> page_;  // still to be told
    system_nina_intents_IntentShown front_{};              // as told last: a new process of hers hears it again
    std::optional<bool> came_;
    std::chrono::steady_clock::time_point until_{};        // of now_.refused
    bool stop_ = false;
    std::thread thread_;
};

}  // namespace ivx::plugin
