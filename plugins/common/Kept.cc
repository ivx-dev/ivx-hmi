#include "Kept.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <ctime>
#include <iterator>
#include <sys/stat.h>
#include <unistd.h>

namespace ivx::plugin {

std::string folder(Folder which, const std::string& plugin) {
    const bool run = which == Folder::Run;
    const char* other = std::getenv(run ? "IVX_PLUGIN_RUN" : "IVX_PLUGIN_STATE");
    return std::string(other ? other : run ? "/run/ivx-plugins" : "/var/lib/ivx-plugin-state") + "/" + plugin;
}

Kept::Kept(const std::string& plugin, int over) : file_(folder(Folder::Run, plugin) + "/goes-on"), ended_(file_ + ".ended"), over_(over) {
    const auto take = [this](const std::string& file) {
        std::ifstream in(file);
        before_.assign(std::istreambuf_iterator<char>(in), {});
    };
    take(file_);
    struct stat at {};
    timespec now{};
    ::clock_gettime(CLOCK_REALTIME, &now);
    if (before_.empty() && ::stat(ended_.c_str(), &at) == 0 && now.tv_sec - at.st_mtim.tv_sec <= over_ && now.tv_sec >= at.st_mtim.tv_sec) take(ended_);
    ::unlink(file_.c_str());
    ::unlink(ended_.c_str());
    unproven_ = !before_.empty();
}

Kept::~Kept() {
    const auto last = unproven_ && now_.empty() ? before_ : now_;  // not taken up yet is not given up
    written_.clear();
    if (over_ > 0 && !last.empty() && write(last) && std::rename(file_.c_str(), ended_.c_str()) == 0) return;
    ::unlink(file_.c_str());
}

bool Kept::keep(const std::string& what) {
    now_ = what;
    if (what.empty()) unproven_ = false;  // that was given up, and what comes next is new
    return unproven_ || write(now_);
}

bool Kept::held() {
    unproven_ = false;
    return write(now_);
}

bool Kept::write(const std::string& what) {
    if (what == written_) return true;
    if (what.empty()) {
        written_.clear();
        ::unlink(file_.c_str());
        return true;
    }
    // Whole or not at all. What was there before is no answer any more, whatever happens now.
    const auto next = file_ + ".new";
    const bool done = (std::ofstream(next) << what << std::flush) && std::rename(next.c_str(), file_.c_str()) == 0;
    written_ = done ? what : std::string();
    if (!done) ::unlink(file_.c_str());
    return done;
}

}  // namespace ivx::plugin
