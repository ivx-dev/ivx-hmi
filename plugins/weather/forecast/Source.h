// When the forecast is asked for, for where, and what becomes of the answer. No network and no thread: the owner
// asks due(), makes the request, and hands the answer to take(). One request at a time.
//
//  - The place is the car's as it is when it asks: the owner looks for it when wants() says so.
//  - The place is whole tenths of a degree (about 11 km); this code never has a finer one.
//  - Met.no's terms: not before the answer's Expires, and then with If-Modified-Since.
//  - Times are of a clock that only goes on: a car's date may jump.
//  - A service that did not answer (no network, no name, not in time) is asked again soon: 1 s doubling to a minute,
//    with jitter (common/net/Backoff.h), and at once when the network changes (netChanged). One that answered with an
//    error waits longer (kFirstRetry doubled up to kLeast); one that refuses us, kLeast.
#pragma once

#include "Forecast.h"

namespace ivx::weather {

struct Area {
    int latitude = 0;   // tenths of a degree
    int longitude = 0;
    bool operator==(const Area& o) const { return latitude == o.latitude && longitude == o.longitude; }
};
bool valid(Area area);

struct Request {
    uint64_t number = 0;
    std::string url;
    std::string modifiedSince;  // "" : none
};
struct Answer {
    int status = 0;  // HTTP's; 0: none came
    std::string body, date, expires, lastModified;
};

enum class State {
    NoPlace,      // nobody knows where the car is
    Loading,      // asked, nothing yet
    Ready,
    Unreachable,  // no forecast, and the service does not answer
};

// The service itself, whether or not an old forecast is still good.
enum class Service { Untried, Well, Unreachable, Refuses };

class Source {
public:
    static constexpr int64_t kLeast = 30 * 60;       // s between two requests that went well
    static constexpr int64_t kMost = 2 * 3600;       // however late Expires is
    static constexpr int64_t kKept = 6 * 3600;       // a forecast that could not be renewed
    static constexpr int64_t kFirstRetry = 60;       // after an error the service answered; doubled up to kLeast
    static constexpr int64_t kTimeout = 60;          // an answer after it is nobody's

    void place(std::optional<Area> area, int64_t now);

    bool wants(int64_t now) const { return !asking_ && now >= next_; }  // it would ask now, if it knew for where
    std::optional<Request> due(int64_t now);
    void take(uint64_t number, const Answer& answer, int64_t now);
    // The network changed: a service that did not answer is asked at once.
    void netChanged(int64_t now);

    State state(int64_t now) const;
    // Empty unless the state is Ready.
    const std::vector<Step>& steps(int64_t now) const;
    const std::optional<Area>& of() const { return of_; }  // what the steps are the forecast of
    // Seconds since the service last stood by this forecast.
    int64_t age(int64_t now) const { return now - confirmed_; }
    Service service() const { return service_; }  // as its last answer was
    const std::string& why() const { return why_; }  // the last request's failure; "" after one that went well

private:
    void forget(int64_t now);
    // `answered`: the service said something (an error); else nothing came, and it is asked again soon.
    void failed(std::string why, int64_t wait, int64_t now, Service service = Service::Unreachable, bool answered = true);
    bool kept(int64_t now) const { return !steps_.empty() && now - confirmed_ < kKept; }

    Service service_ = Service::Untried;
    std::optional<Area> area_;   // where the car is
    std::optional<Area> of_;     // what steps_ is the forecast of
    std::vector<Step> steps_;
    std::string modified_, why_;
    int64_t confirmed_ = 0, next_ = 0, asked_ = 0;
    int64_t retry_ = kFirstRetry;
    int unanswered_ = 0;  // failures in a row with no answer at all
    uint64_t number_ = 0;
    std::optional<Area> asking_;  // the request under way is for it
};

// How long an answer is fresh, from its own two dates; 0 when they do not say.
int64_t freshFor(const std::string& date, const std::string& expires);

}  // namespace ivx::weather
