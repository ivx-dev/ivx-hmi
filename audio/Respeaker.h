#pragma once

// The ReSpeaker 4 Mic Array (USB 2886:0018, an XMOS XVF-3000) keeps its processing parameters only while it has power:
// at every start of the board and at every replug it is back at the maker's defaults, among them its automatic gain
// (AGCONOFF 1). With that gain on, the array's own echo canceller takes away nothing of Nina's voice (pi4-nuc-5,
// 30 December 2026: 0 dB with it, 26-27 dB without it), her echo comes back above her echo reference, and her
// dialogue takes her own words for the person's: her voice paused 3.2 s three times in one reply. So ivx-audiod sets
// what the board's configuration says (/etc/ivx/target.d/respeaker.env) each time the array appears, reads it back,
// and tries again while it does not hold. Where there is no array, or no such file, it does nothing and says nothing.
//
// The parameters and their encoding are the maker's (the XVF-3000's control interface as respeaker's usb_4_mic_array
// documents it in tuning.py, Apache-2.0): a vendor control transfer to the device, request 0, wIndex the parameter's
// id; a write sends {offset, value, type} as three little-endian 32-bit words (type 1 an int, 0 a float32); a read
// asks wValue 0x80 | offset (| 0x40 for an int) and gets {mantissa, exponent}: an int is the mantissa, a float
// mantissa * 2^exponent.

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace ivx::audio::respeaker {

constexpr uint16_t Vendor = 0x2886, Product = 0x0018;

struct Param {
    const char* name;
    uint16_t id;
    uint8_t offset;
    bool integer;
    double min, max;
};

// The writable parameters a board's configuration may name (the maker's table; ranges as it gives them).
inline const std::vector<Param>& params() {
    static const std::vector<Param> table = {
        {"AGCONOFF", 19, 0, true, 0, 1},          {"AGCMAXGAIN", 19, 1, false, 1, 1000},
        {"AGCDESIREDLEVEL", 19, 2, false, 1e-8, 0.99}, {"AGCGAIN", 19, 3, false, 1, 1000},
        {"AGCTIME", 19, 4, false, 0.1, 1},        {"CNIONOFF", 19, 5, true, 0, 1},
        {"FREEZEONOFF", 19, 6, true, 0, 1},       {"STATNOISEONOFF", 19, 8, true, 0, 1},
        {"NONSTATNOISEONOFF", 19, 11, true, 0, 1}, {"ECHOONOFF", 19, 14, true, 0, 1},
        {"NLATTENONOFF", 19, 18, true, 0, 1},     {"TRANSIENTONOFF", 19, 29, true, 0, 1},
        {"GAMMAVAD_SR", 19, 39, false, 0, 1000},  {"AECFREEZEONOFF", 18, 7, true, 0, 1},
        {"HPFONOFF", 18, 27, true, 0, 3},
    };
    return table;
}

// What it says of a voice (the maker's table: read only): whether it hears one now, and from where: whole degrees, "orientation
// depends on build configuration". How often it renews them, and where its zero lies, the maker does not say.
inline constexpr Param VoiceActivity{"VOICEACTIVITY", 19, 32, true, 0, 1}, DoaAngle{"DOAANGLE", 21, 0, true, 0, 359};

inline const Param* param(const std::string& name) {
    for (const auto& p : params())
        if (name == p.name) return &p;
    return nullptr;
}

// The transfers, as bytes.
std::vector<uint8_t> writePayload(const Param& p, double value);
uint16_t readValue(const Param& p);  // wValue of the read
double decode(const Param& p, const uint8_t reply[8]);

// The device, behind what a test can stand in for. present: the array's place on the bus now ("" none), which changes
// at a replug. write and read: the vendor transfers above; false when the device refused or was gone.
// TransferMs: one control transfer's longest wait. They run on Watch's thread, not on the one that answers
// ivx-audiod's clients: a healthy one takes about 16 ms on pi4-nuc-5, and the first that fails ends the look.
constexpr unsigned TransferMs = 100;

class Usb {
public:
    virtual ~Usb() = default;
    virtual std::string present() = 0;
    virtual bool write(uint16_t index, const std::vector<uint8_t>& payload) = 0;
    virtual bool read(uint16_t value, uint16_t index, uint8_t reply[8]) = 0;
};

// The machine's own: /sys/bus/usb/devices for the array, its /dev/bus/usb node for the transfers (usbfs).
// sys: where the kernel lists the USB devices (sysfs), a made-up one in a test.
std::unique_ptr<Usb> linuxUsb(const std::string& sys = "/sys/bus/usb/devices");

using Values = std::vector<std::pair<const Param*, double>>;

// respeaker.env: NAME=VALUE lines of the table's names, # comments. problems: a line not taken, and why.
struct Config {
    Values values;
    std::vector<std::string> problems;
};
Config readConfig(const std::string& text);

// Array: one look at a time (tick, every TickMs). The array there and not set at this place on the bus: the values are
// written and read back. Set, they are read back at every look (a USB reset or the firmware's own restart keeps the
// array's place on the bus), and they hold only after Good good looks in a row: one look that differs, and they do not
// hold at once and are set again. Sets that fail are tried again after a wait that doubles from RetryFirstMs to
// RetryMostMs. Lines: the set and its read-back, and the values holding (Info); a failure or a loss (Error): at once
// after a quiet ErrorEveryMs, else none (a run of failures, or values lost and set again and again, is not a line each
// look); the array gone (Info).
class Array {
public:
    static constexpr long TickMs = 2000, RetryFirstMs = 2000, RetryMostMs = 60000, ErrorEveryMs = 60000;
    // Problems: the board's file's lines not taken (readConfig): the values that were taken are set, but never said to
    // hold, so a refused AGCONOFF=2 does not leave the array's gain on under the board's levels.
    static constexpr int Good = 2;  // good looks in a row (the set's read-back the first) before the values are said to hold
    enum class Level { Info, Error };
    using Say = std::function<void(Level, const std::string&)>;

    Array(Usb& usb, Values values, Say say, std::vector<std::string> problems = {})
        : usb_(usb), values_(std::move(values)), say_(std::move(say)), problems_(std::move(problems)) {}
    // nowMs: a monotonic clock. Returns holds().
    bool tick(long nowMs);
    bool holds() const { return !at_.empty() && good_ >= Good && problems_.empty(); }
    bool there() const { return !at_.empty(); }  // at the last look
    // The array's state, for her core (ivx-audiod writes it to /run/ivx/respeaker.json): {"array":"held"|"not held",
    // "at":…,"values":{… as last read back}} or {"array":"gone"}.
    std::string stateJson() const;

private:
    bool readBack(std::string& read, std::string& wrong);  // false: a transfer had no answer (the look ends there)
    void error(long nowMs, const std::string& line);  // at most one Error line each ErrorEveryMs
    Usb& usb_;
    Values values_;
    Say say_;
    std::vector<std::string> problems_;
    bool told_ = false;
    std::string at_, json_;  // where the array is; what was last read back
    int good_ = 0;           // good looks in a row since the values were set at at_; 0: not set there
    long retryAt_ = 0, wait_ = RetryFirstMs, errorAt_ = 0;
};

// The array's state for her core, at path: written whole (a file beside it, renamed over it), mode 0644, so a reader
// never sees half of it. Returns false, with errno, when it could not be.
bool writeState(const std::string& path, const std::string& json);

// StateFile: the state written when it changes; one that cannot be written is removed (a stale "held" is worse than
// none), with one line until a write succeeds again.
class StateFile {
public:
    StateFile(std::string path, std::function<void(const std::string&)> say) : path_(std::move(path)), say_(std::move(say)) {}
    void put(const std::string& json);

private:
    std::string path_, written_;
    std::function<void(const std::string&)> say_;
    bool failed_ = false;
};
// Directions: from where the array hears a voice, for her core's question about a turn (README.md). A look every EveryMs at
// most: does it hear a voice, and only then from where. What it said is in this process's memory for KeepMs and nowhere
// else: in no log and no file, at no level. Times are CLOCK_MONOTONIC's, ms.
class Directions {
public:
    static constexpr long EveryMs = 250;
    static constexpr uint64_t KeepMs = 30000;
    static constexpr size_t Most = 32;  // of one answer (ivx manifests/heard_from.art)
    struct Reading {
        uint64_t at;
        uint16_t degrees;
    };
    explicit Directions(Usb& usb, long everyMs = EveryMs) : usb_(usb), every_(everyMs) {}
    bool look(uint64_t now);  // on the thread of the Array's looks. false: the array did not answer
    // The readings from `begins` to `ends`, the oldest first; more than Most: as many, evenly over the time. Any thread.
    std::vector<Reading> between(uint64_t begins, uint64_t ends) const;
    long everyMs() const { return every_; }

private:
    std::optional<double> read(const Param& p);
    Usb& usb_;
    const long every_;
    mutable std::mutex m_;
    std::deque<Reading> kept_;
};
// Watch: the looks on a thread of their own, every periodMs (Array::TickMs), the state put after each: a transfer takes
// about 16 ms on pi4-nuc-5 (30 December 2026; up to 100 ms when the array hangs), which ivx-audiod's own thread, the
// one that answers its clients, must not wait for. Lines go wherever the Array's and the StateFile's Say send them;
// they are called on this thread. stop (or the destructor) ends it within one transfer. directions (null: none): looked at
// between them, on the same thread, for one device has one asker; not while the array is gone or does not answer.
class Watch {
public:
    Watch(Array& array, StateFile& state, long periodMs = Array::TickMs, Directions* directions = nullptr)
        : array_(array), state_(state), period_(periodMs), directions_(directions) {}
    ~Watch() { stop(); }
    void start();
    void stop();

private:
    Array& array_;
    StateFile& state_;
    long period_;
    Directions* directions_;
    std::thread thread_;
    std::mutex m_;
    std::condition_variable cv_;
    bool stop_ = false;
};

// NotHeld: what is written before the first look, so that the "held" of an earlier ivx-audiod is never believed.
inline const char* NotHeld = "{\"array\":\"not held\"}";

}  // namespace ivx::audio::respeaker
