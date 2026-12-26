// A server on this machine for tests, plain HTTP: one request, one answer, one connection.
#pragma once

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <thread>

namespace ivx::net {

// `answer` has the whole request and gives the whole reply; it is called on the server's thread.
class Server {
public:
    explicit Server(std::function<std::string(const std::string&)> answer, int port = 0) : answer_(std::move(answer)) {
        fd_ = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        a.sin_port = htons(uint16_t(port));  // 0: any that is free
        const int again = 1;
        setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &again, sizeof again);
        socklen_t n = sizeof a;
        if (bind(fd_, reinterpret_cast<sockaddr*>(&a), n) || listen(fd_, 8) || getsockname(fd_, reinterpret_cast<sockaddr*>(&a), &n))
            std::perror("server"), std::exit(2);
        port_ = ntohs(a.sin_port);
        thread_ = std::thread([this] {
            for (int c; (c = accept(fd_, nullptr, nullptr)) >= 0; close(c)) {
                std::string in;
                char b[4096];
                for (ssize_t k; in.find("\r\n\r\n") == in.npos && (k = ::read(c, b, sizeof b)) > 0;) in.append(b, size_t(k));
                // The body that a POST says it has.
                const size_t head = in.find("\r\n\r\n"), says = in.find("Content-Length: ");
                if (head != in.npos && says < head)
                    for (ssize_t k; in.size() < head + 4 + std::strtoul(in.c_str() + says + 16, nullptr, 10) && (k = ::read(c, b, sizeof b)) > 0;) in.append(b, size_t(k));
                ++calls;
                const std::string out = answer_(in);
                for (size_t at = 0; at < out.size();) {
                    const ssize_t k = send(c, out.data() + at, out.size() - at, MSG_NOSIGNAL);
                    if (k <= 0) break;
                    at += size_t(k);
                }
            }
        });
    }
    ~Server() {
        shutdown(fd_, SHUT_RDWR);
        thread_.join();
        close(fd_);
    }
    std::string host() const { return "127.0.0.1:" + std::to_string(port_); }
    std::string url(const std::string& path = "/") const { return "http://" + host() + path; }
    std::atomic<int> calls{0};

private:
    std::function<std::string(const std::string&)> answer_;
    int fd_, port_ = 0;
    std::thread thread_;
};

inline std::string reply(const std::string& status, const std::string& headers, const std::string& body) {
    return "HTTP/1.1 " + status + "\r\n" + headers + "Content-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
}

}  // namespace ivx::net
