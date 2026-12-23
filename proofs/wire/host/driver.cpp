// The module host on a pipe, for the radio's own module tests (moduletest/): a request a line, an answer a line.
// Lengths come first, so nothing is escaped:  OP n1 n2 n3\n<bytes>  ->  WORD number n\n<bytes>
#include "module.h"

#include <atomic>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <mutex>

static std::mutex writing;
static void say(const char* word, long number, std::string_view text) {
    std::lock_guard l(writing);
    std::printf("%s %ld %zu\n", word, number, text.size());
    std::fwrite(text.data(), 1, text.size(), stdout);
    std::fflush(stdout);
}

int main(int argc, char** argv) {
    // driver MODULE PAGES CALL_MS AUDIO [NAME=PATH]...
    if (argc < 5) return 2;
    ModuleConfig c;
    std::ifstream f(argv[1], std::ios::binary);
    c.wasm.assign(std::istreambuf_iterator<char>(f), {});
    c.memory_pages = unsigned(std::stoul(argv[2]));
    c.call_ms = unsigned(std::stoul(argv[3]));
    for (int i = 5; i < argc; ++i) { const std::string s = argv[i]; c.services[s.substr(0, s.find('='))] = s.substr(s.find('=') + 1); }
    std::atomic<int64_t> now{0};
    c.now_ms = [&] { return now.load(); };
    c.log = [](std::string_view t) { say("log", 0, t); };
    c.tell = [](std::string_view a, std::string_view b) { say("tell", long(a.size()), std::string(a) + std::string(b)); };
    if (argv[4] == std::string("audio")) {
        c.audio = [](std::string_view op, std::string_view arg, std::string* answer) {
            say("audio", long(op.size()), std::string(op) + std::string(arg));  // the test's words come back on fd 3
            static FILE* back = fdopen(3, "r");
            size_t n = 0;
            if (std::fscanf(back, "%zu", &n) != 1) return false;
            std::fgetc(back);
            answer->resize(n);
            return std::fread(answer->data(), 1, n, back) == n;
        };
    }
    Module m(std::move(c));
    char op[16];
    long long t;
    size_t n[3];
    while (std::scanf("%15s %lld %zu %zu %zu", op, &t, n, n + 1, n + 2) == 5) {
        std::getchar();
        std::string s[3];
        for (int i = 0; i < 3; ++i) { s[i].resize(n[i]); if (std::fread(s[i].data(), 1, n[i], stdin) != n[i]) return 1; }
        now = t;
        ModuleAnswer a;
        int status = 0;
        switch (op[0]) {
        case 'l': a = m.load(); break;
        case 'k': a = m.tick(); break;
        case 't': a = m.tool(s[0], s[1]); break;
        case 'u': a = m.ui(s[0], s[1], s[2], &status); break;
        case 'e': a = m.audioEvent(s[0]); break;
        case 'p': a = {ModuleAnswer::Done, ""}; status = int(m.pages()); break;
        }
        say(a.what == ModuleAnswer::Done ? "done" : a.what == ModuleAnswer::Refused ? "refused" : "fault", status, a.text);
    }
}
