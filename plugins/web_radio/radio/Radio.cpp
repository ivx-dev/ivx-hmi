#include "Radio.h"

#include "Backoff.h"
#include "Directory.h"

#include <algorithm>
#include <utility>

namespace ivx::radio {

Radio::Radio(Player& player, Audio& audio, Clock clock, std::function<void(const State&)> told,
             std::vector<Station> list)
    : player_(player), audio_(audio), clock_(std::move(clock)), told_(std::move(told)), list_(std::move(list)), own_(list_.size()) {
    // The player outlives this process: it may still play what an earlier one began.
    player_.stop();
}

void Radio::changed() {
    state_.before = state_.station.empty() || state_.station == heard_ ? prior_ : heard_;
    ++state_.revision;
    told_(state_);
}

void Radio::choose(const Station& s, Phase phase) {
    state_.phase = phase;
    if (phase != Phase::Waiting) state_.waits = Waits::Nothing;
    state_.station = s.id;
    state_.name = s.name;
}

// Nothing plays from here on, whatever the reason: the player is told so, the
// turn is given back, and the person's wish is over.
Answer Radio::end(Problem why, std::string about) {
    const std::string was = state_.station;
    player_.stop();
    if (turn_ != Turn::None) {
        audio_.intent(Intent::Stopped);
        audio_.release(lease_);
    }
    turn_ = Turn::None;
    lease_ = 0;
    asked_ = false;
    seek_.reset();
    gone_.reset();
    rests_.reset();
    state_.phase = Phase::Stopped;
    state_.waits = Waits::Nothing;
    state_.station.clear();
    state_.name.clear();
    state_.wanted = false;
    state_.problem = why;
    state_.about = std::move(about);
    resumeEnds(why);
    if (state_.problem == why && stationsOwn(why)) lookForNet(was);
    changed();
    return {why == Problem::None ? Reason::Ok : Reason::Refused, why};
}

bool Radio::stationsOwn(Problem why) {
    return why == Problem::DidNotPlay || why == Problem::StoppedAtOnce || why == Problem::NoSound || why == Problem::StoppedPlaying ||
           why == Problem::WentQuiet;
}

void Radio::lookForNet(const std::string& station) {
    const Station* s = find(list_, station);
    if (!askNet_ || !s || !outside(s->url) || netAsked_) return;  // one of the car's own sources: not the internet's
    netFor_ = station;
    netAsked_ = clock_();
    asideAsked_.clear();
    askNet_();
}

void Radio::reached(bool there) {
    if (!netAsked_) return;  // late: it was taken as no answer
    netAsked_.reset();
    if (there) {
        if (offline_.empty()) return;  // the directory answers: the station's own trouble, its own words
        const std::string id = std::exchange(offline_, {});
        netAt_.reset();
        resume(id);  // quietly, as after a crash: the net may need a moment more
        return;
    }
    if (offline_.empty()) {
        const bool stopped = state_.phase == Phase::Stopped;
        if (state_.phase == Phase::Playing) return;  // the next one the radio went on to plays: the net is there
        if (stopped && !stationsOwn(state_.problem) && state_.problem != Problem::NoOtherStation) return;
        for (const auto& id : asideAsked_) aside_.erase(id);  // no fault of theirs
        aside_.erase(netFor_);
        offline_ = netFor_;
        const Station* s = find(list_, offline_);
        if (!stopped) {
            end(Problem::NoInternet, s ? s->name : std::string());  // it went on to the next: none plays without the net
        } else {
            state_.problem = Problem::NoInternet;
            state_.about = s ? s->name : std::string();  // the one it began with, also after "no other station"
            changed();
        }
    }
    netAt_ = clock_() + NetAgain;
}

// What a resume() does when the station ends: tried again soon while its time lasts, then shown stopped; quietly, both.
void Radio::resumeEnds(Problem why) {
    if (!resuming_) return;
    if (!stationsOwn(why)) {
        resuming_.reset(), resumeAt_.reset();
        return;
    }
    const Station* s = find(list_, resumed_);
    state_.station = resumed_;
    state_.name = s ? s->name : std::string();
    state_.problem = Problem::None;
    state_.about.clear();
    aside_.erase(resumed_);  // it is no fault of the station's that the network is not there yet
    if (clock_() - *resuming_ < ResumeFor) resumeAt_ = clock_() + ivx::net::retryWaitMs(++resumeFailures_);
    else resuming_.reset(), resumeAt_.reset();
}

Answer Radio::resume(std::string_view id) {
    if (!find(list_, id)) return {Reason::NoSuch, Problem::NoSuchStation};  // gone: never looked for by its id
    const auto began = resuming_.value_or(clock_());
    const int failures = resumeFailures_;
    const auto a = play(id);
    if (a.reason != Reason::Ok) return a;
    resuming_ = began, resumed_ = std::string(id), resumeFailures_ = failures;
    return a;
}

// The turn, asked for when there is none. Something: it is not to be had, and this is the end.
std::optional<Answer> Radio::askTurn() {
    if (turn_ == Turn::None && !gone_) {
        const auto asked = audio_.request();
        if (!asked.answered) return end(Problem::AudioNoAnswer);
        if (asked.state == Lease::Denied) return end(Problem::OtherSource);
        lease_ = asked.lease;
        revision_ = 0;
        renewed_ = clock_();
        turn_ = Turn::Asked;
        state_.waits = asked.state == Lease::Delayed ? Waits::OtherSound : Waits::Turn;
    }
    return std::nullopt;
}

Answer Radio::seek(std::string_view words) {
    // One that was looked for already: what sounded before it is still what sounds.
    const std::string was = seek_ ? seek_->was : state_.station;
    const bool sounds = seek_ ? seek_->sounds : state_.phase == Phase::Playing;
    state_.wanted = true;
    state_.problem = Problem::None;
    state_.about.clear();
    pick_ = true;
    tried_ = 0;
    if (gone_) gone_ = clock_();
    if (const auto no = askTurn()) return *no;
    rests_.reset();
    asked_ = false;
    seek_ = Seek{++seeks_, std::string(words), was, sounds, clock_()};
    state_.phase = turn_ == Turn::Mine ? Phase::Starting : turn_ == Turn::Suspended ? Phase::Paused : Phase::Waiting;
    if (state_.phase != Phase::Waiting) state_.waits = Waits::Nothing;
    state_.station.clear();
    state_.name = words;
    changed();
    askDirectory_(seek_->number, seek_->words);
    return {};
}

void Radio::sought(uint64_t seek, const std::optional<std::vector<Station>>& directory) {
    if (!seek_ || seek_->number != seek) return;  // ended by now, or another is looked for
    if (!directory) return seekEnds(Problem::NoInternet);
    if (directory->empty()) return seekEnds(Problem::NoSuchStation);
    const Station& first = directory->front();
    state_.station = seek_->was;  // it is not the one that goes when the list is full
    const auto had = std::find_if(list_.begin(), list_.end(), [&](const auto& o) { return same(o, first); });
    const Station* s = had != list_.end() ? &*had : add(first);
    if (!s) {
        state_.station.clear();
        return seekEnds(Problem::NoSuchStation);
    }
    seek_.reset();
    if (turn_ == Turn::Mine) return void(begin(*s));
    choose(*s, state_.phase);
    changed();
}

// The search is over, and nothing of it plays.
void Radio::seekEnds(Problem why) {
    const Seek seek = *std::exchange(seek_, std::nullopt);
    const std::string about = why == Problem::None ? std::string() : seek.words;
    const Station* s = find(list_, seek.was);
    if (!s) return void(end(why, about));
    state_.problem = why, state_.about = about;
    if (turn_ == Turn::Mine && !seek.sounds) return void(begin(*s));  // it was stopped meanwhile, or not heard yet
    choose(*s, turn_ == Turn::Mine ? Phase::Playing : state_.phase);
    if (turn_ == Turn::Mine) {  // looked at from now on, as one that began just now
        since_ = clock_();
        asked_ = false;
        quiet_ = 0;
        elapsed_.reset();
    }
    changed();
}

Answer Radio::play(std::string_view words) {
    resuming_.reset(), resumeAt_.reset(), resumeFailures_ = 0;
    offline_.clear(), netAt_.reset(), netAsked_.reset();
    if (words.find_first_not_of(" \t\r\n") == words.npos) return {Reason::Invalid, Problem::NoSuchStation};
    const Station* s = known(words);
    if (!s) {
        const bool listed = std::any_of(results_.begin(), results_.end(), [&](const auto& r) { return r.id == words; });  // and no room for it
        if (askDirectory_ && !listed && !telling(words).empty()) return seek(words);
        return {Reason::NoSuch, Problem::NoSuchStation};
    }
    seek_.reset();
    state_.wanted = true;
    state_.problem = Problem::None;
    state_.about.clear();
    pick_ = true;
    tried_ = 0;
    if (gone_) gone_ = clock_();  // the wait for the service goes on, for this station
    if (const auto no = askTurn()) return *no;
    if (turn_ == Turn::Mine) return begin(*s);
    // Not its turn (yet, or for the moment): this is what will play then.
    choose(*s, turn_ == Turn::Suspended ? Phase::Paused : Phase::Waiting);
    changed();
    return {};
}

Answer Radio::next() {
    resuming_.reset(), resumeAt_.reset();
    offline_.clear(), netAt_.reset(), netAsked_.reset();
    if (state_.phase == Phase::Stopped) return {Reason::Refused, Problem::NothingPlays};
    if (seek_) state_.station = seek_->was, seek_.reset();  // on from the one before the search
    left_ = state_.station;
    const Station* s = following();
    // Nothing to change to, and nothing that plays: it waits on for what was asked.
    if (!s && turn_ != Turn::Mine) return {Reason::Refused, Problem::NoOtherStation};
    if (!s) return end(Problem::NoOtherStation);
    pick_ = false;
    tried_ = 0;
    state_.wanted = true;
    state_.problem = Problem::None;
    state_.about.clear();
    if (turn_ == Turn::Mine) return begin(*s);
    choose(*s, state_.phase);
    changed();
    return {};
}

Answer Radio::stop() {  // also the end of a resume, and of a wait for the net: it is no station's trouble
    offline_.clear(), netAt_.reset(), netAsked_.reset();
    return end(Problem::None);
}

Answer Radio::like(std::string_view words, bool on) {
    if (words.find_first_not_of(" \t\r\n") == words.npos) return {Reason::Invalid, Problem::NoSuchStation};
    const Station* s = known(words);
    if (!s) return {Reason::NoSuch, Problem::NoSuchStation};
    const auto before = state_.liked;
    const auto at = std::find(state_.liked.begin(), state_.liked.end(), s->id);
    if ((at != state_.liked.end()) == on) return {};
    if (on) state_.liked.push_back(s->id);
    else state_.liked.erase(at);
    if (!keep_(state_)) {
        state_.liked = before;
        return {Reason::Refused, Problem::NotKept};
    }
    changed();
    return {};
}

// One of the radio's stations; or one that was found, which is then one of them. Null, too, when no other can go for it.
const Station* Radio::known(std::string_view words) {
    if (const Station* s = find(list_, words)) return s;
    const auto at = std::find_if(results_.begin(), results_.end(), [&](const auto& s) { return s.id == words; });
    return at == results_.end() ? nullptr : add(*at);
}

// A found station among the radio's. Null when the list is full and none can go for it.
const Station* Radio::add(const Station& s) {
    if (list_.size() >= MostStations) {
        size_t goes = 0, longest = 0;
        for (size_t i = own_; i < list_.size(); ++i) {
            const auto& id = list_[i].id;
            if (id == state_.station || (seek_ && id == seek_->was) || id == heard_ || id == prior_ || std::count(state_.liked.begin(), state_.liked.end(), id)) continue;
            const size_t ago = size_t(std::find(state_.lately.begin(), state_.lately.end(), id) - state_.lately.begin()) + 1;
            if (ago > longest) longest = ago, goes = i;
        }
        if (!goes) return nullptr;
        auto& l = state_.lately;
        l.erase(std::remove(l.begin(), l.end(), list_[goes].id), l.end());
        list_.erase(list_.begin() + long(goes));
    }
    list_.push_back(s);
    return &list_.back();
}

bool Radio::search(std::string_view name) {
    state_.query = name;
    const bool asks = !telling(name).empty();
    if (asks && seek_) seekEnds(Problem::None);  // the person looks for one by hand: hers is over
    state_.search = asks ? Search::Searching : Search::None;
    if (!asks) results_.clear();
    changed();
    return asks;
}

void Radio::found(std::string_view name, const std::optional<std::vector<Station>>& directory) {
    if (state_.search != Search::Searching || state_.query != name) return;  // another is looked for by now
    results_.clear();
    for (const auto& s : list_)
        if (called(s, name)) results_.push_back(s);
    if (directory)
        for (const auto& s : *directory)
            if (std::none_of(results_.begin(), results_.end(), [&](const auto& o) { return same(o, s); })) results_.push_back(s);
    if (results_.size() > MostFound) results_.resize(MostFound);
    state_.search = directory ? Search::Done : Search::Offline;
    changed();
}

void Radio::remembers(const std::vector<Station>& found, const std::vector<std::string>& liked,
                      const std::vector<std::string>& lately, std::function<bool(const State&)> keep) {
    for (const auto& s : found)
        if (list_.size() < MostStations && !find(list_, s.id)) list_.push_back(s);
    const auto take = [&](std::vector<std::string>& to, const std::vector<std::string>& from) {
        to.clear();
        for (const auto& id : from)
            if (std::any_of(list_.begin(), list_.end(), [&](const auto& s) { return s.id == id; }) && std::find(to.begin(), to.end(), id) == to.end())
                to.push_back(id);
    };
    take(state_.liked, liked);
    take(state_.lately, lately);
    keep_ = std::move(keep);
}

// The station that follows this one in the list, in a circle.
const Station* Radio::following() const {
    size_t at = 0;
    for (size_t i = 0; i < list_.size(); ++i)
        if (list_[i].id == state_.station) at = i + 1;
    for (size_t k = 0; k < list_.size(); ++k) {
        const auto& s = list_[(at + k) % list_.size()];
        if (!aside(s) && s.id != left_) return &s;
    }
    return nullptr;
}

Answer Radio::begin(const Station& s) {
    ++tried_;
    rests_.reset();
    second_ = false;
    if (state_.phase == Phase::Starting || state_.phase == Phase::Playing) audio_.intent(Intent::SourceChanged);
    const auto taken = player_.play(s.url, ++start_);
    if (taken == Player::NotReachable) return end(Problem::PlayerNotReachable);
    if (taken == Player::BadAddress) return end(Problem::DidNotPlay, s.name);
    choose(s, Phase::Starting);
    since_ = clock_();
    asked_ = false;
    quiet_ = 0;
    elapsed_.reset();
    // What the person wants, and so before a sound is heard: a call that pauses the
    // radio in between would else find no wish to go on, and end it.
    audio_.intent(Intent::Playing);
    changed();
    return {};
}

// The audio service went while the turn was the radio's: whoever comes next is asked for it.
void Radio::comeBack() {
    if (clock_() - *gone_ >= Return) return void(end(Problem::AudioGone));
    if (turn_ != Turn::None) return;  // asked, and not answered yet
    const auto asked = audio_.request();
    if (!asked.answered) return;
    if (asked.state == Lease::Denied) return void(end(Problem::OtherSource));
    lease_ = asked.lease;
    revision_ = 0;
    renewed_ = clock_();
    turn_ = Turn::Asked;
    waits(asked.state);
}

// Of a turn that is asked: what the audio service says of it.
void Radio::waits(Lease told) {
    if (turn_ != Turn::Asked) return;
    // Until it has given the turn once, a service that has just begun may have no sound yet.
    const Waits now = told == Lease::Delayed ? Waits::OtherSound : gone_ ? Waits::CarsSound : Waits::Turn;
    if (std::exchange(state_.waits, now) != now) changed();
}

void Radio::tick() {
    const auto now = clock_();
    if (netAsked_ && now - *netAsked_ >= NetWait) reached(false);  // not answered in time: not there
    if (netAt_ && now >= *netAt_ && !netAsked_ && askNet_) {
        netAt_.reset();
        netAsked_ = now;
        askNet_();
    }
    if (resuming_ && state_.phase == Phase::Playing) resuming_.reset(), resumeAt_.reset();
    if (resumeAt_ && now >= *resumeAt_ && state_.phase == Phase::Stopped) {
        resumeAt_.reset();
        resume(resumed_);
        return;
    }
    if (seek_ && now - seek_->since >= SeekWait) return seekEnds(Problem::NoInternet);
    if (gone_) return comeBack();
    if (rests_ && now >= *rests_) {
        --tried_;  // the same station
        if (const Station* s = find(list_, state_.station)) begin(*s);
        second_ = true;
        return;
    }
    if (turn_ != Turn::None && now - renewed_ >= Renew) {
        renewed_ = now;
        if (!audio_.renew(lease_)) {
            end(Problem::TurnRanOut);
            return;
        }
    }
    if (seek_) return;  // nothing new was told the player: there is nothing to ask it
    if (state_.phase == Phase::Starting && !rests_) {
        if (asked_ && now - since_ >= Settle) {
            end(Problem::PlayerNoAnswer);
        } else if (!asked_) {
            asked_ = true;
            player_.read(start_);
        }
    } else if (state_.phase == Phase::Playing && now - since_ >= Watch) {
        if (asked_) {  // not one word since the last look
            end(Problem::PlayerNoAnswer);
            return;
        }
        since_ = now;
        asked_ = true;
        player_.read(start_);
    }
}

void Radio::heard(const Reading& r) {
    // An answer about an earlier station, or after the end, says nothing of now.
    if (r.start != start_ || rests_ || seek_ || (state_.phase != Phase::Starting && state_.phase != Phase::Playing)) return;
    if (r.what == Reading::NotReachable) return void(end(Problem::PlayerNotReachable));
    if (r.what == Reading::Refused) return void(end(Problem::PlayerRefused));
    const auto now = clock_();
    asked_ = false;
    // A player that began anew plays nothing, and that is not the station's fault.
    if (r.fresh && !r.playing) return void(end(Problem::PlayerNotReachable));
    const bool sound = !r.failed && r.playing && r.decoding;
    if (state_.phase == Phase::Starting) {
        if (sound) {
            state_.phase = Phase::Playing;
            second_ = false;
            since_ = now;
            aside_.erase(state_.station);
            if (state_.station != heard_) prior_ = std::exchange(heard_, state_.station);
            if (auto& l = state_.lately; l.empty() || l.front() != state_.station) {
                l.erase(std::remove(l.begin(), l.end(), state_.station), l.end());
                l.insert(l.begin(), state_.station);
                keep_(state_);  // not written: true for now, and the next one is tried again
            }
            changed();
        } else if (r.failed) {
            silent(Problem::DidNotPlay);
        } else if (!r.playing) {
            silent(Problem::StoppedAtOnce);
        } else if (now - since_ >= Settle) {
            silent(Problem::NoSound);
        }
        return;
    }
    const bool stalled = r.elapsed && elapsed_ && *r.elapsed <= *elapsed_;
    elapsed_ = r.elapsed;
    if (sound && !stalled) quiet_ = 0;
    else if (r.failed || !r.playing) ended();
    else if (++quiet_ >= 2) silent(Problem::WentQuiet);
}

// It was heard and is over: the net let go of it, or the car's sound started anew under it. Its turn stays, and it is begun
// once more by itself.
void Radio::ended() {
    const auto now = clock_();
    if (retried_ && now - *retried_ < Once) return silent(Problem::StoppedPlaying);
    retried_ = now;
    rests_ = now + Rest;
    player_.stop();
    state_.phase = Phase::Starting;
    changed();
}

// The station gives no sound. The person's own pick is said to have failed; one
// that `next` came to gives way to the one after it without a word.
void Radio::silent(Problem why) {
    if (std::exchange(second_, false)) why = Problem::StoppedPlaying;  // it did play
    lookForNet(state_.station);
    if (netAsked_) asideAsked_.push_back(state_.station);
    aside_.insert(state_.station);
    if (pick_ || tried_ >= list_.size()) {
        end(why, state_.name);
        return;
    }
    if (const Station* s = following()) begin(*s);
    else end(Problem::NoOtherStation);
}

void Radio::granted() {
    turn_ = Turn::Mine;
    gone_.reset();
    tried_ = 0;
    if (seek_) {  // the turn is here before the directory's answer
        state_.phase = Phase::Starting;
        state_.waits = Waits::Nothing;
        audio_.intent(Intent::Playing);  // a call in between must find a wish to go on
        changed();
        return;
    }
    if (const Station* s = find(list_, state_.station)) begin(*s);
}

void Radio::decided(const Decision& d) {
    if (turn_ == Turn::None || d.lease != lease_ || d.revision < revision_) return;
    revision_ = d.revision;
    switch (d.state) {
    case Lease::Active:
        if (turn_ == Turn::Asked) granted();
        else if (turn_ == Turn::Suspended && d.notice == Notice::Restored) {
            if (d.resume) granted();
            else end(Problem::None);
        }
        return;  // else a duck, or its end: the service sees to it
    case Lease::Suspended:
        if (turn_ != Turn::Mine) return;
        // A live stream is stopped: going on later would play what was buffered.
        // No intent: Paused would say that the person paused.
        turn_ = Turn::Suspended;
        player_.stop();
        asked_ = false;
        if (seek_) seek_->sounds = false;
        rests_.reset();
        state_.phase = Phase::Paused;
        changed();
        return;
    case Lease::Denied:
    case Lease::Revoked:
        turn_ = Turn::None;  // gone already: nothing to give back
        if (gone_ && d.failed) {  // a service that has just begun has no sound yet: it is asked again
            if (std::exchange(state_.waits, Waits::CarsSound) != Waits::CarsSound) changed();
            return;
        }
        // Another source is named only when one took the turn.
        end(d.person ? Problem::None : d.expired ? Problem::TurnRanOut : d.failed ? Problem::AudioGone : Problem::OtherSource);
        return;
    case Lease::Pending:
    case Lease::Delayed:
        waits(d.state);
        return;
    }
}

void Radio::audioGone() {
    if (turn_ == Turn::None) return;
    // Paused by the car, or not its turn yet: the next service does not know what was before the radio (a call), and gave it the
    // turn over that.
    const bool mine = turn_ == Turn::Mine || gone_;
    turn_ = Turn::None;
    if (!mine) return void(end(Problem::AudioGone));
    if (!gone_) gone_ = clock_();
    lease_ = 0;
    player_.stop();
    asked_ = false;
    rests_.reset();
    if (seek_) seek_->sounds = false;
    state_.phase = Phase::Waiting;
    state_.waits = Waits::CarsSound;
    changed();
}

}  // namespace ivx::radio
