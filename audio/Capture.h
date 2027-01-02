#pragma once

// Who may hear the cabin's microphone, and what for (IVX-AUD 9). Apart from playback focus: neither gives the other.
// Policy only: it opens nothing. What opens and closes a route is behind `Microphone`; a grant counts when that has said
// that the route is open, and a route that was taken away counts as open until it has said that it is closed.
// ivx-audiod has it behind --audio-capture, off in every image.

#include "Audio.h"

#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace ivx::audio {

enum class Purpose {
    Wake,       // hears whether her name is said
    Speech,     // what is said to an assistant
    BargeIn,    // whether somebody speaks while she does
    Call,       // the telephone's
    Recording,  // anything else, a page's too: nobody has it by default
};

enum class Refusal {
    None, UnknownApp, NotAllowed, Muted, NoDevice, InCall, NoCall, InUse, NotActivated, NotReady,
    TakenByCall, TakenByMute, DeviceGone, OwnerGone, Released, Failed,
};

using RouteId = uint64_t;

// What opens and closes a route. Each command is answered later, or never.
struct Microphone {
    virtual ~Microphone() = default;
    virtual void open(RouteId route, const std::string& app) = 0;
    virtual void close(RouteId route) = 0;
    virtual void closeAll() = 0;  // whatever an earlier process of ours has left open
};

struct CaptureConfig {
    // By trusted registration, never by what a caller says of itself.
    std::map<std::string, std::set<Purpose>> allowed;
    // Who hears without being turned to first: Nina, for her name. A mute or the loss of the device takes that too: then
    // this one needs a fresh turning to, and neither its restart nor ours is one (`kept`). After a call that is over she
    // hears for her name again, and for what is said to her only once turned to (her name is that).
    std::set<std::string> standing;
    bool bargeIn = false;  // only where the echo is known to be cancelled
    Millis confirm = 500;  // a route that has not answered by then has failed, to open or to close
};

struct CaptureEvent {
    enum { Granted, Ended, CallOver } what = Granted;  // CallOver: app may ask for `Wake` again
    RouteId route = 0;
    std::string app;
    Purpose purpose = Purpose::Wake;
    Refusal why = Refusal::None;
};

// What is so, for the sign on the screen: not what was asked for.
struct CaptureState {
    bool device = false, muted = false;
    std::set<std::string> hearing;  // who has an open route, also one that has not closed yet
    std::set<std::string> activated;  // who may ask as it is
    bool stuck = false;             // a route did not close in time: the call's stays shut
    bool operator==(const CaptureState& o) const {
        return device == o.device && muted == o.muted && hearing == o.hearing && activated == o.activated && stuck == o.stuck;
    }
};

class Capture {
public:
    struct Answer { RouteId route = 0; Refusal why = Refusal::None; };  // a route: it is being opened, not open
    using Sink = std::function<void(const CaptureEvent&)>;

    // What outlives this process. `asleep`: who may hear for the name again after a call that is over.
    struct Kept {
        bool muted = false;
        std::set<std::string> activated, asleep;
        bool operator==(const Kept& o) const { return muted == o.muted && activated == o.activated && asleep == o.asleep; }
    };

    // `kept`: from the one before; none at the first start.
    Capture(CaptureConfig config, Microphone& microphone, const Clock& clock, Sink sink, std::optional<Kept> kept = {});

    // The person has turned to this one, by her name, a tap or its key: what a trusted input says, not the app itself.
    // It holds until a call, a mute or the loss of the device takes the microphone; then it needs a fresh one (but for
    // the standing one's name after a call).
    Refusal activated(const std::string& app);  // None: it holds

    Answer request(const std::string& app, Purpose purpose, const std::string& call = {});
    void release(const std::string& app, RouteId route);
    void gone(const std::string& app);  // its process is away

    // `ended`: with `None`, that somebody has said the call is over. False when only the one who told of it is gone:
    // then nobody knows that it is over, and nobody hears again without being turned to.
    void call(CallPhase phase, const std::string& id = {}, bool ended = true);
    void mute(bool on);     // the person's switch; clearing it gives nobody anything back
    void device(bool there);
    void lost();            // the sound's services are away, every route with them; `allClosed` says that they are back
    void tick();

    // The microphone's answers. One for a route that is not wanted any more is closed again.
    void opened(RouteId route);
    void closed(RouteId route);
    void allClosed();

    const CaptureState& state() const { return state_; }
    // While a call is on, nobody is kept as asleep: a restart in the middle of it must not open her ear.
    Kept kept() const { return {state_.muted, state_.activated, phase_ == CallPhase::None ? asleep_ : std::set<std::string>()}; }

private:
    struct Route {
        std::string app;
        Purpose purpose;
        enum { Waiting, Opening, Open, Closing, Stuck } at = Opening;  // Waiting: the call's, until the others are closed
        Millis since = 0;
    };
    Refusal may(const std::string& app, Purpose purpose, const std::string& call) const;
    void end(RouteId id, Refusal why);
    void take(Refusal why, bool callToo);
    void advance();  // the call's turn, and what the screen is told

    CaptureConfig config_;
    Microphone& microphone_;
    const Clock& clock_;
    Sink sink_;
    std::map<RouteId, Route> routes_;
    std::set<std::string> activated_;
    std::set<std::string> asleep_;  // standing ones that a call took: `Wake` only
    CallPhase phase_ = CallPhase::None;
    std::string call_;
    bool ready_ = false;  // what was left open before us is closed
    RouteId last_ = 0;
    CaptureState state_;
};

}  // namespace ivx::audio
