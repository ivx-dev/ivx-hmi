#include "Attention.h"

#include "attention/policy.hpp"

#include <algorithm>

namespace ivx::experience {
namespace {

std::optional<uint64_t> ranked(const std::string& name) {
    static const std::map<std::string, uint64_t> all{{"call", Call}, {"explicit", Explicit}, {"gesture", Gesture}, {"voice", Voice},
                                                     {"foreground", Foreground}, {"notice", Notice}, {"background", Background}};
    const auto at = all.find(name);
    return at == all.end() ? std::nullopt : std::optional(at->second);
}

}  // namespace

std::string Attention::policy(const AttentionPolicy& policy) {
    if (policy.sources.size() > Sources) return "more than " + std::to_string(Sources) + " sources";
    for (const auto& [kind, name] : policy.kinds)
        if (kind.empty() || !ranked(name)) return "the kind '" + kind + "' has no known rank: '" + name + "'";
    for (const auto& [source, kinds] : policy.sources) {
        if (source.empty()) return "a source without a name";
        for (const auto& kind : kinds)
            if (!policy.kinds.count(kind)) return source + " may claim '" + kind + "', which is no kind";
    }
    policy_ = policy;
    ++policies_;
    for (auto at = streams_.begin(); at != streams_.end();) at = policy_.sources.count(at->first) ? std::next(at) : streams_.erase(at);
    return "";
}

std::optional<uint64_t> Attention::begin(const std::string& source) {
    if (!policy_.sources.count(source)) return std::nullopt;
    streams_[source] = {++sessions_, 0, true, {}};
    return sessions_;
}

void Attention::gone(const std::string& source) { streams_.erase(source); }

// The source says that it is done with it: it is not gone back to, unless another still claims it.
void Attention::over(const AttentionClaim& claim) {
    const auto now = clock_();
    for (const auto& [name, stream] : streams_)
        for (const auto& [id, one] : stream.claims)
            if (one.activity == claim.activity && &one != &claim && now < one.until) return;
    back_.erase(std::remove(back_.begin(), back_.end(), claim.activity), back_.end());
}

Attention::Took Attention::event(const Event& e) {
    const auto at = streams_.find(e.source);
    if (at == streams_.end() || at->second.session != e.session) return Took::Old;
    auto& s = at->second;
    if (e.sequence <= s.sequence) return Took::Repeated;
    const auto lose = [&](Took why) {
        s.whole = false;
        s.claims.clear();
        return why;
    };
    if (!s.whole || e.sequence != s.sequence + 1) return lose(Took::Gap);
    s.sequence = e.sequence;
    const auto held = s.claims.find(e.claim.id);
    if (e.ended) {
        if (held == s.claims.end()) return Took::Taken;
        over(held->second);
        s.claims.erase(held);
        return Took::Taken;
    }
    if (e.claim.id.empty() || e.claim.activity.empty() || !rank(e.source, e.claim)) {
        if (held != s.claims.end()) s.claims.erase(held);  // the source has another word for it now, and it is none
        return Took::Refused;
    }
    if (held == s.claims.end() && s.claims.size() >= Each) {
        const auto now = clock_();
        for (auto one = s.claims.begin(); one != s.claims.end();) one = now >= one->second.until ? s.claims.erase(one) : std::next(one);
        if (s.claims.size() >= Each) return lose(Took::Full);
    }
    s.claims[e.claim.id] = e.claim;
    return Took::Taken;
}

std::vector<std::string> Attention::wants() const {
    std::vector<std::string> out;
    for (const auto& [name, stream] : streams_)
        if (!stream.whole) out.push_back(name);
    return out;
}

bool Attention::snapshot(const std::string& source, uint64_t session, uint64_t sequence, const std::vector<AttentionClaim>& all) {
    const auto at = streams_.find(source);
    if (at == streams_.end() || at->second.session != session || sequence < at->second.sequence || all.size() > Each) return false;
    std::map<std::string, AttentionClaim> claims;
    for (const auto& one : all)
        if (one.id.empty() || one.activity.empty() || !rank(source, one) || !claims.emplace(one.id, one).second) return false;
    at->second = {session, sequence, true, std::move(claims)};
    return true;
}

void Attention::activity(const std::string& id, bool there) {
    if (there && !id.empty()) {
        there_.insert(id);
        return;
    }
    there_.erase(id);
    back_.erase(std::remove(back_.begin(), back_.end(), id), back_.end());  // there again, it is not where we were
}

void Attention::profile(const std::string& id) {
    if (id != profile_) back_.clear();
    profile_ = id;
}

std::optional<uint64_t> Attention::rank(const std::string& source, const AttentionClaim& claim) const {
    const auto may = policy_.sources.find(source);
    if (may == policy_.sources.end() || !may->second.count(claim.kind)) return std::nullopt;
    return ranked(policy_.kinds.at(claim.kind));
}

bool Attention::may(const std::string& source, const AttentionClaim& claim, uint64_t now) const {
    return now < claim.until && there_.count(claim.activity) && (claim.profile.empty() || claim.profile == profile_) && rank(source, claim);
}

Attention::Front Attention::choose(const Cut& cut) {
    // The ranking knows numbers: each name's place in the order of bytes, from 1.
    std::set<std::string> sources, ids, activities{cut.incumbent};
    for (const auto& one : cut.claims) {
        sources.insert(one.source);
        ids.insert(one.claim.id);
        activities.insert(one.claim.activity);
    }
    const auto place = [](const std::set<std::string>& all, const std::string& name) { return uint64_t(std::distance(all.begin(), all.find(name))) + 1; };
    std::vector<Claim> claims;
    for (const auto& one : cut.claims)
        claims.push_back({place(sources, one.source), place(ids, one.claim.id), place(activities, one.claim.activity), one.rank, one.claim.until, 1});
    const int won = ivx_select(claims.data(), claims.size(), place(activities, cut.incumbent), cut.now);
    if (won >= 0) return {cut.claims[size_t(won)].claim.activity, cut.claims[size_t(won)].source, cut.claims[size_t(won)].claim.id, cut.claims[size_t(won)].rank};
    return {cut.back.empty() ? "" : cut.back.front(), "", "", 0};
}

const Attention::Front& Attention::tick() {
    cut_ = {clock_(), policies_, front_.activity, {}, {}, back_};
    for (const auto& [name, stream] : streams_) {
        cut_.sources.push_back({name, stream.session, stream.sequence});
        for (const auto& [id, one] : stream.claims)
            if (may(name, one, cut_.now)) cut_.claims.push_back({name, one, *rank(name, one)});
    }
    Front next = choose(cut_);
    const bool other = next.activity != front_.activity || next.source != front_.source || next.claim != front_.claim;
    next.revision = front_.revision + other;
    front_ = next;
    // A call, a notice or a task of hers is nowhere to go back to.
    if (!next.claim.empty() && (next.rank == Explicit || next.rank == Foreground)) {
        back_.erase(std::remove(back_.begin(), back_.end(), next.activity), back_.end());
        back_.insert(back_.begin(), next.activity);
        if (back_.size() > Each) back_.pop_back();
    }
    return front_;
}

bool Attention::holds() const {
    if (front_.claim.empty()) return front_.activity.empty() || there_.count(front_.activity);
    const auto at = streams_.find(front_.source);
    if (at == streams_.end()) return false;
    const auto one = at->second.claims.find(front_.claim);
    return one != at->second.claims.end() && one->second.activity == front_.activity && may(front_.source, one->second, clock_());
}

}  // namespace ivx::experience
