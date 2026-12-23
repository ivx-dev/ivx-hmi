#include "Settings.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <unistd.h>

namespace ivx::plugin {

bool settings::isText(std::string_view s, bool url) {
    if (std::any_of(s.begin(), s.end(), [](unsigned char c) { return c < 0x20 || c == 0x7f; })) return false;
    if (!url || s.empty()) return true;
    const size_t host = s.rfind("https://", 0) == 0 ? 8 : s.rfind("http://", 0) == 0 ? 7 : s.size();
    return host < s.size() && s[host] != '/' && s.find(' ') == s.npos;
}

std::map<std::string, std::string> SettingsFile::read(std::vector<std::string>& said) {
    std::map<std::string, std::string> out;
    if (::access(file_.c_str(), F_OK) != 0 && errno == ENOENT) return out;  // nothing was ever set
    std::ifstream in(file_);
    bool good = in.good();
    for (std::string line; good && std::getline(in, line);) {
        const auto is = line.find('=');
        good = is != line.npos && is > 0 && !in.eof();  // a line without its end was cut
        if (good) out[line.substr(0, is)] = line.substr(is + 1);
    }
    if (good && !out.empty()) return out;
    const auto aside = file_ + ".unreadable";
    said.push_back("the settings cannot be read; all are back to their defaults, and the file is " +
                   (std::rename(file_.c_str(), aside.c_str()) == 0 ? aside : "left where it is: " + std::string(std::strerror(errno))));
    return {};
}

bool SettingsFile::write(const std::string& lines) {
    const auto next = file_ + ".new";
    const int fd = ::open(next.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) return false;
    const bool written = ::write(fd, lines.data(), lines.size()) == ssize_t(lines.size()) && ::fsync(fd) == 0;
    if (::close(fd) != 0 || !written || std::rename(next.c_str(), file_.c_str()) != 0) {
        ::unlink(next.c_str());
        return false;
    }
    if (const int dir = ::open(file_.substr(0, file_.rfind('/')).c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC); dir >= 0) {
        ::fsync(dir);
        ::close(dir);
    }
    return true;
}

}  // namespace ivx::plugin
