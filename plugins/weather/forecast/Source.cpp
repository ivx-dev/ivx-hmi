#include "Source.h"

#include "Backoff.h"

#include <algorithm>
#include <cstdlib>
#include <ctime>

namespace ivx::weather {
namespace {

std::string degrees(int tenths) {
    const int whole = std::abs(tenths);
    return (tenths < 0 ? "-" : "") + std::to_string(whole / 10) + "." + std::to_string(whole % 10);
}

// The forecast of the next area serves as well: a car on the line between two must not ask at each crossing.
bool near(Area a, Area b) {
    int across = std::abs(a.longitude - b.longitude);
    across = std::min(across, 3600 - across);
    return std::abs(a.latitude - b.latitude) <= 1 && across <= 1;
}

std::optional<int64_t> httpDate(const std::string& text) {
    std::tm t{};
    const char* end = strptime(text.c_str(), "%a, %d %b %Y %H:%M:%S GMT", &t);
    if (!end || *end) return {};
    return timegm(&t);
}

}  // namespace

bool valid(Area a) { return std::abs(a.latitude) <= 900 && std::abs(a.longitude) <= 1800; }

int64_t freshFor(const std::string& date, const std::string& expires) {
    const auto from = httpDate(date), to = httpDate(expires);
    return from && to ? std::max<int64_t>(*to - *from, 0) : 0;
}

void Source::forget(int64_t now) {
    steps_.clear();
    of_.reset();
    asking_.reset();
    modified_.clear();
    why_.clear();
    retry_ = kFirstRetry;
    unanswered_ = 0;
    next_ = now;
}

void Source::place(std::optional<Area> area, int64_t now) {
    if (area && !valid(*area)) return;
    area_ = area;
    // Unknown for a while, in a tunnel or a garage: the forecast stays.
    if (!area) return;
    const auto& held = asking_ ? asking_ : of_;
    if (held && !near(*held, *area)) forget(now);
}

std::optional<Request> Source::due(int64_t now) {
    if (asking_ && now - asked_ >= kTimeout) failed("the weather service did not answer", 0, now, Service::Unreachable, false);
    if (!area_ || !wants(now)) return {};
    asking_ = area_;
    asked_ = now;
    Request out{.number = ++number_,
                .url = "https://api.met.no/weatherapi/locationforecast/2.0/complete?lat=" + degrees(area_->latitude) +
                       "&lon=" + degrees(area_->longitude)};
    if (kept(now) && of_ == area_) out.modifiedSince = modified_;
    return out;
}

void Source::failed(std::string why, int64_t wait, int64_t now, Service service, bool answered) {
    service_ = service;
    asking_.reset();
    why_ = std::move(why);
    if (!answered) {
        next_ = now + ivx::net::retryWait(++unanswered_);
        return;
    }
    unanswered_ = 0;
    next_ = now + std::max(wait, retry_);
    retry_ = std::min(retry_ * 2, kLeast);
}

void Source::netChanged(int64_t now) {
    if (unanswered_ && !asking_) next_ = std::min(next_, now);
}

void Source::take(uint64_t number, const Answer& answer, int64_t now) {
    if (number != number_ || !asking_) return;  // of a place that is no longer
    const bool same = answer.status == 304 && kept(now) && of_ == asking_;
    if (!same) {
        if (answer.status == 0) return failed("the weather service did not answer", 0, now, Service::Unreachable, false);
        // It refuses us, or asks for fewer requests: no second try soon.
        if (answer.status == 403 || answer.status == 429)
            return failed("the weather service refuses: " + std::to_string(answer.status), kLeast, now, Service::Refuses);
        if (answer.status != 200)
            return failed("the weather service answered " + std::to_string(answer.status), 0, now);
        std::string why;
        auto steps = read(answer.body, why);
        if (steps.empty()) return failed(why, 0, now);
        steps_ = std::move(steps);
        modified_ = answer.lastModified;
        of_ = asking_;
    }
    asking_.reset();
    confirmed_ = now;
    service_ = Service::Well;
    why_.clear();
    retry_ = kFirstRetry;
    unanswered_ = 0;
    next_ = now + std::clamp(freshFor(answer.date, answer.expires), kLeast, kMost);
}

State Source::state(int64_t now) const {
    if (kept(now)) return State::Ready;
    if (!area_) return State::NoPlace;
    return why_.empty() ? State::Loading : State::Unreachable;
}

const std::vector<Step>& Source::steps(int64_t now) const {
    static const std::vector<Step> none;
    return state(now) == State::Ready ? steps_ : none;
}

}  // namespace ivx::weather
