#include "Played.h"

#include <cstdio>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>

namespace ivx::radio {

Played::Played(std::string file) : file_(std::move(file)) {
    std::ifstream(file_) >> before_;
    ::unlink(file_.c_str());
    unheard_ = !before_.empty();
}

Played::~Played() { write({}); }

void Played::changed(const State& state) {
    if (!state.wanted) unheard_ = false;
    if (state.phase == Phase::Playing) unheard_ = false;
    if (!unheard_) write(state.wanted ? state.station : std::string());
}

// A station it cannot write down is not played again, and that is all: nothing waits for this.
void Played::write(const std::string& station) {
    if (station == written_) return;
    written_ = station;
    if (station.empty()) {
        ::unlink(file_.c_str());
        return;
    }
    ::mkdir(file_.substr(0, file_.rfind('/')).c_str(), 0755);
    const auto next = file_ + ".new";
    if (std::ofstream(next) << station << '\n' << std::flush) std::rename(next.c_str(), file_.c_str());
}

}  // namespace ivx::radio
