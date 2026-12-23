// A plugin's WebAssembly module in an interpreter, as notes/module-host-contract.md on s-1fe70fc0 says it: the
// exports called one at a time, each within its time; the imports the car gives; no file, no address, no
// executable memory. The module runs on a thread of its own, so a call is ended from outside it.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

struct ModuleConfig {
    std::vector<uint8_t> wasm;
    unsigned memory_pages = 32;
    unsigned call_ms = 5000;
    std::map<std::string, std::string> services;                   // a name of the manifest to its socket's path
    std::function<int64_t()> now_ms;                               // Unix time; the module's `clock`
    std::function<void(std::string_view line)> log;
    std::function<void(std::string_view action, std::string_view arg)> tell;
    // An audio request's answer; false with the reason in words. Called on the module's thread.
    std::function<bool(std::string_view op, std::string_view arg, std::string* answer)> audio;
};

struct ModuleAnswer {
    enum What { Done, Refused, Fault } what = Fault;  // Refused: the module's own words. Fault: it must be loaded again
    std::string text;
};

class Module {
public:
    explicit Module(ModuleConfig config);
    ~Module();
    Module(const Module&) = delete;

    ModuleAnswer load();  // and again after a fault
    ModuleAnswer tick();
    ModuleAnswer tool(std::string_view name, std::string_view arguments);
    ModuleAnswer ui(std::string_view method, std::string_view path, std::string_view body, int* status);
    ModuleAnswer audioEvent(std::string_view event);
    unsigned pages() const;

private:
    struct Inside;
    std::unique_ptr<Inside> in;
};
