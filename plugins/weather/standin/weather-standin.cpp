// The weather service's stand-in for the emulator (README.md): never in a car's image.
//   weather-standin [PORT]      on 127.0.0.1; the weather gets IVX_WEATHER_FROM=http://127.0.0.1:PORT
#include "FakeMet.h"

#include <csignal>

int main(int argc, char** argv) {
    sigset_t ends;
    sigemptyset(&ends);
    sigaddset(&ends, SIGTERM);
    sigaddset(&ends, SIGINT);
    sigprocmask(SIG_BLOCK, &ends, nullptr);
    FakeMet met(argc > 1 ? std::atoi(argv[1]) : 18005);
    std::fprintf(stderr, "STAND-IN: invented weather for tests and the emulator, at %s\n", met.env().c_str());
    int which = 0;
    sigwait(&ends, &which);
}
