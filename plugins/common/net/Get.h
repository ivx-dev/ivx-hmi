#pragma once

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace ivx::net {

using Headers = std::map<std::string, std::string>;  // names in small letters

struct Answer {
    enum What {
        Answered,    // `status`, `headers` and `body` are the server's, whatever it says (304, 404, 500 too)
        NoAnswer,    // no network, no such name, no trust in its certificate, or not in time
        NotAllowed,  // the address, or where the server sends us, is not one of the hosts: nobody there was asked
        TooLong,     // more than MaxBody
    } what = NoAnswer;
    long status = 0;
    Headers headers = {};
    std::string body = {};
    std::string problem = {};  // for the log, without the address: a query may be a person's
};

// What a plugin reads from the internet. One request after another, on a thread of its own, and only from the hosts it was
// made with, also when a server sends it elsewhere: they are those of the plugin's plugin.yaml, `hosts:`.
// This keeps an honest plugin to its word. It does not hold a dishonest one.
class Get {
public:
    static constexpr long Connect = 8, Whole = 25;      // s
    static constexpr size_t MaxBody = 4 * 1024 * 1024;  // unpacked
    static constexpr int Hops = 3;
    using Done = std::function<void(Answer)>;

    // `agent`: what it calls itself, "ivx-weather/0.1"; nothing of the car or the person. `hosts`: names, for https at
    // its own port; a test may give another `scheme` and "127.0.0.1:8080".
    Get(std::string agent, std::vector<std::string> hosts, std::string scheme = "https");
    ~Get();  // at once, also while a server or a name's resolution is silent; what was not answered is dropped
    Get(const Get&) = delete;

    // Returns at once. `done` is called once, on the thread of this; it must not destroy this.
    void ask(std::string url, Headers headers, Done done);
    // The same with a POST of `body`; the headers say what it is. Sent on elsewhere it is NotAllowed: a body goes to nobody else.
    void post(std::string url, Headers headers, std::string body, Done done);

private:
    struct Asked {
        std::string url;
        Headers headers;
        Done done;
        bool post = false;
        std::string body = {};
    };
    void run();
    Answer read(void* curl, const Asked& asked);
    int transfer(void* curl);
    bool allowed(const std::string& url) const;

    const std::string agent_, scheme_;
    const std::vector<std::string> hosts_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Asked> asked_;
    std::atomic<bool> ending_ = false;
    void* multi_ = nullptr;  // libcurl's, made before the thread and gone after it: what can wake a transfer
    std::thread thread_;
};

}  // namespace ivx::net
