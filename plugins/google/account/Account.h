// When Google is asked, for what, and what becomes of the answer. No network, no thread and no file: the owner says what sign-in
// there is, asks due(), makes the request and hands the answer to take(). One request at a time.
//
//  - It only reads. What was read stays while Google cannot be reached, and goes with the sign-in or when its service is switched off.
//  - Each service is read every five minutes. After Google answered with an error: first after 15 seconds, then twice as long
//    each time, up to five minutes. After no answer at all (no network, no name, not in time): 1 s doubling to a minute, with
//    jitter (common/net/Backoff.h), and at once when the network changes (netChanged).
//  - A sign-in that Google does not take any more is not tried again by itself: only another one, or the person (again()), helps.
//  - Times are of a clock that only goes on; `wall` is the car's date.
#pragma once

#include "Grant.h"
#include "Said.h"

#include <map>
#include <utility>

namespace ivx::google {

enum class Service { Calendar, Tasks };
inline constexpr int Services = 2;

enum class Phase {
    NoSignIn,     // there is none
    Off,          // the person does not use this service
    NotGranted,   // the sign-in does not allow it
    Asking,       // nothing has come yet
    Well,
    Unreachable,
    Refused,      // Google answers, and not with what was asked for
    Ended,        // Google does not take the sign-in any more: the person signs in again
};

struct Request {
    uint64_t number = 0;
    bool post = false;
    std::string url;
    std::map<std::string, std::string> headers;
    std::string body;
};
struct Answer {
    int status = 0;  // HTTP's; 0: none came
    std::string body;
};

class Account {
public:
    static constexpr int64_t kEvery = 5 * 60, kSoon = 15, kTimeout = 60;  // s
    static constexpr int kDays = 31;                                      // of the calendar, from today on

    void signIn(std::optional<Grant> grant, int64_t now);  // as it is now; the same again changes nothing
    void use(Service service, bool on, int64_t now);
    void choose(const std::string& list, int64_t now);      // the tasks of this one; one that is not there is the first
    void again(int64_t now);                                // the person asks for it: at once
    void netChanged(int64_t now);                           // the network changed: a service not reached is asked at once

    std::optional<Request> due(int64_t now, int64_t wall);
    void take(uint64_t number, const Answer& answer, int64_t now);

    const std::optional<Grant>& grant() const { return grant_; }
    Phase phase(Service service) const;
    Phase phase() const;  // of the account: the worst that a used service has
    std::optional<int64_t> age(Service service, int64_t now) const;  // since it was read
    const std::vector<Event>& events() const { return events_; }
    const std::vector<List>& lists() const { return lists_; }
    const std::vector<Task>& tasks() const { return tasks_; }
    const std::string& list() const { return list_; }        // whose tasks they are
    std::string why() { return std::exchange(why_, {}); }  // the last failure, for the log, once: the end, its status and one word

private:
    enum class What { None, Token, Events, Lists, Tasks };
    struct Part {
        bool on = true;
        int64_t next = 0;
        int failures = 0;
        std::optional<int64_t> read;
        Phase phase = Phase::Asking;  // of the last answer
    };
    Part& part(Service s) { return parts_[int(s)]; }
    const Part& part(Service s) const { return parts_[int(s)]; }
    bool used(Service s) const;
    void forget(Service s);
    void failed(const char* end, const Answer& answer, const std::string& said, int64_t now);
    void later(Part& p, Phase phase, int64_t now);
    void read(Service s, int64_t now);

    std::optional<Grant> grant_;
    Part parts_[Services];
    bool ended_ = false;
    std::string access_;
    int64_t until_ = 0;
    std::vector<Event> events_;
    std::vector<List> lists_;
    std::vector<Task> tasks_;
    std::string list_, wanted_, why_;
    What asking_ = What::None;
    Service for_ = Service::Calendar;
    bool listed_ = false;  // the lists have come, and the tasks are next
    bool bare_ = false;    // without the person's project, which may not carry this call
    int64_t asked_ = 0;
    uint64_t number_ = 0;
};

}  // namespace ivx::google
