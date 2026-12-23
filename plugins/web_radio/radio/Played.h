#pragma once

#include "Radio.h"

#include <string>

namespace ivx::radio {

// What plays, for the process that follows a crash: a crash of the radio is nothing that
// a person should notice. It is a file below /run, which is empty after the car's start,
// so then the radio is quiet. It is gone after everything that ends the wish to play, and
// after an orderly end of the process, which is what this object's own end stands for.
class Played {
public:
    explicit Played(std::string file);  // takes what the process before left, and leaves nothing
    ~Played();
    Played(const Played&) = delete;

    // The station that played when the process before this one died; empty: none.
    const std::string& before() const { return before_; }

    // Every change of the radio. What is taken up again is written down only once it is
    // heard: if that is what kills the process, the next one is quiet. False: it could not be
    // written, and a crash now ends the music.
    bool changed(const State& state);

private:
    bool write(const std::string& station);

    const std::string file_;
    std::string before_, written_;
    bool unheard_ = false;
};

}  // namespace ivx::radio
