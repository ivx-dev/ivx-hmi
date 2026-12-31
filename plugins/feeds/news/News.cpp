#include "News.h"

#include "Backoff.h"

#include <algorithm>
#include <utility>
#include <cctype>

namespace ivx::feeds {
namespace {

// Words in small letters with nothing but letters and digits between single spaces; other than ASCII stays as it is.
std::string folded(std::string_view s) {
    std::string out = " ";
    for (const char c : s) {
        if ((unsigned char)c >= 0x80 || std::isalnum((unsigned char)c)) out += char(std::tolower((unsigned char)c));
        else if (out.back() != ' ') out += ' ';
    }
    if (out.back() != ' ') out += ' ';
    return out;
}

bool mentions(const Story& s, const std::string& words) {
    const std::string text = folded(s.title + " " + s.summary);
    for (size_t at = 1; at < words.size();) {
        const size_t end = words.find(' ', at);
        if (text.find(" " + words.substr(at, end - at)) == text.npos) return false;  // the beginning of a word
        at = end + 1;
    }
    return true;
}

bool same(const std::vector<Story>& a, const std::vector<Story>& b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const Story& x, const Story& y) {
        return x.title == y.title && x.summary == y.summary && x.published == y.published;
    });
}

}  // namespace

const std::vector<Publisher>& publishers() {
    static const std::vector<Publisher> List = {
        {"bbc", "BBC News", "https://feeds.bbci.co.uk/news/rss.xml"},
        {"dw", "Deutsche Welle", "https://rss.dw.com/rdf/rss-en-all"},
        {"guardian", "The Guardian", "https://www.theguardian.com/world/rss"},
        {"npr", "NPR", "https://feeds.npr.org/1001/rss.xml"},
    };
    return List;
}

News::News(Clock ms, Clock wall, std::function<void(size_t, bool)> fetch, std::function<void()> told, std::vector<Publisher> list)
    : ms_(std::move(ms)), wall_(std::move(wall)), fetch_(std::move(fetch)), told_(std::move(told)), list_(std::move(list)),
      feeds_(list_.size()) {}

void News::tick() {
    const int64_t now = ms_();
    for (size_t i = 0; i < feeds_.size(); ++i) {
        Feed& f = feeds_[i];
        if (!f.stories.empty() && now - f.good > Held) {
            f.stories.clear();
            change();
        }
        if (!f.source.on || f.asked || (f.source.tried && now < f.due)) continue;
        f.asked = true;
        fetch_(i, f.stories.empty());
    }
}

void News::change() {
    ++revision_;
    told_();
}

void News::choose(const std::vector<bool>& on) {
    bool changed = false;
    for (size_t i = 0; i < feeds_.size() && i < on.size(); ++i) {
        if (feeds_[i].source.on == on[i]) continue;
        const bool asked = feeds_[i].asked;  // an answer that is still to come is the old one's
        feeds_[i] = {};
        feeds_[i].source.on = on[i];
        feeds_[i].asked = feeds_[i].stale = asked;
        changed = true;
    }
    if (changed) change();
}

void News::got(size_t i, Fetched what) {
    if (i >= feeds_.size() || !feeds_[i].asked) return;
    Feed& f = feeds_[i];
    const Phase phase = this->phase();
    const Source before = f.source;
    const bool well = what.what == Fetched::New || what.what == Fetched::NotChanged;
    f.asked = false;
    if (std::exchange(f.stale, false)) return;
    f.source.tried = true;
    f.source.last = what.what;
    if (well) {
        f.source.read = wall_();
        f.good = ms_();
        f.wait = 0;
        f.unreached = 0;
        f.due = ms_() + Again;
    } else if (what.what == Fetched::Unreachable) {
        f.due = ms_() + ivx::net::retryWaitMs(++f.unreached);
    } else {
        f.unreached = 0;
        f.wait = what.what == Fetched::Refused ? Refused : f.wait ? std::min(f.wait * 2, Again) : Retry;
        f.due = ms_() + f.wait;
    }
    bool changed = !before.tried || before.last != what.what;
    if (well && (before.last == Fetched::New || before.last == Fetched::NotChanged) && before.tried) changed = false;
    if (what.what == Fetched::New && !same(f.stories, what.stories)) {
        f.stories = std::move(what.stories);
        changed = true;
    }
    if (changed || phase != this->phase()) change();
}

void News::netChanged() {
    for (Feed& f : feeds_)
        if (f.unreached && !f.asked) f.due = std::min(f.due, ms_());
}

Phase News::phase() const {
    bool all = true, any = false;
    for (const Feed& f : feeds_) {
        if (!f.source.on) continue;
        any = true;
        if (!f.source.tried) all = false;
        else if (f.source.last == Fetched::New || f.source.last == Fetched::NotChanged) return Phase::Ready;
    }
    return !any ? Phase::NoneOn : all ? Phase::Offline : Phase::Loading;
}

int64_t News::minutes(const Story& s) const {
    const int64_t now = wall_();
    if (!s.published || s.published > now + Ahead) return -1;
    return std::max<int64_t>(0, now - s.published) / 60;
}

std::string keyOf(const std::string& publisher, const std::string& title) {
    uint64_t hash = 14695981039346656037u;  // FNV-1a
    for (const unsigned char c : publisher + '\n' + title) hash = (hash ^ c) * 1099511628211u;
    char out[17];
    std::snprintf(out, sizeof out, "%016llx", static_cast<unsigned long long>(hash));
    return out;
}

std::optional<Item> News::story(const std::string& key) const {
    for (size_t i = 0; i < feeds_.size(); ++i)
        for (const Story& s : feeds_[i].stories)
            if (minutes(s) * 60 <= Kept && keyOf(list_[i].name, s.title) == key) return Item{s, i};
    return std::nullopt;
}

std::optional<std::vector<Item>> News::stories(const Asked& asked) const {
    const std::string wanted = folded(asked.publisher), words = folded(asked.words);
    std::vector<Item> all;
    bool known = wanted.size() == 1;
    for (size_t i = 0; i < feeds_.size(); ++i) {
        if (wanted.size() > 1) {
            // "the BBC" and "Guardian": one name within the other, in whole words.
            const std::string name = folded(list_[i].name), id = folded(list_[i].id);
            if (name.find(wanted) == name.npos && wanted.find(id) == wanted.npos && wanted.find(name) == wanted.npos) continue;
            if (!feeds_[i].source.on) continue;
            known = true;
        }
        for (const Story& s : feeds_[i].stories)
            if (minutes(s) * 60 <= Kept && mentions(s, words)) all.push_back({s, i});
    }
    if (!known) return std::nullopt;
    // A date in the future is no way to the top: it is no date, and a story without one comes last.
    const auto at = [this](const Item& i) { return minutes(i.story) < 0 ? 0 : i.story.published; };
    std::stable_sort(all.begin(), all.end(), [&](const Item& a, const Item& b) { return at(a) > at(b); });

    std::vector<Item> out;
    std::vector<size_t> taken(feeds_.size());
    for (Item& i : all) {
        if (out.size() >= asked.top) break;
        if (asked.each && wanted.size() == 1 && taken[i.publisher] >= asked.each) continue;
        const std::string title = folded(i.story.title);
        if (std::any_of(out.begin(), out.end(), [&](const Item& o) { return folded(o.story.title) == title; })) continue;
        ++taken[i.publisher];
        out.push_back(std::move(i));
    }
    return out;
}

}  // namespace ivx::feeds
