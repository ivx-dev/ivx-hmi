// Fetch against a server on this machine; what Get does with hosts and time is //plugins/common:net_test's.
#include "Fetch.h"
#include "Server.h"

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <fstream>

using namespace ivx::feeds;
using ivx::net::reply;
namespace {
int failed = 0;
#define CHECK(x) ((x) ? void() : (void)(++failed, std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x)))

const std::string Feed = "<rss version=\"2.0\"><channel><item><title>One</title></item></channel></rss>";

struct One {
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<Fetched> came;
    Fetch fetch;
    explicit One(std::vector<Publisher> list, const std::string& scheme = "http")
        : fetch(std::move(list), [this](size_t, Fetched f) {
              const std::lock_guard lock(mutex);
              came.push_back(std::move(f));
              wake.notify_all();
          }, scheme) {}
    Fetched get(size_t i = 0, bool anew = false) {
        fetch.get(i, anew);
        std::unique_lock lock(mutex);  // system_clock: gcc 11's thread check does not know the other wait
        if (!wake.wait_until(lock, std::chrono::system_clock::now() + std::chrono::seconds(30), [this] { return !came.empty(); }))
            return {Fetched::New, {}, "NOTHING CAME"};
        Fetched f = std::move(came.front());
        came.pop_front();
        return f;
    }
};

void well() {
    ivx::net::Server s([&](const std::string& in) {
        if (in.find("If-None-Match: \"v1\"\r\n") != in.npos) return reply("304 Not Modified", "", "");
        return reply("200 OK", in.rfind("GET /a", 0) == 0 ? "ETag: \"v1\"\r\n" : "", Feed);
    });
    One one({{"a", "A", s.url("/a")}, {"b", "B", s.url("/b")}});
    const auto a = one.get();
    CHECK(a.what == Fetched::New && a.stories.size() == 1 && a.stories[0].title == "One");
    CHECK(one.get().what == Fetched::NotChanged);
    CHECK(one.get(0, true).what == Fetched::New);
    CHECK(one.get(1).what == Fetched::New && one.get(1).what == Fetched::New);  // each publisher's mark is its own
}

void answers() {
    struct { const char* status; Fetched::What what; } const All[] = {
        {"404 Not Found", Fetched::Refused}, {"403 Forbidden", Fetched::Refused}, {"429 Too Many", Fetched::Refused},
        {"503 Busy", Fetched::Unreachable}, {"408 Slow", Fetched::Unreachable}, {"200 OK", Fetched::NotAFeed}};
    for (const auto& c : All) {
        ivx::net::Server s([&](const std::string&) { return reply(c.status, "", "<html>sign in</html>"); });
        const auto f = One({{"x", "X", s.url()}}).get();
        CHECK(f.what == c.what && !f.problem.empty());
    }
    ivx::net::Server away([](const std::string&) { return reply("302 Found", "Location: https://elsewhere.test/\r\n", ""); });
    CHECK(One({{"x", "X", away.url()}}).get().what == Fetched::Refused);
}

// The hosts in plugin.yaml are those we ask: the installed ones, and no more.
void named(const char* yaml) {
    std::ifstream in(yaml);
    std::string line, found;
    while (std::getline(in, line))
        if (line.rfind("hosts:", 0) == 0) found = line.substr(0, line.find(']') + 1);
    std::string wanted = "hosts: [";
    for (const auto& h : hosts(publishers())) wanted += (wanted.back() == '[' ? "" : ", ") + h;
    CHECK(found == wanted + "]");
    if (found != wanted + "]") std::printf("wanted: %s]\n", wanted.c_str());
}
}  // namespace

int main(int argc, char** argv) {
    if (argc == 3) {  // the real publishers, by hand
        One real(publishers(), "https");
        for (int k = 0; k < 2; ++k)
            for (size_t i = 0; i < publishers().size(); ++i) {
                const auto f = real.get(i);
                std::printf("%s: %d, %zu stories %s\n", publishers()[i].id.c_str(), f.what, f.stories.size(), f.problem.c_str());
            }
        return 0;
    }
    well(), answers(), named(argc > 1 ? argv[1] : "plugin.yaml");
    std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
