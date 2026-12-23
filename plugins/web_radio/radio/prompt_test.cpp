// Nina's prompt.md lists the stations of Stations.cpp, all of them, in order, and no other.
#include "Stations.h"

#include <cstdio>
#include <fstream>
#include <string>

int main(int argc, char** argv) {
    std::ifstream in(argc == 2 ? argv[1] : "");
    std::string has, wants, line;
    while (std::getline(in, line) && line.rfind("- ", 0) != 0) {}
    for (; line.rfind("- ", 0) == 0; std::getline(in, line)) has += line + "\n";
    for (const auto& s : ivx::radio::stations()) wants += "- " + s.id + ": " + s.name + ", " + s.genre + "\n";
    if (has == wants && !wants.empty()) return 0;
    std::fprintf(stderr, "nina/prompt.md has\n%sand the stations are\n%s", has.c_str(), wants.c_str());
    return 1;
}
