// Nina's prompt.md lists the stations of Stations.cpp, all of them, in order, and no other;
// and plugin.yaml names their hosts, and the directory's.
#include "Directory.h"

#include <cstdio>
#include <fstream>
#include <string>

int main(int argc, char** argv) {
    std::ifstream in(argc == 3 ? argv[1] : "");
    std::string has, wants, line;
    while (std::getline(in, line) && line.rfind("- ", 0) != 0) {}
    for (; line.rfind("- ", 0) == 0; std::getline(in, line)) has += line + "\n";
    for (const auto& s : ivx::radio::stations()) wants += "- " + s.id + ": " + s.name + ", " + s.genre + "\n";
    if (has != wants || wants.empty()) {
        std::fprintf(stderr, "nina/prompt.md has\n%sand the stations are\n%s", has.c_str(), wants.c_str());
        return 1;
    }
    // A name that is not listed is played as said (Radio::seek): she is not told that there is no search.
    std::ifstream again(argv[1]);
    const std::string all((std::istreambuf_iterator<char>(again)), {});
    if (all.find("play it by that name") == all.npos || all.find("no search") != all.npos || all.find("no others") != all.npos) {
        std::fprintf(stderr, "nina/prompt.md does not say that a station is played by its name\n");
        return 1;
    }
    std::string hosts, last;
    for (const auto& s : ivx::radio::stations()) {
        const auto from = s.url.find("://") + 3, to = s.url.find('/', from);
        const auto host = s.url.substr(from, to - from);
        if (host != last) hosts += (hosts.empty() ? "" : ", ") + host;
        last = host;
    }
    hosts += ", " + std::string(ivx::radio::Directory).substr(8);
    std::ifstream manifest(argv[2]);
    while (std::getline(manifest, line))
        if (line.rfind("hosts: [" + hosts + "]", 0) == 0) return 0;
    std::fprintf(stderr, "plugin.yaml has no line hosts: [%s]\n", hosts.c_str());
    return 1;
}
