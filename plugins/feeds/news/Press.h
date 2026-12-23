#pragma once

// The publishers of the news, for its tests: a server on this machine that says what the test wants.
#include "Server.h"
#include <ctime>
#include <map>
#include <mutex>

struct Press {
    std::mutex mutex;
    std::map<std::string, std::string> says;   // "/bbc": the whole answer
    std::atomic<bool> silent = false;           // it takes the question and says nothing
    ivx::net::Server server{[this](const std::string& in) {
        while (silent) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        const std::lock_guard lock(mutex);
        const auto it = says.find(in.substr(4, in.find(' ', 4) - 4));
        return it == says.end() ? ivx::net::reply("503 Busy", "", "") : it->second;
    }};
    ~Press() { silent = false; }

    struct Story { std::string title, summary; int minutes; };
    void feed(const std::string& id, const std::vector<Story>& stories) {
        std::string body = "<rss version=\"2.0\"><channel>";
        for (const auto& s : stories) {
            char date[64];
            const time_t at = time(nullptr) - s.minutes * 60;
            tm t{};
            strftime(date, sizeof date, "%a, %d %b %Y %H:%M:%S +0000", gmtime_r(&at, &t));
            body += "<item><title>" + s.title + "</title><description>" + s.summary + "</description><pubDate>" + date + "</pubDate></item>";
        }
        answer(id, ivx::net::reply("200 OK", "", body + "</channel></rss>"));
    }
    void answer(const std::string& id, const std::string& whole) {
        const std::lock_guard lock(mutex);
        says["/" + id] = whole;
    }
    void closed() {
        const std::lock_guard lock(mutex);
        says.clear();
    }
    void usual() {
        feed("bbc", {{"Bridge opens", "The new bridge carries its first cars.", 5}, {"Rain in the north", "", 50},
                     {"Third", "", 60}, {"Fourth", "", 70}, {"Fifth", "", 80}});
        feed("dw", {{"Trains run again", "The strike is over.", 20}});
        answer("guardian", ivx::net::reply("403 Forbidden", "", "no"));
        answer("npr", ivx::net::reply("200 OK", "", "<html>please sign in</html>"));
    }
};
