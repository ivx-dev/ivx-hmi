// The ReSpeaker array's parameters (Respeaker.h): the transfers, the board's file, the look at the array, usbfs.
#include "Respeaker.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <linux/usbdevice_fs.h>
#include <sstream>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace ivx::audio::respeaker {

namespace {

void put32(std::vector<uint8_t>& b, uint32_t v) {
    for (int i = 0; i < 4; i++) b.push_back(uint8_t(v >> (8 * i)));
}
int32_t get32(const uint8_t* b) { return int32_t(uint32_t(b[0]) | uint32_t(b[1]) << 8 | uint32_t(b[2]) << 16 | uint32_t(b[3]) << 24); }

std::string number(double v) {
    char s[32];
    std::snprintf(s, sizeof s, "%g", v);
    return s;
}

// read as written: an int exactly, a float to the float32 it was sent as (and the device's own rounding: 0.1 %)
bool same(const Param& p, double want, double got) {
    if (p.integer) return std::lround(want) == std::lround(got);
    return std::fabs(got - double(float(want))) <= 1e-3 * std::max(1.0, std::fabs(want));
}

std::string trim(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

std::string readFile(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "re");
    if (!f) return {};
    char buf[64];
    const size_t n = std::fread(buf, 1, sizeof buf - 1, f);
    std::fclose(f);
    return trim(std::string(buf, n));
}

class LinuxUsb final : public Usb {
public:
    explicit LinuxUsb(std::string sys) : sys_(std::move(sys)) {}
    ~LinuxUsb() override { close(); }
    std::string present() override {
        std::string at;
        if (DIR* d = ::opendir(sys_.c_str())) {
            while (dirent* e = ::readdir(d)) {
                const std::string dir = sys_ + "/" + e->d_name;
                if (readFile(dir + "/idVendor") != "2886" || readFile(dir + "/idProduct") != "0018") continue;
                const auto bus = readFile(dir + "/busnum"), dev = readFile(dir + "/devnum");
                if (bus.empty() || dev.empty()) continue;
                char node[48];
                std::snprintf(node, sizeof node, "/dev/bus/usb/%03d/%03d", std::atoi(bus.c_str()), std::atoi(dev.c_str()));
                at = node;
                break;
            }
            ::closedir(d);
        }
        if (at != node_) close();
        node_ = at;
        return at;
    }
    bool write(uint16_t index, const std::vector<uint8_t>& payload) override {
        std::vector<uint8_t> b = payload;
        return transfer(0x40, 0, index, b.data(), uint16_t(b.size()));  // OUT | VENDOR | DEVICE
    }
    bool read(uint16_t value, uint16_t index, uint8_t reply[8]) override {
        return transfer(0xC0, value, index, reply, 8);  // IN | VENDOR | DEVICE
    }

private:
    std::string sys_;
    bool transfer(uint8_t type, uint16_t value, uint16_t index, uint8_t* data, uint16_t length) {
        if (fd_ < 0 && !node_.empty()) fd_ = ::open(node_.c_str(), O_RDWR | O_CLOEXEC);
        if (fd_ < 0) return false;
        usbdevfs_ctrltransfer c{};
        c.bRequestType = type;
        c.bRequest = 0;
        c.wValue = value;
        c.wIndex = index;
        c.wLength = length;
        c.timeout = TransferMs;
        c.data = data;
        if (::ioctl(fd_, USBDEVFS_CONTROL, &c) < 0) {
            close();  // a replug, or a device that went away: opened again at the next look
            return false;
        }
        return true;
    }
    void close() {
        if (fd_ >= 0) ::close(fd_);
        fd_ = -1;
    }
    std::string node_;
    int fd_ = -1;
};

}  // namespace

std::vector<uint8_t> writePayload(const Param& p, double value) {
    std::vector<uint8_t> b;
    put32(b, p.offset);
    if (p.integer) {
        put32(b, uint32_t(int32_t(std::lround(value))));
        put32(b, 1);
    } else {
        const float f = float(value);
        uint32_t bits;
        std::memcpy(&bits, &f, 4);
        put32(b, bits);
        put32(b, 0);
    }
    return b;
}

uint16_t readValue(const Param& p) { return uint16_t(0x80 | p.offset | (p.integer ? 0x40 : 0)); }

double decode(const Param& p, const uint8_t reply[8]) {
    const int32_t m = get32(reply), e = get32(reply + 4);
    return p.integer ? double(m) : std::ldexp(double(m), e);
}

std::unique_ptr<Usb> linuxUsb(const std::string& sys) { return std::make_unique<LinuxUsb>(sys); }

Config readConfig(const std::string& text) {
    Config c;
    std::istringstream in(text);
    std::string line;
    for (int n = 1; std::getline(in, line); n++) {
        line = trim(line.substr(0, line.find('#')));
        if (line.empty()) continue;
        const auto eq = line.find('=');
        const std::string name = trim(line.substr(0, eq)), raw = eq == std::string::npos ? "" : trim(line.substr(eq + 1));
        const Param* p = param(name);
        char* end = nullptr;
        const double v = raw.empty() ? 0 : std::strtod(raw.c_str(), &end);
        std::string why;
        if (eq == std::string::npos) why = "no NAME=VALUE";
        else if (!p) why = "no such parameter of the array: " + name;
        else if (raw.empty() || *end != '\0') why = name + ": not a number: " + raw;
        else if (!(v >= p->min && v <= p->max)) why = name + ": " + raw + " is outside " + number(p->min) + ".." + number(p->max);
        else if (p->integer && v != std::floor(v)) why = name + ": a whole number is wanted: " + raw;
        if (!why.empty()) {
            c.problems.push_back("line " + std::to_string(n) + ": " + why);
            continue;
        }
        c.values.emplace_back(p, v);
    }
    return c;
}

bool Array::readBack(std::string& read, std::string& wrong) {
    read.clear();
    wrong.clear();
    json_.clear();
    for (const auto& [p, v] : values_) {
        uint8_t reply[8] = {};
        if (!usb_.read(readValue(*p), p->id, reply)) {  // the first that fails ends the look: nothing more is tried
            wrong += std::string(wrong.empty() ? "" : ", ") + p->name + " (no answer)";
            json_.clear();
            return false;
        }
        const double d = decode(*p, reply);
        const std::string got = number(d);
        if (!same(*p, v, d)) wrong += std::string(wrong.empty() ? "" : ", ") + p->name;
        read += std::string(read.empty() ? "" : " ") + p->name + "=" + got;
        json_ += std::string(json_.empty() ? "" : ",") + "\"" + p->name + "\":" + got;
    }
    return true;
}

std::string Array::stateJson() const {
    if (at_.empty()) return "{\"array\":\"gone\"}";
    return std::string("{\"array\":\"") + (holds() ? "held" : "not held") + "\",\"at\":\"" + at_ + "\",\"values\":{" + json_ + "}}";
}

void Array::error(long nowMs, const std::string& line) {
    if (nowMs < errorAt_) return;
    say_(Level::Error, line);
    errorAt_ = nowMs + ErrorEveryMs;
}

bool Array::tick(long nowMs) {
    const std::string where = usb_.present();
    if (where.empty()) {
        if (!at_.empty()) say_(Level::Info, "the ReSpeaker array at " + at_ + " is gone");
        at_.clear();
        good_ = 0;
        retryAt_ = 0;
        wait_ = RetryFirstMs;
        return false;
    }
    if (where != at_) {  // found, or replugged: at its defaults, to be set
        at_ = where;
        good_ = 0;
        retryAt_ = 0;
        wait_ = RetryFirstMs;
    }
    if (values_.empty()) return false;
    if (!problems_.empty() && !told_) {  // a line not taken: what is good is set, but the board's levels never hold
        told_ = true;
        std::string lines;
        for (const auto& p : problems_) lines += std::string(lines.empty() ? "" : "; ") + p;
        say_(Level::Error, "the ReSpeaker array's values are not all taken (" + lines +
                               "): the rest is set, but they are not said to hold, and Nina keeps the shipped levels");
    }
    std::string read, wrong;
    if (good_ > 0) {  // set: read back at every look, for a USB reset or the firmware's restart keeps its place on the bus
        const bool answered = readBack(read, wrong);
        if (answered && wrong.empty()) {
            if (++good_ == Good) say_(Level::Info, "the ReSpeaker array at " + at_ + ": values hold (" + read + ")");
            return holds();
        }
        good_ = 0;
        retryAt_ = 0;
        wait_ = RetryFirstMs;
        error(nowMs, "the ReSpeaker array at " + at_ + ": its values were lost (" + wrong + "; read back " + read + "): set again");
        if (!answered) return false;  // no answer: set at the next look, not now
    }
    if (nowMs < retryAt_) return false;
    std::string set;
    bool answered = true;
    for (const auto& [p, v] : values_) {
        answered = usb_.write(p->id, writePayload(*p, v));
        set += std::string(set.empty() ? "" : " ") + p->name + "=" + number(v) + (answered ? "" : " (no answer)");
        if (!answered) break;  // the first that fails ends the look
    }
    if (answered) answered = readBack(read, wrong);
    if (answered && wrong.empty()) {
        good_ = 1;
        say_(Level::Info, "the ReSpeaker array at " + at_ + ": values set " + set + "; read back " + read);
        return false;  // held at the next good look
    }
    retryAt_ = nowMs + wait_;
    if (!answered && wrong.empty()) wrong = "no answer";
    error(nowMs, "the ReSpeaker array at " + at_ + ": its values do not hold (" + wrong + "): set " + set + "; read back " + read +
                     "; tried again in " + std::to_string(wait_ / 1000) +
                     " s. Until they hold its own gain may be on: its echo canceller then takes away nothing, and Nina hears "
                     "her own voice as the person's; she keeps the shipped levels");
    wait_ = std::min(wait_ * 2, RetryMostMs);
    return false;
}

void StateFile::put(const std::string& json) {
    if (json == written_) return;
    if (writeState(path_, json)) {
        written_ = json;
        failed_ = false;
        return;
    }
    const int why = errno;
    ::unlink(path_.c_str());  // a stale "held" is worse than none: she keeps the shipped levels without it
    written_.clear();
    if (!failed_) say_(std::string("the ReSpeaker array's state not written to ") + path_ + " (" + std::strerror(why) + "): removed");
    failed_ = true;
}

std::optional<double> Directions::read(const Param& p) {
    uint8_t reply[8] = {};
    if (!usb_.read(readValue(p), p.id, reply)) return std::nullopt;
    return decode(p, reply);
}

bool Directions::look(uint64_t now) {
    const auto voice = read(VoiceActivity);
    if (!voice) return false;
    std::optional<double> from;
    if (*voice == 1) {
        from = read(DoaAngle);
        if (!from) return false;
    }
    std::lock_guard<std::mutex> lock(m_);
    while (!kept_.empty() && kept_.front().at + KeepMs < now) kept_.pop_front();
    if (from && *from >= DoaAngle.min && *from <= DoaAngle.max) kept_.push_back({now, uint16_t(*from)});
    return true;
}

std::vector<Directions::Reading> Directions::between(uint64_t begins, uint64_t ends) const {
    std::vector<Reading> in;
    {
        std::lock_guard<std::mutex> lock(m_);
        for (const auto& r : kept_)
            if (r.at >= begins && r.at <= ends) in.push_back(r);
    }
    if (in.size() <= Most) return in;
    std::vector<Reading> some;
    for (size_t i = 0; i < Most; i++) some.push_back(in[i * (in.size() - 1) / (Most - 1)]);
    return some;
}

void Watch::start() {
    if (thread_.joinable()) return;
    stop_ = false;
    thread_ = std::thread([this] {
        const auto ms = [] { return long(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); };
        const long t0 = ms();
        long next = t0, nextVoice = t0;  // the next look at the array's values, and at where it hears a voice
        bool answers = false;
        std::unique_lock<std::mutex> lock(m_);
        while (!stop_) {
            lock.unlock();
            if (ms() >= next) {
                array_.tick(ms() - t0);
                state_.put(array_.stateJson());
                answers = array_.there();
                next = ms() + period_;
            }
            if (directions_ && answers && ms() >= nextVoice) {
                answers = directions_->look(uint64_t(ms()));
                nextVoice = ms() + directions_->everyMs();
            }
            const long wait = (directions_ && answers ? std::min(next, nextVoice) : next) - ms();
            lock.lock();
            cv_.wait_for(lock, std::chrono::milliseconds(std::max(wait, 1L)), [this] { return stop_; });
        }
    });
}

void Watch::stop() {
    {
        std::lock_guard<std::mutex> lock(m_);
        stop_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
}

bool writeState(const std::string& path, const std::string& json) {
    const std::string next = path + ".next";
    const int fd = ::open(next.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0644);
    if (fd < 0) return false;
    const std::string text = json + "\n";
    const bool ok = ::fchmod(fd, 0644) == 0 && ::write(fd, text.data(), text.size()) == ssize_t(text.size());
    if (::close(fd) != 0 || !ok || ::rename(next.c_str(), path.c_str()) != 0) {
        ::unlink(next.c_str());
        return false;
    }
    return true;
}

}  // namespace ivx::audio::respeaker
