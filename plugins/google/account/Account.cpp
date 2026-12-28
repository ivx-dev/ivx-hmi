#include "Account.h"

#include "Backoff.h"

#include <nlohmann/json.hpp>

#include <algorithm>

namespace ivx::google {
namespace {

const char* scope(Service s) {
    return s == Service::Calendar ? "https://www.googleapis.com/auth/calendar" : "https://www.googleapis.com/auth/tasks";
}

int64_t after(int failures) {
    int64_t wait = Account::kSoon;
    for (int i = 1; i < failures && wait < Account::kEvery; ++i) wait *= 2;
    return std::min(wait, Account::kEvery);
}

}  // namespace

bool Account::used(Service s) const { return grant_ && !ended_ && part(s).on && grant_->allows(scope(s)); }

void Account::forget(Service s) {
    if (asking_ != What::None && for_ == s) asking_ = What::None;  // its answer is nobody's
    part(s) = {.on = part(s).on};
    if (s == Service::Calendar) {
        events_.clear();
    } else {
        lists_.clear();
        tasks_.clear();
        list_.clear();
        listed_ = false;
    }
}

void Account::signIn(std::optional<Grant> grant, int64_t) {
    if (grant == grant_) return;
    grant_ = std::move(grant);
    ended_ = false;
    access_.clear();
    wanted_.clear();
    asking_ = What::None;
    forget(Service::Calendar);
    forget(Service::Tasks);
}

void Account::use(Service s, bool on, int64_t) {
    if (part(s).on == on) return;
    part(s).on = on;
    forget(s);
}

void Account::choose(const std::string& list, int64_t now) {
    if (list == wanted_) return;
    wanted_ = list;
    if (asking_ == What::Tasks) asking_ = What::None;
    part(Service::Tasks).next = now;
    listed_ = false;
}

void Account::again(int64_t now) {
    ended_ = false;
    for (auto& p : parts_) p.next = now, p.failures = 0;
}

std::optional<Request> Account::due(int64_t now, int64_t wall) {
    if (asking_ != What::None) {
        if (now - asked_ < kTimeout) return {};
        failed("google", {}, "", now);
    }
    const auto wants = [&](Service s) { return used(s) && now >= part(s).next; };
    if (wants(Service::Calendar)) for_ = Service::Calendar;
    else if (wants(Service::Tasks)) for_ = Service::Tasks;
    else return {};
    asked_ = now;
    Request r{.number = ++number_};
    if (access_.empty() || now >= until_ - 60) {
        asking_ = What::Token;
        r.post = true;
        r.url = "https://oauth2.googleapis.com/token";
        r.headers["content-type"] = "application/x-www-form-urlencoded";
        r.body = "grant_type=refresh_token&client_id=" + encode(grant_->client) + "&refresh_token=" + encode(grant_->refresh) +
                 (grant_->secret.empty() ? "" : "&client_secret=" + encode(grant_->secret));
        return r;
    }
    r.headers["authorization"] = "Bearer " + access_;
    if (!grant_->project.empty() && !bare_) r.headers["x-goog-user-project"] = grant_->project;
    if (for_ == Service::Calendar) {
        asking_ = What::Events;
        r.url = "https://www.googleapis.com/calendar/v3/calendars/primary/events?singleEvents=true&orderBy=startTime&maxResults=250&timeMin=" +
                encode(utc(midnight(wall))) + "&timeMax=" + encode(utc(midnight(wall, kDays))) +
                "&fields=" + encode("items(status,summary,location,start,end)");
    } else if (!listed_) {
        asking_ = What::Lists;
        r.url = "https://tasks.googleapis.com/tasks/v1/users/@me/lists?maxResults=20&fields=" + encode("items(id,title)");
    } else {
        asking_ = What::Tasks;
        r.url = "https://tasks.googleapis.com/tasks/v1/lists/" + encode(list_) + "/tasks?showCompleted=false&maxResults=100&fields=" +
                encode("items(id,title,due,status,parent,position,deleted,hidden)");
    }
    return r;
}

void Account::later(Part& p, Phase phase, int64_t now) {
    p.phase = phase;
    ++p.failures;
    p.next = now + (phase == Phase::Unreachable ? ivx::net::retryWait(p.failures) : after(p.failures));
}

void Account::failed(const char* end, const Answer& a, const std::string& said, int64_t now) {
    why_ = std::string(end) + ": " + (a.status ? std::to_string(a.status) + (said.empty() ? "" : " " + said) : "no answer");
    const auto phase = a.status ? Phase::Refused : Phase::Unreachable;
    // Without a network, or without an access token, it is the same for all of them.
    const bool all = !a.status || asking_ == What::Token;
    for (const auto s : {Service::Calendar, Service::Tasks})
        if ((all && used(s)) || s == for_) later(part(s), phase, now);
    asking_ = What::None;
    listed_ = bare_ = false;
}

void Account::netChanged(int64_t now) {
    for (const auto s : {Service::Calendar, Service::Tasks})
        if (used(s) && part(s).phase == Phase::Unreachable) part(s).next = std::min(part(s).next, now);
}

void Account::read(Service s, int64_t now) {
    auto& p = part(s);
    p.phase = Phase::Well;
    p.failures = 0;
    p.read = now;
    p.next = now + kEvery;
    bare_ = false;
}

void Account::take(uint64_t number, const Answer& a, int64_t now) {
    if (number != number_ || asking_ == What::None) return;
    const auto what = asking_;
    const char* end = what == What::Token ? "google's token end" : what == What::Events ? "google's calendar" : "google's tasks";
    const auto j = nlohmann::json::parse(a.body, nullptr, false);
    const auto of = [](const nlohmann::json& from, const char* key) {
        if (!from.is_object()) return std::string();
        const auto at = from.find(key);
        return at != from.end() && at->is_string() ? at->get<std::string>() : std::string();
    };
    if (what == What::Token) {
        const auto error = word(of(j, "error"));
        access_ = a.status == 200 ? of(j, "access_token") : "";
        if (std::any_of(access_.begin(), access_.end(), [](char c) { return c <= ' ' || c > '~'; })) access_.clear();  // it becomes a header
        if (error == "invalid_grant") {
            why_ = std::string(end) + ": " + error;
            asking_ = What::None;
            ended_ = true;
            return;
        }
        if (access_.empty()) return failed(end, a, error, now);
        const auto lasts = j.find("expires_in");
        until_ = now + (lasts != j.end() && lasts->is_number_integer() && *lasts > 0 ? lasts->get<int64_t>() : 300);
        asking_ = What::None;
        // One that ends before it can be used would be asked for again at once, and for ever.
        if (now >= until_ - 60) return access_.clear(), asking_ = What::Token, failed(end, a, "too_short", now);
        return;
    }
    if (a.status != 200) {
        if (a.status == 401) access_.clear();
        if ((a.status == 403 || a.status == 400) && !grant_->project.empty() && !bare_) {
            bare_ = true;  // just made, or theirs no longer: once more, as the sign-in's own
            asking_ = What::None;
            return;
        }
        return failed(end, a, word(of(j.is_object() ? j.value("error", nlohmann::json()) : j, "status")), now);
    }
    if (what == What::Events) {
        auto came = google::events(a.body);
        if (!came) return failed(end, a, "not_understood", now);
        events_ = std::move(*came);
        asking_ = What::None;
        return read(Service::Calendar, now);
    }
    if (what == What::Lists) {
        auto came = google::lists(a.body);
        if (!came) return failed(end, a, "not_understood", now);
        lists_ = std::move(*came);
        asking_ = What::None;
        const auto was = list_;
        const bool there = std::any_of(lists_.begin(), lists_.end(), [&](const auto& l) { return l.id == wanted_; });
        list_ = lists_.empty() ? "" : there ? wanted_ : lists_[0].id;
        if (list_ != was) tasks_.clear();  // another list's are not its
        listed_ = !lists_.empty();
        if (!listed_) read(Service::Tasks, now);
        return;
    }
    auto came = google::tasks(a.body);
    if (!came) return failed(end, a, "not_understood", now);
    tasks_ = std::move(*came);
    asking_ = What::None;
    listed_ = false;
    read(Service::Tasks, now);
}

Phase Account::phase(Service s) const {
    if (!grant_) return Phase::NoSignIn;
    if (!part(s).on) return Phase::Off;
    if (ended_) return Phase::Ended;
    if (!grant_->allows(scope(s))) return Phase::NotGranted;
    return part(s).phase;
}

Phase Account::phase() const {
    if (!grant_) return Phase::NoSignIn;
    if (ended_) return Phase::Ended;
    Phase out = Phase::Off;
    for (const auto worst : {Phase::NotGranted, Phase::Well, Phase::Asking, Phase::Refused, Phase::Unreachable})
        for (const auto s : {Service::Calendar, Service::Tasks})
            if (phase(s) == worst) out = worst;
    return out;
}

std::optional<int64_t> Account::age(Service s, int64_t now) const {
    const auto& p = part(s);
    return p.read ? std::optional(now - *p.read) : std::nullopt;
}

}  // namespace ivx::google
