#!/usr/bin/env python3
"""Mutation check for what the radio does (run by hand, not by CI): each entry takes
one rule out and expects its test to fail. The source is restored afterwards. Never
two at once in one checkout. Exit 0 when every one is killed.

    python3 plugins/web_radio/radio/mutate.py [NAME-PART]
"""
import pathlib, re, subprocess, sys

root = pathlib.Path(__file__).resolve().parents[3]
R, S, D = "radio", "stations", "mpd"
FILE = {R: "Radio.cpp", S: "Stations.cpp", D: "Mpd.cpp"}
M = [
 # the module's behaviour
 (R, "it plays before its turn", "        renewed_ = clock_();\n        turn_ = Turn::Asked;\n        state_.waits", "        renewed_ = clock_();\n        turn_ = Turn::Mine;\n        state_.waits"),
 (R, "no answer from the audio service taken for a yes", "if (!asked.answered) return end(Problem::AudioNoAnswer);", ""),
 (R, "a denied turn taken for a wait", "if (asked.state == Lease::Denied) return end(Problem::OtherSource);", ""),
 (R, "it plays without being heard", "const bool sound = !r.failed && r.playing && r.decoding;", "const bool sound = !r.failed && r.playing;"),
 (R, "a player's error not seen", "        } else if (r.failed) {\n            silent(Problem::DidNotPlay);\n", ""),
 (R, "stopped at once not seen", "        } else if (!r.playing) {\n            silent(Problem::StoppedAtOnce);\n", ""),
 (R, "it waits for sound for ever", "} else if (now - since_ >= Settle) {", "} else if (false) {"),
 (R, "it does not wait for sound", "} else if (now - since_ >= Settle) {", "} else {"),
 (R, "a player that never answers is waited for", "if (asked_ && now - since_ >= Settle) {", "if (false) {"),
 (R, "a late answer taken for a failure", "if (asked_ && now - since_ >= Settle) {", "if (asked_) {"),
 (R, "a player lost while it plays is not seen", "if (asked_) {  // not one word since the last look", "if (false) {"),
 (R, "one that plays is looked at every second", "&& now - since_ >= Watch", ""),
 (R, "one quiet look is enough", "++quiet_ >= 2", "++quiet_ >= 1"),
 (R, "quiet looks counted over sound between", "if (sound && !stalled) quiet_ = 0;", "if (sound && !stalled) {}"),
 (R, "a stream that stands still not seen", "if (sound && !stalled)", "if (sound)"),
 (R, "stopped while it plays taken for quiet", "else if (r.failed || !r.playing) ended();", ""),
 (R, "a silent station not set aside", "    aside_.insert(state_.station);\n", ""),
 (R, "the person's pick swapped for another", "if (pick_ || tried_ >= list_.size())", "if (tried_ >= list_.size())"),
 (R, "next says every station that fails", "if (pick_ || tried_ >= list_.size())", "if (true)"),
 (R, "next takes a station set aside", "if (!aside(s) && s.id != left_)", "if (s.id != left_)"),
 (R, "next brings back the one it left", "if (!aside(s) && s.id != left_)", "if (!aside(s))"),
 (R, "next always from the list's start", "if (list_[i].id == state_.station) at = i + 1;", ""),
 (R, "next with nothing playing", "    if (state_.phase == Phase::Stopped) return {Reason::Refused, Problem::NothingPlays};\n", ""),
 (R, "a change of station not told", "audio_.intent(Intent::SourceChanged);", "{}"),
 (R, "F6 the wish to play told only when it is heard", "    audio_.intent(Intent::Playing);\n    changed();\n    return {};", "    changed();\n    return {};"),
 (R, "the end not told", "        audio_.intent(Intent::Stopped);\n", ""),
 (R, "the turn kept after the end", "        audio_.release(lease_);\n", ""),
 (R, "a lost turn given back", "        turn_ = Turn::None;  // gone already: nothing to give back\n", ""),
 (R, "a pause ignored", "        turn_ = Turn::Suspended;\n        player_.stop();", "        return;"),
 (R, "a paused stream runs on", "        turn_ = Turn::Suspended;\n        player_.stop();", "        turn_ = Turn::Suspended;"),
 (R, "resumed against the person's wish", "if (d.resume) granted();\n            else end(Problem::None);", "granted();"),
 (R, "a duck taken for a grant", "else if (turn_ == Turn::Suspended && d.notice == Notice::Restored)", "else"),
 (R, "a turn that ran out not told apart", "d.expired ? Problem::TurnRanOut : ", ""),
 (R, "the person's stop through Nina taken for another source", "d.person ? Problem::None : ", ""),
 (R, "another source taken for the person's stop", "d.person ? Problem::None : d.expired ? Problem::TurnRanOut : d.failed ? Problem::AudioGone : Problem::OtherSource", "Problem::None"),
 (R, "sound that failed taken for another source", "d.failed ? Problem::AudioGone : ", ""),
 (R, "the audio service gone, and it plays on", "    lease_ = 0;\n    player_.stop();\n", "    lease_ = 0;\n"),
 (R, "a player gone sets no word", "if (r.what == Reading::NotReachable) return void(end(Problem::PlayerNotReachable));", ""),
 (R, "a player's no blamed on the station", "    if (r.what == Reading::Refused) return void(end(Problem::PlayerRefused));\n", ""),
 (R, "a bad address played as if sent", "if (taken == Player::BadAddress) return end(Problem::DidNotPlay, s.name);", ""),
 (R, "a player not there taken for one that is", "if (taken == Player::NotReachable) return end(Problem::PlayerNotReachable);", ""),
 (R, "the station before is one that gave no sound", "state_.station.empty() || state_.station == heard_ ? prior_ : heard_", "prior_"),
 (R, "the same station again counts as another", "if (state_.station != heard_) prior_", "prior_"),
 (R, "the revision stands still", "    ++state_.revision;\n", ""),
 (S, "general words count", ' || word == "radio" || word == "the" || word == "fm" || word == "station"', ""),
 (S, "marks count", 'trim(s.substr(0, end), ".,!?\'\\"")', "s.substr(0, end)"),
 (S, "capitals count", "if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');", "{}"),
 (S, "a station with no name of its own matches nothing said", "    if (name.empty()) return nullptr;\n", '    if (name.empty()) return &list[0];\n'),
 # F1 to F6: the module's faults
 (R, "F1 play starts a stream while the car has paused it", "if (turn_ == Turn::Mine) return begin(*s);\n    // Not", "if (turn_ != Turn::Asked) return begin(*s);\n    // Not"),
 (R, "F1 next starts a stream while the car has paused it", "if (turn_ == Turn::Mine) return begin(*s);\n    choose", "if (turn_ != Turn::Asked) return begin(*s);\n    choose"),
 (R, "F2 the player plays on over a new start", "    player_.stop();\n}\n\nvoid Radio::changed", "}\n\nvoid Radio::changed"),
 (R, "F3 the player plays on after the end", "Answer Radio::end(Problem why, std::string about) {\n    player_.stop();", "Answer Radio::end(Problem why, std::string about) {"),
 (R, "F4 the wish outlives a failure", "    state_.wanted = false;\n", ""),
 (R, "F4 an old problem stays after a stop", "    state_.problem = why;\n", "    if (why != Problem::None) state_.problem = why;\n"),
 (R, "F5 a station heard stays aside", "            aside_.erase(state_.station);\n", ""),
 # and more than the module did
 (R, "a second turn asked while it waits", "    if (turn_ == Turn::None && !gone_) {\n        const auto asked", "    if (turn_ != Turn::Mine && !gone_) {\n        const auto asked"),
 (R, "an old decision obeyed", " || d.revision < revision_", ""),
 (R, "another lease's decision obeyed", " || d.lease != lease_", ""),
 (R, "a new lease judged by the old one's count", "        lease_ = asked.lease;\n        revision_ = 0;\n", "        lease_ = asked.lease;\n"),
 (R, "an earlier station's answer taken for this one's", "r.start != start_ || ", ""),
 (R, "a player begun anew blamed on the station", "    if (r.fresh && !r.playing) return void(end(Problem::PlayerNotReachable));\n", ""),
 (R, "a lease not renewed", "now - renewed_ >= Renew", "false"),
 (R, "a lease renewed every second", "        renewed_ = now;\n", ""),
 (R, "a lease the service does not know kept", "if (!audio_.renew(lease_))", "if (audio_.renew(lease_), false)"),
 # the sound's services start anew
 (R, "AUD it waits for the service for ever", "if (clock_() - *gone_ >= Return) return void(end(Problem::AudioGone));", ""),
 (R, "AUD up again over a call", "const bool mine = turn_ == Turn::Mine || gone_;", "const bool mine = true;"),
 (R, "AUD a new service judged by the old one's count", "    lease_ = asked.lease;\n    revision_ = 0;\n    renewed_", "    lease_ = asked.lease;\n    renewed_"),
 (R, "AUD a second turn asked while it is waited for", "    if (turn_ != Turn::None) return;  // asked, and not answered yet\n", ""),
 (R, "AUD a no taken for a wait", "if (asked.state == Lease::Denied) return void(end(Problem::OtherSource));", ""),
 (R, "AUD another source's turn taken for a service not ready", "if (gone_ && d.failed) {", "if (gone_) {"),
 (R, "AUD a service not ready taken for a no", "if (gone_ && d.failed) {", "if (false) {"),
 (R, "AUD the person's stop does not end the wait", "    gone_.reset();\n    rests_.reset();\n    state_.phase = Phase::Stopped;", "    rests_.reset();\n    state_.phase = Phase::Stopped;"),
 (R, "AUD another station while it waits is given up", "if (turn_ == Turn::None && !gone_) {", "if (turn_ == Turn::None) {"),
 (R, "AUD a station that ended begun without end", "if (retried_ && now - *retried_ < Once) return silent(Problem::StoppedPlaying);", ""),
 (R, "AUD never more than once", "if (retried_ && now - *retried_ < Once)", "if (retried_)"),
 (R, "AUD begun again at once", "    rests_ = now + Rest;", "    rests_ = now;"),
 (R, "AUD begun again under a call", "        rests_.reset();\n        state_.phase = Phase::Paused;", "        state_.phase = Phase::Paused;"),
 (R, "AUD the second start's failure said as the first's", "if (std::exchange(second_, false)) why = Problem::StoppedPlaying;", ""),
 # the connection
 (D, "a control character sent", "if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) return std::nullopt;", ""),
 (D, "a quote not escaped", """if (c == '"' || c == '\\\\') out += '\\\\';""", ""),
 (D, "no word that mpd is not there", "if (link_ == Link::Down) return NotReachable;", ""),
 (D, "who waits is not told", "        if (start) heard_({Reading::NotReachable, start});\n", ""),
 (D, "a stop forgotten while mpd is away", "            if (stopped || start) orders_.push_back", "            if (false) orders_.push_back"),
 (D, "a stopped start still waited for", "                        start = o.start;  // after a stop, nobody (0)", "                        if (o.start) start = o.start;"),
 (D, "any program taken for mpd", 'greeted_ = l.rfind("OK MPD", 0) == 0;', "greeted_ = true;"),
 (D, "the queue of answers without an end", "if (owed_.size() > MostOwed) return;", ""),
 (D, "every unanswered stop said again", "if (said && !std::exchange(*said, true))", "if (said)"),
 (D, "a start said again on a new connection", "kind == Kind::Status ? &status : nullptr", "&status"),
 (D, "a question lost with its connection", "kind == Kind::Status ? &status : nullptr", "nullptr"),
 (D, "a new connection not told", "        r.fresh = begun_ != o.start;\n", ""),
 (D, "a refused start not told", "        if (!refused) return;\n", "        return;\n"),
 (D, "a client not allowed blamed on the station", 'if (l.rfind("ACK [4@", 0) == 0) r.what = Reading::Refused;', ""),
 (D, "a station refused blamed on the player", 'if (l.rfind("ACK [4@", 0) == 0) r.what', "r.what"),
 (D, "an answer mixed with the next", "auto r = std::exchange(reading_, {});", "auto r = reading_;"),
 (D, "the last stop not sent", "(greeted_ && owed_.empty())", "true"),
 (D, "a stuck mpd keeps the end", "Steady::now() >= *farewell || ", ""),
 (D, "a broken connection taken for mpd gone", "if (was && Steady::now() - from > Again) continue;", ""),
 # after a crash: the station again, quietly, for two minutes (Radio::resume)
 (R, "the resume gives up at once", "if (clock_() - *resuming_ < ResumeFor) resumeAt_", "if (false) resumeAt_"),
 (R, "the resume never gives up", "*resuming_ < ResumeFor)", "*resuming_ < 100 * ResumeFor)"),
 (R, "the resume shows the station's problem", "    state_.problem = Problem::None;\n    state_.about.clear();\n    aside_.erase", "    aside_.erase"),
 (R, "a station tried again is set aside", "    aside_.erase(resumed_);", ""),
 (R, "the station is not shown while it waits", "    state_.station = resumed_;\n", ""),
 (R, "the person's own play does not end it", "    resuming_.reset(), resumeAt_.reset(), resumeFailures_ = 0;\n", ""),
 (R, "another trouble taken for the station's", "    if (!stations) {", "    if (false) {"),
 # a play by name: the directory (Radio::seek)
 (R, "NAME not looked for", "if (askDirectory_ && !listed && !telling(words).empty()) return seek(words);", ""),
 (R, "NAME words with no telling one looked for", "!listed && !telling(words).empty()", "!listed"),
 (R, "NAME the old station stopped at once", "    rests_.reset();\n    asked_ = false;\n    seek_ = Seek", "    rests_.reset();\n    player_.stop();\n    asked_ = false;\n    seek_ = Seek"),
 (R, "NAME the player asked while it is looked for", "    if (seek_) return;  // nothing new", "    // nothing new"),
 (R, "NAME an old answer of the player taken", "rests_ || seek_ ||", "rests_ ||"),
 (R, "NAME a late answer obeyed", "if (!seek_ || seek_->number != seek) return;", "if (!seek_) return;"),
 (R, "NAME no answer taken for nothing found", "if (!directory) return seekEnds(Problem::NoInternet);", "if (!directory) return seekEnds(Problem::NoSuchStation);"),
 (R, "NAME waited for ever", "now - seek_->since >= SeekWait", "false"),
 (R, "NAME nothing found stops what plays", "if (!s) return void(end(why, about));", "return void(end(why, about));"),
 (R, "NAME the problem not in the state", "    state_.problem = why, state_.about = about;\n", ""),
 (R, "NAME a stopped station taken for one that sounds", "turn_ == Turn::Mine && !seek.sounds", "false"),
 (R, "NAME a call does not silence the old one", "        if (seek_) seek_->sounds = false;\n        rests_.reset();", "        rests_.reset();"),
 (R, "NAME the car's sound anew does not silence the old one", "    if (seek_) seek_->sounds = false;\n    state_.phase = Phase::Waiting;", "    state_.phase = Phase::Waiting;"),
 (R, "NAME the second name forgets what sounded", "seek_ ? seek_->was : state_.station", "state_.station"),
 (R, "NAME stop does not end it", "    seek_.reset();\n    gone_.reset();", "    gone_.reset();"),
 (R, "NAME another play does not end it", "    seek_.reset();\n    state_.wanted = true;", "    state_.wanted = true;"),
 (R, "NAME next does not end it", "state_.station = seek_->was, seek_.reset();", "state_.station = seek_->was;"),
 (R, "NAME a search by hand does not end it", "if (asks && seek_) seekEnds(Problem::None);", ""),
 (R, "NAME the turn's grant says no wish", "        audio_.intent(Intent::Playing);  // a call in between", "        // a call in between"),
 (R, "NAME one listed added a second time", "had != list_.end() ? &*had : add(first)", "add(first)"),
 (R, "NAME a gone station looked for after a crash", "if (!find(list_, id)) return {Reason::NoSuch, Problem::NoSuchStation};  // gone", "// gone"),
]


def main():
    only = sys.argv[1] if len(sys.argv) > 1 else ""
    bad = run = 0
    for part, name, old, new in M:
        if only not in name:
            continue
        source = root / "plugins/web_radio/radio" / FILE[part]
        text = source.read_text()
        if text.count(old) != 1:
            print(f"BAD       {name}: pattern found {text.count(old)} times", flush=True)
            bad += 1
            continue
        run += 1
        test = "mpd_test" if part == D else "radio_test"
        try:
            source.write_text(text.replace(old, new))
            p = subprocess.run(["nice", "scripts/bazel", "test", "--lockfile_mode=error", "--jobs=3", "--test_timeout=30",
                                f"@web_radio//radio:{test}"], cwd=root, capture_output=True, text=True)
        finally:
            source.write_text(text)
        said = p.stdout + p.stderr
        if p.returncode == 0 or "FAILED TO BUILD" in said:
            print(f"{'SURVIVED' if p.returncode == 0 else 'NOBUILD '}  {name}", flush=True)
            bad += 1
            continue
        log = (root / f"bazel-testlogs/external/web_radio+/radio/{test}/test.log").read_text(errors="replace")
        where = re.findall(r"Failed at ([0-9]+)", log)
        print(f"killed    {name}: {'line ' + where[0] if where else 'TIMEOUT' if 'TIMEOUT' in said else 'NONE: look at the log'}", flush=True)
    print(f"{run} mutations run, {bad} not killed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
