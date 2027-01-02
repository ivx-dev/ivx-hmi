#pragma once
// The car's two dials on USB, read by the lines of ../PROTOCOL.md: which are there, which is the left one, and each move while
// it is fresh. It knows nothing of Theia (usb.cc does), and everything happens in step(), on the caller's thread.
#include "dials/firmware/dial/Dial.h"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace ivx::dial {

class Reader {
public:
    // What a person is to be asked, or told.
    enum class Asks {
        Nothing,
        OtherDial,  // one is there that is neither the left nor the right one: the second is missing
        PressLeft,  // two are there: which is the left one?
        OneName,    // two say the same name: neither is used
    };
    using Told = std::function<void(Side, Kind, int64_t made)>;  // made: by the clock below, never later than it was
    using Say = std::function<void(bool wrong, const std::string&)>;
    using Clock = std::function<int64_t()>;  // ms; it goes on while the unit sleeps, as the dials' do

    // from: the folder of the dials' ports, and of nothing else. kept: the file that says which is left and which is right.
    Reader(std::string from, std::string kept, Told told, Say say, Clock clock = {});
    ~Reader();
    Reader(const Reader&) = delete;
    Reader& operator=(const Reader&) = delete;

    // Waits for the ports, at most so many ms, and does what is due. Back at once when `stop` can be read: false then.
    bool step(int ms, int stop = -1);

    // What a dial shows, kept for one that is plugged in later. On the thread of step().
    // words: the value as a person reads it, in place of its number. turns: a turn does something now.
    void show(Side side, std::string title, std::optional<Value> value = {}, std::string words = {}, bool turns = true);
    void light(bool day, bool asleep);

    Asks asks() const { return asks_; }
    bool there(Side side) const;  // it is used: its moves are told

private:
    // One moment on both clocks: the dial's `ms` was not before `sent` here, and at most `trip` after it.
    struct Moment {
        int64_t sent;
        uint32_t ms;
        int64_t trip;
    };
    struct Port {
        int fd = -1;
        uint64_t device = 0;
        Lines lines;
        std::string out;            // what the port did not take yet
        std::string name, version;  // once it has said its hello
        bool other = false;         // it speaks another protocol
        int64_t heard = 0, due = 0;
        uint32_t beat = 0;
        int64_t beaten = 0;
        std::optional<Moment> moment;
        std::optional<Face> shown;
        Side side = Side::None;
        Asks asks = Asks::Nothing;
    };

    void look();
    void load();
    bool keep();
    bool read(Port& port);   // false: it is gone
    bool flush(Port& port);  // false: it is gone
    void heard(Port& port, const FromDial& m);
    void moved(Port& port, const FromDial& m);
    void settle();
    void speak(Port& port);
    bool there(const Port& port) const;

    const std::string from_, kept_;
    const Told told_;
    const Say say_;
    const Clock clock_;
    std::map<std::string, Port> ports_;
    std::string left_, right_;  // both, or neither
    std::pair<std::string, std::string> asked_;  // the two that are asked about, since askedAt_
    int64_t askedAt_ = 0, looked_ = 0;
    bool everLooked_ = false, refused_ = false;
    Asks asks_ = Asks::Nothing;
    Face faces_[2];  // left, right
    bool day_ = false, asleep_ = false;
    unsigned late_ = 0;
};

}  // namespace ivx::dial
