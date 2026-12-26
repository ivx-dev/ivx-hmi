#include "Get.h"

#include <curl/curl.h>

#include <cctype>
#include <memory>
#include <string_view>

namespace ivx::net {
namespace {

using Url = std::unique_ptr<CURLU, decltype(&curl_url_cleanup)>;

std::string part(CURLU* url, CURLUPart which, unsigned flags = 0) {
    char* s = nullptr;
    if (curl_url_get(url, which, &s, flags) != CURLUE_OK) return {};
    std::string out = s;
    curl_free(s);
    return out;
}

size_t takeBody(char* s, size_t, size_t n, void* to) {
    auto& body = *static_cast<std::string*>(to);
    if (body.size() + n > Get::MaxBody) return 0;
    body.append(s, n);
    return n;
}

size_t takeHeader(char* s, size_t, size_t n, void* to) {
    auto& headers = *static_cast<Headers*>(to);
    const std::string_view line(s, n);
    const size_t colon = line.find(':');
    if (colon == line.npos || headers.size() >= 64) return n;
    std::string name(line.substr(0, colon));
    for (char& c : name) c = char(std::tolower((unsigned char)c));
    const size_t from = line.find_first_not_of(" \t\r\n", colon + 1), end = line.find_last_not_of(" \t\r\n");
    headers[name] = from == line.npos ? "" : std::string(line.substr(from, end - from + 1));
    return n;
}

}  // namespace

Get::Get(std::string agent, std::vector<std::string> hosts, std::string scheme)
    : agent_(std::move(agent)), scheme_(std::move(scheme)), hosts_(std::move(hosts)) {
    static const CURLcode once = curl_global_init(CURL_GLOBAL_DEFAULT);
    (void)once;
    multi_ = curl_multi_init();
#if LIBCURL_VERSION_NUM >= 0x081400
    if (multi_) curl_multi_setopt(multi_, CURLMOPT_QUICK_EXIT, 1L);
#endif
    thread_ = std::thread([this] { run(); });
}

Get::~Get() {
    {
        const std::lock_guard lock(mutex_);
        ending_ = true;
    }
    wake_.notify_all();
    if (multi_) curl_multi_wakeup(multi_);
    thread_.join();
    if (multi_) curl_multi_cleanup(multi_);
}

void Get::ask(std::string url, Headers headers, Done done) {
    {
        const std::lock_guard lock(mutex_);
        asked_.push_back({std::move(url), std::move(headers), std::move(done)});
    }
    wake_.notify_all();
}

void Get::post(std::string url, Headers headers, std::string body, Done done) {
    {
        const std::lock_guard lock(mutex_);
        asked_.push_back({std::move(url), std::move(headers), std::move(done), true, std::move(body)});
    }
    wake_.notify_all();
}

bool Get::allowed(const std::string& url) const {
    const Url u(curl_url(), curl_url_cleanup);
    if (!u || curl_url_set(u.get(), CURLUPART_URL, url.c_str(), 0) != CURLUE_OK) return false;
    if (part(u.get(), CURLUPART_SCHEME) != scheme_ || !part(u.get(), CURLUPART_USER).empty()) return false;
    std::string host = part(u.get(), CURLUPART_HOST);
    if (const std::string port = part(u.get(), CURLUPART_PORT, CURLU_NO_DEFAULT_PORT); !port.empty()) host += ":" + port;
    for (const auto& h : hosts_)
        if (h == host) return true;
    return false;
}

void Get::run() {
    const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(), curl_easy_cleanup);
    std::unique_lock lock(mutex_);
    while (true) {
        wake_.wait(lock, [this] { return ending_ || !asked_.empty(); });
        if (ending_) return;
        const Asked next = std::move(asked_.front());
        asked_.pop_front();
        lock.unlock();
        Answer a;
        if (curl && multi_) a = read(curl.get(), next);
        else a.problem = "libcurl did not start";
        if (ending_) return;
        next.done(std::move(a));
        lock.lock();
    }
}

// As curl_easy_perform, but the end of this wakes it.
int Get::transfer(void* curl) {
    if (curl_multi_add_handle(multi_, curl) != CURLM_OK) return CURLE_FAILED_INIT;
    int running = 1, left = 0, result = CURLE_ABORTED_BY_CALLBACK;
    while (!ending_ && curl_multi_perform(multi_, &running) == CURLM_OK && running)
        if (curl_multi_poll(multi_, nullptr, 0, 1000, nullptr) != CURLM_OK) break;
    while (const CURLMsg* m = curl_multi_info_read(multi_, &left))
        if (m->msg == CURLMSG_DONE) result = m->data.result;
    curl_multi_remove_handle(multi_, curl);
    return result;
}

Answer Get::read(void* handle, const Asked& asked) {
    CURL* curl = handle;
    std::string url = asked.url;
    std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers(nullptr, curl_slist_free_all);
    for (const auto& [name, value] : asked.headers)
        if (curl_slist* more = curl_slist_append(headers.get(), (name + ": " + value).c_str())) {
            headers.release();
            headers.reset(more);
        }
    for (int hop = 0; hop <= Hops; ++hop) {
        Answer a;
        if (!allowed(url)) {
            a.what = Answer::NotAllowed;
            a.problem = hop ? "sent to a host that is not one of ours" : "not one of our hosts";
            return a;
        }
        curl_easy_reset(curl);  // keeps the connections
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_USERAGENT, agent_.c_str());
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers.get());
        curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, Connect);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, Whole);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &a.body);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, takeBody);
        curl_easy_setopt(curl, CURLOPT_HEADERDATA, &a.headers);
        curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, takeHeader);
        curl_easy_setopt(curl, CURLOPT_QUICK_EXIT, 1L);  // does not wait for a name that is still being looked up
        if (asked.post) {
            curl_easy_setopt(curl, CURLOPT_POST, 1L);
            curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, curl_off_t(asked.body.size()));
            curl_easy_setopt(curl, CURLOPT_POSTFIELDS, asked.body.c_str());
        }
        const auto r = CURLcode(transfer(curl));
        if (r != CURLE_OK) {
            const bool full = r == CURLE_WRITE_ERROR;
            return {full ? Answer::TooLong : Answer::NoAnswer, 0, {}, {}, full ? "a longer answer than we take" : curl_easy_strerror(r)};
        }
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &a.status);
        char* to = nullptr;
        curl_easy_getinfo(curl, CURLINFO_REDIRECT_URL, &to);
        if (!to) {
            a.what = Answer::Answered;
            return a;
        }
        if (asked.post) return {Answer::NotAllowed, 0, {}, {}, "sent on with a body"};
        url = to;
    }
    return {Answer::NotAllowed, 0, {}, {}, "sent on too many times"};
}

}  // namespace ivx::net
