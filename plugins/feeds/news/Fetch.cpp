#include "Fetch.h"

#include <algorithm>

namespace ivx::feeds {

std::vector<std::string> hosts(const std::vector<Publisher>& list) {
    std::vector<std::string> out;
    for (const auto& p : list) {
        const size_t from = p.url.find("://") + 3;
        const std::string host = p.url.substr(from, p.url.find('/', from) - from);
        if (std::find(out.begin(), out.end(), host) == out.end()) out.push_back(host);
    }
    return out;
}

Fetch::Fetch(std::vector<Publisher> list, Got got, const std::string& scheme)
    : list_(std::move(list)), got_(std::move(got)), get_("ivx-feeds/0.1", hosts(list_), scheme) {}

void Fetch::get(size_t publisher, bool anew) {
    net::Headers headers;
    {
        const std::lock_guard lock(mutex_);
        if (const auto known = etag_.find(publisher); !anew && known != etag_.end()) headers["If-None-Match"] = known->second;
    }
    get_.ask(list_.at(publisher).url, std::move(headers),
             [this, publisher](const net::Answer& a) { got_(publisher, understood(publisher, a)); });
}

Fetched Fetch::understood(size_t publisher, const net::Answer& a) {
    switch (a.what) {
    case net::Answer::Answered: break;
    case net::Answer::NoAnswer: return {Fetched::Unreachable, {}, a.problem};
    case net::Answer::NotAllowed: return {Fetched::Refused, {}, a.problem};
    case net::Answer::TooLong: return {Fetched::NotAFeed, {}, a.problem};
    }
    if (a.status == 304) return {Fetched::NotChanged, {}, {}};
    if (a.status != 200)  // 408 and 5xx: the server's trouble, not its no
        return {a.status == 408 || a.status >= 500 ? Fetched::Unreachable : Fetched::Refused, {}, "the server answers " + std::to_string(a.status)};
    Parsed p = parse(a.body);
    if (!p.ok) return {Fetched::NotAFeed, {}, p.problem};
    const auto etag = a.headers.find("etag");
    const std::lock_guard lock(mutex_);
    if (etag == a.headers.end()) etag_.erase(publisher);
    else etag_[publisher] = etag->second;
    return {Fetched::New, std::move(p.stories), {}};
}

}  // namespace ivx::feeds
