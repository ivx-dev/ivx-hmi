#include "Port.h"

#include <cerrno>
#include <istream>

#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

namespace cabin_sensor {

bool Port::open(const std::string& path, Speed speed) {
    close();
    fd_ = ::open(path.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
    if (fd_ < 0) return false;
    termios t{};
    const speed_t baud = speed == Speed::Data ? B921600 : B115200;
    if (tcgetattr(fd_, &t) == 0) {
        cfmakeraw(&t);
        t.c_cflag &= ~static_cast<tcflag_t>(CSTOPB | PARENB | CRTSCTS);
        t.c_cflag |= CLOCAL | CREAD;
        t.c_cc[VMIN] = 0;
        t.c_cc[VTIME] = 0;
        if (cfsetispeed(&t, baud) == 0 && cfsetospeed(&t, baud) == 0 && tcsetattr(fd_, TCSANOW, &t) == 0) {
            tcflush(fd_, TCIOFLUSH);
            return true;
        }
    }
    const int why = errno;
    close();
    errno = why;
    return false;
}

void Port::close() {
    if (fd_ >= 0) ::close(fd_);
    fd_ = -1;
}

std::ptrdiff_t Port::read(void* to, std::size_t size, std::chrono::milliseconds wait) {
    if (fd_ < 0) return -1;
    pollfd p{fd_, POLLIN, 0};
    const int ready = ::poll(&p, 1, static_cast<int>(wait.count()));
    if (ready == 0 || (ready < 0 && errno == EINTR)) return 0;
    if (ready > 0 && (p.revents & POLLIN)) {
        const ssize_t n = ::read(fd_, to, size);
        if (n > 0) return n;
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) return 0;
    }
    close();
    return -1;
}

bool Port::write(const std::string& text) {
    std::size_t at = 0;
    while (fd_ >= 0 && at < text.size()) {
        pollfd p{fd_, POLLOUT, 0};
        if (::poll(&p, 1, 2000) <= 0) return false;
        const ssize_t n = ::write(fd_, text.data() + at, text.size() - at);
        if (n > 0) at += static_cast<std::size_t>(n);
        else if (errno != EAGAIN && errno != EINTR) return false;
    }
    return fd_ >= 0;
}

bool configure(Port& commands, std::istream& file, std::string& error, std::chrono::milliseconds patience) {
    using Clock = std::chrono::steady_clock;
    static const std::string Prompt = "mmwDemo:/>";
    std::string command;
    while (std::getline(file, command)) {
        while (!command.empty() && (command.back() == '\r' || command.back() == ' ')) command.pop_back();
        if (command.empty() || command[0] == '%') continue;
        const auto fail = [&](const std::string& why) {
            error = "\"" + command + "\": " + why;
            return false;
        };
        if (!commands.write(command + "\n")) return fail("the command port does not take it");
        std::string answer;
        const auto until = Clock::now() + patience;
        while (answer.find(Prompt) == std::string::npos) {
            if (Clock::now() >= until) return fail("no answer");
            char part[256];
            const auto n = commands.read(part, sizeof part, std::chrono::milliseconds(50));
            if (n < 0) return fail("the command port is gone");
            answer.append(part, static_cast<std::size_t>(n));
            if (answer.size() > 65536) return fail("no answer that makes sense");
        }
        if (answer.find("Error") != std::string::npos || answer.find("not recognized") != std::string::npos ||
            answer.find("Done") == std::string::npos)
            return fail("the board refused it");
    }
    return true;
}

}  // namespace cabin_sensor
