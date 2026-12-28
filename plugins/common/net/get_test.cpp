#include "Get.h"
#include "Server.h"

#include <chrono>
#include <cstdio>
#include <future>

using namespace ivx::net;
namespace {
int failed = 0;
#define CHECK(x) ((x) ? void() : (void)(++failed, std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x)))

struct Reader {
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<Answer> came;
    Get get;
    explicit Reader(std::vector<std::string> hosts, const std::string& scheme = "http") : get("ivx-test/1", std::move(hosts), scheme) {}
    Answer read(const std::string& url, Headers headers = {}) {
        get.ask(url, std::move(headers), [this](Answer a) {
            const std::lock_guard lock(mutex);
            came.push_back(std::move(a));
            wake.notify_all();
        });
        std::unique_lock lock(mutex);  // system_clock: gcc 11's thread check does not know the other wait
        if (!wake.wait_until(lock, std::chrono::system_clock::now() + std::chrono::seconds(20), [this] { return !came.empty(); }))
            return {Answer::NoAnswer, -1, {}, {}, "NOTHING CAME"};
        Answer a = std::move(came.front());
        came.pop_front();
        return a;
    }
};

void answers() {
    std::string seen;
    Server s([&](const std::string& in) {
        seen = in;
        if (in.rfind("GET /old", 0) == 0) return reply("304 Not Modified", "Date: today\r\n", "");
        if (in.rfind("GET /none", 0) == 0) return reply("404 Not Found", "", "no");
        return reply("200 OK", "ETag: \"v1\"\r\nExpires:  Wed, 23 Dec 2026 21:26:51 GMT \r\nX-Empty:\r\n", "words");
    });
    Reader r({s.host()});
    const auto a = r.read(s.url("/a?b=c"), {{"If-Modified-Since", "yesterday"}, {"If-None-Match", "\"v0\""}});
    CHECK(a.what == Answer::Answered && a.status == 200 && a.body == "words");
    CHECK(a.headers.at("etag") == "\"v1\"" && a.headers.at("expires") == "Wed, 23 Dec 2026 21:26:51 GMT" && a.headers.at("x-empty").empty());
    CHECK(seen.rfind("GET /a?b=c HTTP/1.1\r\n", 0) == 0);
    CHECK(seen.find("User-Agent: ivx-test/1\r\n") != seen.npos && seen.find("Cookie") == seen.npos);
    CHECK(seen.find("If-Modified-Since: yesterday\r\n") != seen.npos && seen.find("If-None-Match: \"v0\"\r\n") != seen.npos);
    const auto b = r.read(s.url("/old"));
    CHECK(b.status == 304 && b.body.empty() && b.headers.at("date") == "today" && !b.headers.count("etag"));
    CHECK(seen.find("If-None-Match") == seen.npos);  // the last one's headers were the last one's
    CHECK(r.read(s.url("/none")).status == 404);
}

void nothing() {
    std::string gone;
    { Server s([](const std::string&) { return ""; }); gone = s.host(); }
    Reader r({gone});
    const auto a = r.read("http://" + gone + "/secret");
    CHECK(a.what == Answer::NoAnswer && !a.problem.empty() && a.problem.find("secret") == a.problem.npos);
    Server big([](const std::string& in) { return reply("200 OK", "", std::string(Get::MaxBody + (in.rfind("GET /over", 0) == 0), ' ')); });
    Reader b({big.host()});
    CHECK(b.read(big.url("/over")).what == Answer::TooLong);
    CHECK(b.read(big.url()).body.size() == Get::MaxBody);  // and it goes on after that
}

// A service that is not there when the plugin starts and comes later is read by the same Get: nothing of the failure
// is kept (the owner, 28 December 2026). CONTROL: while it is not there, no answer.
void later() {
    int port = 0;
    { Server s([](const std::string&) { return ""; }); port = std::stoi(s.host().substr(10)); }
    const std::string host = "127.0.0.1:" + std::to_string(port);
    Reader r({host});
    CHECK(r.read("http://" + host + "/").what == Answer::NoAnswer);
    Server s([](const std::string&) { return reply("200 OK", "", "here now"); }, port);
    const auto a = r.read(s.url("/"));
    CHECK(a.what == Answer::Answered && a.status == 200 && a.body == "here now");
}

void elsewhere() {
    Server other([](const std::string&) { return reply("200 OK", "", "theirs"); });
    Server s([&](const std::string& in) {
        const std::string at = in.substr(4, in.find(' ', 4) - 4);
        const auto to = [](const std::string& where) { return reply("302 Found", "Location: " + where + "\r\n", ""); };
        return at == "/away" ? to(other.url()) : at == "/file" ? to("file:///etc/passwd") : at == "/round" ? to("/round")
             : at == "/here" ? to("/there") : reply("200 OK", "", "ours");
    });
    Reader r({s.host()});
    CHECK(r.read(s.url("/here")).body == "ours");
    for (const std::string& url : {s.url("/away"), s.url("/file"), s.url("/round"), other.url(), std::string("file:///etc/passwd"),
                                   "http://me:word@" + s.host() + "/", "http://" + s.host() + ".evil.test/", std::string("nonsense"), std::string()}) {
        const auto a = r.read(url);
        CHECK(a.what == Answer::NotAllowed && a.body.empty() && !a.problem.empty());
    }
    CHECK(other.calls == 0);
    CHECK(Reader({s.host(), other.host()}).read(s.url("/away")).body == "theirs");
    const int before = s.calls;
    CHECK(Reader({s.host()}, "https").read(s.url()).what == Answer::NotAllowed && s.calls == before);  // as installed
    CHECK(Reader({"a.test"}, "https").read("https://a.test:8443/").what == Answer::NotAllowed);        // its own port only
}

void posts() {
    std::string seen;
    Server other([](const std::string&) { return reply("200 OK", "", "theirs"); });
    Server s([&](const std::string& in) {
        seen = in;
        return in.rfind("POST /away", 0) == 0 ? reply("307 Temporary Redirect", "Location: " + other.url() + "\r\n", "") : reply("400 Bad Request", "", "why");
    });
    Reader r({s.host(), other.host()});
    const auto send = [&](const std::string& path) {
        std::promise<Answer> came;
        r.get.post(s.url(path), {{"content-type", "application/x-www-form-urlencoded"}}, "a=b&c=%20", [&](Answer a) { came.set_value(std::move(a)); });
        return came.get_future().get();
    };
    const auto a = send("/form");
    CHECK(a.what == Answer::Answered && a.status == 400 && a.body == "why");
    CHECK(seen.rfind("POST /form HTTP/1.1\r\n", 0) == 0 && seen.find("\r\n\r\na=b&c=%20") != seen.npos && seen.find("Content-Length: 9\r\n") != seen.npos);
    CHECK(seen.find("application/x-www-form-urlencoded\r\n") != seen.npos);
    CHECK(send("/away").what == Answer::NotAllowed && other.calls == 0);  // a body is not sent on, even to a host of ours
    CHECK(r.read(s.url("/then")).status == 400 && seen.rfind("GET /then ", 0) == 0 && seen.find("a=b") == seen.npos);
}

void ends() {  // while a server says nothing, and with more to ask
    std::atomic<bool> hold{true};
    Server s([&](const std::string&) {
        while (hold) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        return std::string();
    });
    int done = 0;
    std::chrono::steady_clock::time_point from;
    {
        Get g("ivx-test/1", {s.host()}, "http");
        for (int i = 0; i < 3; ++i) g.ask(s.url(), {}, [&](Answer) { ++done; });
        while (!s.calls) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        from = std::chrono::steady_clock::now();
    }
    CHECK(done == 0 && std::chrono::steady_clock::now() - from < std::chrono::milliseconds(500));
    hold = false;
}
}  // namespace

int main(int argc, char** argv) {
    for (int i = 2; i < argc; ++i) {  // HOST URL...: the real ones, by hand
        const auto a = Reader({argv[1]}, "https").read(argv[i]);
        std::printf("%d %ld %zu bytes %s\n", a.what, a.status, a.body.size(), a.problem.c_str());
    }
    answers(), nothing(), later(), elsewhere(), posts(), ends();
    std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
