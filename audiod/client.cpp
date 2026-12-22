// ivx-audiod-client: speaks the audio port, for tests on a target (which has no Python).
//
//   ivx-audiod-client [--socket PATH] [--hello NAME] [--for SECONDS] [REQUEST...]
//
// Sends each REQUEST, a JSON object without "id", which it adds: 1, 2, ... Prints every
// packet that comes, one per line, then CLOSED if the service ends the connection. Who
// it is, is what the service finds out; --hello only claims it. Exit 0; 1: no connection.
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <vector>

int main(int argc, char** argv) {
    std::string path = "/run/ivx/audio.sock", hello;
    double seconds = 2;
    std::vector<std::string> requests;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--socket" && i + 1 < argc) path = argv[++i];
        else if (a == "--hello" && i + 1 < argc) hello = argv[++i];
        else if (a == "--for" && i + 1 < argc) seconds = std::atof(argv[++i]);
        else if (a.size() > 2 && a.front() == '{' && a.back() == '}') requests.push_back(a);
        else return std::fprintf(stderr, "ivx-audiod-client: what is '%s'?\n", a.c_str()), 2;
    }
    sockaddr_un at{};
    at.sun_family = AF_UNIX;
    if (path.size() >= sizeof at.sun_path) return 2;
    std::memcpy(at.sun_path, path.c_str(), path.size());
    const int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    if (fd < 0 || connect(fd, reinterpret_cast<sockaddr*>(&at), sizeof at)) return std::perror(path.c_str()), 1;
    if (!hello.empty()) requests.insert(requests.begin(), "{\"op\": \"Hello\", \"client\": \"" + hello + "\"}");
    int id = 0;
    for (const auto& r : requests) {
        const std::string packet = "{\"id\": " + std::to_string(++id) + ", " + r.substr(1);
        if (send(fd, packet.data(), packet.size(), MSG_NOSIGNAL) < 0) std::printf("ERROR %s\n", std::strerror(errno));
    }
    const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
    std::vector<char> buffer(65536);
    for (;;) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now()).count();
        pollfd p{fd, POLLIN, 0};
        if (left <= 0 || poll(&p, 1, int(left)) <= 0) return 0;
        const auto n = recv(fd, buffer.data(), buffer.size(), 0);
        if (n <= 0) return std::puts(n ? std::strerror(errno) : "CLOSED"), 0;
        std::printf("%.*s\n", int(n), buffer.data());
        std::fflush(stdout);  // read while it runs
    }
}
