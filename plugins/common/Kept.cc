#include "Kept.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <unistd.h>

namespace ivx::plugin {

std::string folder(Folder which, const std::string& plugin) {
    const bool run = which == Folder::Run;
    const char* other = std::getenv(run ? "IVX_PLUGIN_RUN" : "IVX_PLUGIN_STATE");
    return std::string(other ? other : run ? "/run/ivx-plugins" : "/var/lib/ivx-plugin-state") + "/" + plugin;
}

Kept::Kept(const std::string& plugin) : file_(folder(Folder::Run, plugin) + "/goes-on") {
    std::ifstream in(file_);
    before_.assign(std::istreambuf_iterator<char>(in), {});
    ::unlink(file_.c_str());
    unproven_ = !before_.empty();
}

Kept::~Kept() { write({}); }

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
