// One JSON line for each thing that happened, written by the process it happened in, to $THEIA_ROOT_DIR/wire/trace.jsonl.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>
#include <unistd.h>

namespace wire {
inline std::string folder() { const char* d = std::getenv("THEIA_ROOT_DIR"); return std::string(d ? d : ".") + "/wire/"; }
inline double seconds() { timespec t{}; clock_gettime(CLOCK_BOOTTIME, &t); return double(t.tv_sec) + double(t.tv_nsec) / 1e9; }
template <class... A> void trace(const char* who, const char* what, const char* format = "", A... a) {
    char more[900];
    if constexpr (sizeof...(a) == 0) std::snprintf(more, sizeof more, "%s", format);
    else std::snprintf(more, sizeof more, format, a...);
    char line[1100];
    const int n = std::snprintf(line, sizeof line, "{\"t\":%.6f,\"pid\":%d,\"main\":%s,\"who\":\"%s\",\"what\":\"%s\"%s%s}\n", seconds(), int(getpid()),
        gettid() == getpid() ? "true" : "false", who, what, *more ? "," : "", more);
    if (FILE* f = std::fopen((folder() + "trace.jsonl").c_str(), "a")) { std::fwrite(line, 1, size_t(n), f); std::fclose(f); }
}
}
