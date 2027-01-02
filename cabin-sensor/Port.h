// The board's two serial ports, and the sending of its configuration (README.md).
#pragma once

#include <chrono>
#include <cstddef>
#include <iosfwd>
#include <string>
#include <utility>

namespace cabin_sensor {

class Port {
public:
    enum class Speed { Commands, Data };  // 115200 and 921600 baud, 8N1, no flow control

    Port() = default;
    ~Port() { close(); }
    Port(Port&& other) noexcept : fd_(std::exchange(other.fd_, -1)) {}
    Port& operator=(Port&& other) noexcept {
        std::swap(fd_, other.fd_);
        return *this;
    }

    // False, with errno. What had arrived before is thrown away.
    bool open(const std::string& path, Speed);
    void close();
    bool is_open() const { return fd_ >= 0; }

    // How many bytes came within `wait`; 0: none; -1: the port is gone (and closed).
    std::ptrdiff_t read(void* to, std::size_t size, std::chrono::milliseconds wait);
    bool write(const std::string& text);

private:
    int fd_ = -1;
};

// Sends each command of the file (lines beginning with % are comments) and waits for the board's answer to it. False at the
// first that the board refuses or does not answer: `error` names the command.
bool configure(Port& commands, std::istream& file, std::string& error,
               std::chrono::milliseconds patience = std::chrono::seconds(10));

}  // namespace cabin_sensor
