// What the reference was asked in its own tests (../Recorder.h), put to the rules, and every difference printed:
//   replay IMAGE CASES...    exit 1 when the rules had to draw, or were asked nothing
// The rules get the same inputs and never the reference's answer. What is of the host is done here as the design says
// (README.md): the clock, the order of the open cards, a decision that waits for L7. Of the protocol the record is
// believed, for no rule is about it: which request was refused as old or foreign, and which decision L7 confirmed.
// After a difference the rules are set to the reference's state, so that each one is counted alone.
#include "Rules.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using ivx::experience::Rules;
using Fields = std::vector<std::string>;

namespace {

constexpr uint64_t NinasCardMs = 90'000, PersonsCardMs = 180'000, GlyphMs = 600'000;
constexpr size_t Glyphs = 4;

struct Difference {
    size_t times = 0;
    std::string first;
};
std::map<std::string, Difference> differences;
size_t inputs = 0, requests = 0, draws = 0;
std::map<std::string, size_t> fired;

struct Plugin {
    uint64_t generation = 0;
    bool eligible = false;
    std::map<std::string, std::string> presentations;
    std::string full() const {
        for (const auto& [id, kind] : presentations) if (kind == "full") return id;
        return {};
    }
};

struct Card {
    std::string feature, who;
    bool up = false;
    bool operator<(const Card& o) const { return std::tie(feature, who, up) < std::tie(o.feature, o.who, o.up); }
    bool operator==(const Card& o) const { return feature == o.feature && who == o.who && up == o.up; }
};

struct Record {
    std::string pending = "-";
    bool settings = false;
    std::vector<Card> stack;
};

std::string text(std::vector<Card> cards, bool settings) {
    std::sort(cards.begin(), cards.end());
    std::string s = settings ? "settings" : "";
    for (const auto& c : cards) s += (s.empty() ? "" : ", ") + c.feature + (c.up ? " up " : " docked ") + c.who;
    return s.empty() ? "nothing open" : s;
}

class Case {
public:
    Case(const std::string& image, std::string name) : name_(std::move(name)), rules_(image) {
        rules_.put({"+front(home)"});
        read();
    }

    // An input with what the reference answered to it.
    void replay(size_t line, const Fields& in, const std::vector<Fields>& decisions, const std::optional<Record>& after) {
        ++inputs;
        line_ = line;
        in_ = in;
        now_ = std::stoull(in.at(2));
        const Record was = record_;
        if (after) record_ = *after;
        expected_ = "none";
        if (!decisions.empty()) expected_ = decisions.back().at(4), number_ = decisions.back().at(2), reason_ = decisions.back().at(8);
        said_ = "none";
        doubtful_ = false;
        about_.clear();
        const auto& what = in[0];
        if (what == "registry") registry();
        else if (what == "submit") submit();
        else if (what == "claim") claim();
        else if (what == "feedback") feedback(was);
        else if (what == "active") active();
        else if (what == "use") used_ = in.at(3) == up_ ? now_ : used_;
        else if (what == "call") call_ = in.at(3) == "1";
        else if (what == "tick") tick();
        compare();
    }

private:
    struct Pending {
        std::string request, number, feature;
        Rules::Atoms readings;
        bool doubtful = false;  // the rules did not say so: what comes of it is not theirs
    };

    // ---- What the rules say now.
    void read() {
        up_.clear();
        front_.clear();
        open_.clear();
        std::map<std::string, std::string> who;
        std::set<std::string> docked;
        for (const auto& a : rules_.state()) {
            const auto at = a.find('('), comma = a.find(',');
            const auto name = a.substr(0, at), first = at == std::string::npos ? "" : a.substr(at + 1, std::min(comma, a.size() - 1) - at - 1);
            if (name == "front") front_ = first;
            else if (name == "up") up_ = first;
            else if (name == "docked") docked.insert(first);
            else if (name == "by") who[first] = a.substr(comma + 1, a.size() - comma - 2);
        }
        for (const auto& [f, w] : who) open_[f] = {f, w, f == up_};
        for (const auto& f : docked) if (!open_.count(f)) open_[f] = {f, "nobody", false};
        for (auto i = order_.begin(); i != order_.end();) i = open_.count(*i) ? std::next(i) : order_.erase(i);
    }
    Rules::Answer ask(const std::string& request, const Rules::Atoms& readings) {
        ++requests;
        const auto a = rules_.ask(request, readings);
        draws += a.could > 1;
        for (const auto& f : a.fired) ++fired[f.substr(0, f.find('['))];
        fired_ = a.fired.empty() ? "no rule" : a.fired.front();
        read();
        return a;
    }
    Rules::Atoms readings(const std::string& f) const {
        const auto i = plugins_.find(f);
        Rules::Atoms r{call_ ? "call" : "no_call"};
        if (!f.empty()) r.push_back((i != plugins_.end() && i->second.eligible && !i->second.full().empty() ? "able(" : "unable(") + f + ")");
        return r;
    }

    // ---- A request that is decided. The rules are asked, and what they made of it is taken back until L7 has shown it.
    void decide(const std::string& request, const std::string& feature) {
        auto r = readings(feature);
        const bool claimed = request.rfind("claim(", 0) == 0;
        // The settings count for her claim when they are asked for, and no longer when something else is.
        const bool settings = pending_ ? pending_->request == "settings_asked" : front_ == "settings";
        if (claimed) r.push_back(settings ? "at_settings" : "not_at_settings");
        if (request == "close_asked") r.push_back(plugins_.count(before_) ? "was(" + before_ + ")" : "was_none");
        about(request, feature);
        const auto before = rules_.snapshot();
        const auto up = up_, front = front_;
        const auto order = order_;
        const auto a = ask(request, r);
        const bool moves = request == "home_asked" || request == "settings_asked" || up != up_ || front != front_;
        rules_.restore(before);
        read();
        order_ = order;
        if (a.denied) said_ = "denied";
        else if (a.kept) said_ = pending_ && !(claimed && (call_ || settings)) ? "pending" : claimed ? "done" : "denied";  // to a person: it is there already
        else said_ = moves ? "pending" : "done";
        doubtful_ = said_ != expected_;
        if (expected_ == "pending") pending_ = Pending{request, number_, request.rfind("home", 0) == 0 || request.rfind("close(", 0) == 0 ? "" : feature, r, doubtful_};
        else if (said_ == "done" || a.kept) commit(request, feature, r);
        else if (expected_ == "done") left_[feature] = now_, went_[feature] |= goes(feature) == "goes";  // a difference: the clock is the reference's
        if (expected_ != "pending" && feature == up_ && (a.kept || claimed)) used_ = now_;  // its time starts anew
    }
    void commit(const std::string& request, const std::string& feature, const Rules::Atoms& r) {
        const auto was = up_, front = front_;
        const auto before = open_;
        ask(request, r);
        const bool claimed = request.rfind("claim(", 0) == 0;
        if (front_ == "settings" && front != "settings") before_ = was;
        if (open_.count(was)) left_[was] = now_;
        if (!feature.empty() && open_.count(feature) && request.rfind("close(", 0) != 0) {
            const bool fresh = !before.count(feature);
            if (fresh) went_[feature] = false;
            if (fresh || claimed) order_.erase(std::remove(order_.begin(), order_.end(), feature), order_.end()), order_.insert(order_.begin(), feature);
            went_[feature] |= goes(feature) == "goes";
            left_[feature] = now_;
            if (feature == up_) generation_ = plugins_[feature].generation;
            while (open_.size() > Glyphs) {
                std::string oldest;
                for (const auto& f : order_) if (f != up_ && f != feature && (oldest.empty() || left_[f] <= left_[oldest])) oldest = f;
                if (oldest.empty()) break;
                fades(oldest);
            }
        }
        if (was != up_) ended(was);
    }
    std::string goes(const std::string& f) const {
        const auto i = goes_.find(f);
        return i == goes_.end() ? "unknown" : i->second;
    }
    void fades(const std::string& f) { ask("faded(" + f + ")", readings(f)); }
    void ended(const std::string& f) {  // docked, and what had gone on has ended
        if (open_.count(f) && f != up_ && went_[f] && goes(f) == "ended") fades(f);
    }

    // ---- The inputs.
    void registry() {
        const auto revision = std::stoull(in_.at(3));
        if (revision <= revision_) return;
        revision_ = revision;
        std::map<std::string, Plugin> now;
        for (size_t i = 4; i + 3 < in_.size();) {
            auto& p = now[in_[i]];
            p.generation = std::stoull(in_[i + 1]);
            p.eligible = in_[i + 2] == "eligible";
            const auto n = std::stoul(in_[i + 3]);
            i += 4;
            for (size_t k = 0; k < n; ++k, i += 2) p.presentations[in_.at(i)] = in_.at(i + 1);
        }
        const auto was = std::exchange(plugins_, now);
        for (const auto& [id, p] : now) if (!was.count(id)) rules_.arrives(id);
        for (const auto& [id, card] : std::map<std::string, Card>(open_)) {
            const auto i = now.find(id);
            if (i == now.end() || !i->second.eligible || i->second.full().empty()) {
                about("gone(" + id + ")", id);
                ask("gone(" + id + ")", readings(id));
            } else if (id == up_ && i->second.generation != generation_) {  // it started anew: Home, and its glyph stays
                about("rested(" + id + ")", id);
                ask("rested(" + id + ")", readings(id));
                left_[id] = now_;
                ended(id);
            }
        }
        for (const auto& [id, p] : was) if (!now.count(id)) goes_.erase(id), rules_.leaves(id);
        read();
        if (record_.pending != "-" && (!pending_ || pending_->number != record_.pending))  // Home, for what was up is gone
            pending_ = Pending{"home_asked", record_.pending, "", readings(""), false};
        expected_ = said_;  // that Home is the host's
    }
    void submit() {
        const auto &origin = in_.at(4), &kind = in_.at(5), &target = in_.at(6);
        if (kind == "persona" || reason_ == "foreign experience session" || reason_ == "the screen has changed") return protocol();
        std::string owner, shape;
        for (const auto& [id, p] : plugins_) if (const auto i = p.presentations.find(target); i != p.presentations.end()) owner = id, shape = i->second;
        if (kind == "home") return decide("home_asked", "");
        if (kind == "dock") return decide("dock_asked", "");
        if (kind == "settings") return !target.empty() && !plugins_.count(target) ? host("denied") : decide("settings_asked", "");
        if (kind == "close") {
            // With no card named: what is up, and in the settings back to the card that was up before them.
            if (target.empty()) return decide("close_asked", front_ == "settings" && open_.count(before_) ? before_ : "");
            return owner.empty() ? host("denied") : decide("close(" + owner + ")", owner);
        }
        if (kind == "next" || kind == "previous") {  // Home is before the first and after the last
            if (order_.empty()) return host("denied");
            const auto at = std::find(order_.begin(), order_.end(), pending_ ? pending_->feature : up_);
            const size_t n = order_.size() + 1, i = at == order_.end() ? 0 : size_t(at - order_.begin()) + 1, to = (i + (kind == "next" ? 1 : n - 1)) % n;
            if (!to) return decide("home_asked", "");
            const auto f = order_[to - 1];
            return decide("switch(" + f + ")", f);
        }
        if (owner.empty() || (shape != "full" && shape != "external")) return host("denied");
        decide((origin == "glyph" || origin == "encoder" ? "switch(" : "ask(") + owner + ")", owner);
    }
    void claim() {
        const auto& f = in_.at(6);
        if (reason_ == "foreign experience session" || reason_ == "an old claim" || in_.at(7) == "1") return protocol();
        if (!plugins_.count(f)) return host("denied");
        decide("claim(" + f + ")", f);
    }
    void feedback(const Record& was) {
        if (!pending_ || was.pending != in_.at(3) || record_.pending == was.pending) return;  // late or foreign
        const auto p = *std::exchange(pending_, std::nullopt);
        if (in_.at(6) == "applied") {
            about(p.request, p.feature);
            doubtful_ = p.doubtful;
            commit(p.request, p.feature.empty() && p.request.rfind("close(", 0) == 0 ? p.request.substr(6, p.request.size() - 7) : p.feature, p.readings);
        }
        used_ = now_;
    }
    void active() {
        const auto &f = in_.at(3), &how = in_.at(4);
        if (!plugins_.count(f) || goes(f) == how) return;
        goes_[f] = how;
        if (!open_.count(f)) return;
        went_[f] |= how == "goes";
        about("faded(" + f + ")", f);
        ended(f);
    }
    void tick() {
        for (const auto& f : Fields(order_)) if (f != up_ && !went_[f] && now_ - left_[f] >= GlyphMs) about("faded(" + f + ")", f), fades(f);
        if (pending_ || up_.empty() || now_ - used_ < (open_[up_].who == "nina" ? NinasCardMs : PersonsCardMs)) return;
        const auto f = up_;
        decide("rested(" + f + ")", f);
        if (pending_) pending_->feature.clear();
    }
    void protocol() { said_ = expected_; }
    void host(const char* says) { said_ = says; }

    // ---- Held to the record.
    void about(const std::string& request, const std::string& f) {
        const auto name = request.substr(0, request.find('('));
        about_ = name;
        if (!f.empty()) about_ += std::string(" of a card that is ") + (f == up_ ? "up" : open_.count(f) ? "docked" : "shut");
        if (front_ == "settings") about_ += ", the settings up";
        if (pending_) about_ += pending_->request == "settings_asked" ? ", the settings asked for and not up yet" : ", another decision waits for L7";
    }
    void compare() {
        std::vector<Card> mine;
        for (const auto& [f, c] : open_) mine.push_back(c);
        const auto ours = text(mine, front_ == "settings"), theirs = text(record_.stack, record_.settings);
        Fields order;
        for (const auto& c : record_.stack) order.push_back(c.feature);
        std::string wrong;
        if (said_ != expected_) wrong = "the reference: " + expected_ + ", the rules: " + said_;
        else if (ours != theirs && !doubtful_) wrong = "another state";
        else if (ours == theirs && order != order_) wrong = "another order (the host's)";
        if (!wrong.empty()) {
            auto& d = differences[in_[0] + ": " + about_ + ": " + wrong];
            if (!d.times++) {
                d.first = name_ + ", line " + std::to_string(line_) + ", " + fired_ + "\n        the reference: " + theirs + "\n        the rules:     " + ours;
            }
        }
        if (pending_ && pending_->number != record_.pending) pending_.reset();  // fenced
        if (ours != theirs || order != order_) set();
    }
    void set() {
        Rules::Atoms lines;
        for (const auto& a : rules_.state()) lines.push_back("-" + a);
        std::map<std::string, Card> open;
        for (const auto& c : record_.stack) open[c.feature] = c;
        bool up = false;
        for (const auto& [id, p] : plugins_) if (!open.count(id)) lines.push_back("+shut(" + id + ")");
        order_.clear();
        for (const auto& c : record_.stack) {
            lines.push_back((c.up ? "+up(" : "+docked(") + c.feature + ")");
            lines.push_back("+by(" + c.feature + "," + c.who + ")");
            up |= c.up;
            order_.push_back(c.feature);
            if (!open_.count(c.feature)) left_[c.feature] = now_, went_[c.feature] = goes(c.feature) == "goes";
            if (c.up && c.feature != up_) generation_ = plugins_[c.feature].generation;
        }
        lines.push_back(up ? "+front(card)" : record_.settings ? "+front(settings)" : "+front(home)");
        rules_.put(lines);
        read();
    }

    const std::string name_;
    Rules rules_;
    std::map<std::string, Plugin> plugins_;
    std::map<std::string, Card> open_;
    std::map<std::string, std::string> goes_;
    std::map<std::string, uint64_t> left_;
    std::map<std::string, bool> went_;
    Fields order_;  // the newest first
    std::string up_, front_, before_;
    std::optional<Pending> pending_;
    Record record_;
    bool call_ = false, doubtful_ = false;
    uint64_t now_ = 0, used_ = 0, revision_ = 0, generation_ = 0;
    size_t line_ = 0;
    Fields in_;
    std::string expected_, said_, number_, reason_, about_, fired_;
};

Fields split(const std::string& line) {
    Fields f{""};
    for (const char c : line) if (c == '\t') f.emplace_back(); else f.back() += c;
    return f;
}

struct Block {
    std::unique_ptr<Case> at;
    size_t line = 0;
    Fields in;
    std::vector<Fields> decisions;
    std::optional<Record> after;
    void end() {
        if (!in.empty()) at->replay(line, in, decisions, after);
        in.clear();
        decisions.clear();
        after.reset();
    }
};

void replay(const std::string& image, const char* path) {
    std::ifstream file(path);
    if (!file) throw std::runtime_error(std::string("cannot open ") + path);
    std::map<std::string, Block> cases;
    std::string line;
    for (size_t n = 1; std::getline(file, line); ++n) {
        const auto f = split(line);
        auto& b = cases[f.at(1)];
        if (f[0] == "case") b.at = std::make_unique<Case>(image, f.at(2));
        else if (f[0] == "decision") b.decisions.push_back(f);
        else if (f[0] == "record") {
            Record r{f.at(4), f.at(5) == "settings", {}};
            for (size_t i = 8; i + 2 < f.size(); i += 3) r.stack.push_back({f[i], f[i + 1], f[i + 2] == "up"});
            b.after = r;
        } else {
            b.end();
            b.in = f;
            b.line = n;
        }
    }
    for (auto& [number, b] : cases) b.end();
}

}  // namespace

int main(int argc, char** argv) try {
    if (argc < 3) return std::fputs("replay IMAGE CASES...\n", stderr), 2;
    for (int i = 2; i < argc; ++i) replay(argv[1], argv[i]);
    std::printf("%zu inputs, %zu requests put to the rules, %zu draws; the rules that fired:", inputs, requests, draws);
    for (const auto& [rule, n] : fired) std::printf(" %s %zu", rule.c_str(), n);
    std::printf("\n%zu kinds of difference\n", differences.size());
    for (const auto& [what, d] : differences) std::printf("%6zu times: %s\n        first: %s\n", d.times, what.c_str(), d.first.c_str());
    return draws || !requests;  // whether the differences are the known ones is replay_test.sh's to say
} catch (const std::exception& e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
