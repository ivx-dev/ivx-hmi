// A simulated vehicle's climate behind the real Databroker, for the tests of whoever has a connection of its own:
//   vehicle-simulator DATABROKER testdata/key.pub SOCKET LINES TOKEN
// It starts the Databroker on the socket file SOCKET, and another one when that ends. It publishes what the file LINES says,
// read again each time, ten times a second, and carries out what it is asked for 300 ms later (README.md, "The simulator").
// TOKEN is the file of the token that may set something: made here, and gone while nobody may.
// What reached the vehicle to be carried out is a line each in the file LINES.carried. What of LINES is so by now, published and
// with the Databroker's yes to who carries it out, is in the file LINES.so: the Databroker lets go of the one before when it likes.
#include "Databroker.h"

#include <algorithm>
#include <filesystem>
#include <mutex>
#include <optional>
#include <sstream>

using namespace std::chrono_literals;

namespace {

struct Path {
    const char *zone, *leaf;
    int column;  // of a line `air ZONE MEASURED SET FAN`
    bool settable;
};
constexpr Path Paths[] = {
    {"cabin", "AmbientAirTemperature", 0, false},
    {"driver", "Station.Row1.Driver.Temperature", 1, true},
    {"passenger", "Station.Row1.Passenger.Temperature", 1, true},
    {"rear", "Station.Row2.Driver.Temperature", 1, false},
    {"driver", "Station.Row1.Driver.FanSpeed", 2, true},
};

// Whatever is written into the file after it was asked is somebody's own hand, and counts.
struct Asked {
    std::string file, before, now;
    std::chrono::steady_clock::time_point from;
};
std::mutex mutex;
std::map<std::string, Asked> asked;          // by the leaf
std::map<std::string, std::string> written;  // the file's own word, at the last look
bool silent = false;
std::string carried;

std::string latest(const std::string& leaf, const std::string& word) {
    std::lock_guard lock(mutex);
    written[leaf] = word;
    const auto one = asked.find(leaf);
    if (one == asked.end()) return word;
    if (one->second.file != word) return asked.erase(one), word;
    return std::chrono::steady_clock::now() < one->second.from ? one->second.before : one->second.now;
}

void carry(const std::string& leaf, const test::kuksa_v2::Value& value) {
    std::lock_guard lock(mutex);
    if (leaf.rfind("Vehicle.", 0) == 0) {  // of a line `takes`: written down, and whoever writes LINES moves it
        const auto word = value.has_string() ? value.string() : value.has_bool_() ? value.bool_() ? "true" : "false" : value.has_uint32() ? std::to_string(value.uint32()) : std::to_string(value.float_());
        std::ofstream(carried, std::ios::app) << leaf << ' ' << word << std::endl;
        return;
    }
    char word[16];
    std::snprintf(word, sizeof word, "%g", value.has_uint32() ? double(value.uint32()) : double(value.float_()));
    std::ofstream(carried, std::ios::app) << leaf << ' ' << word << std::endl;
    if (silent) return;
    const auto last = asked.find(leaf);
    const auto now = std::chrono::steady_clock::now();
    const auto reported = last == asked.end() ? written[leaf] : now < last->second.from ? last->second.before : last->second.now;
    asked[leaf] = {written[leaf], reported, word, now + 300ms};
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 6) return 2;
    const std::string key = argv[2], lines = argv[4], token = argv[5];
    carried = lines + ".carried";
    const std::filesystem::path data = std::filesystem::path(key).parent_path();
    test::Databroker databroker{argv[1], data.string()};
    databroker.file = argv[3];
    databroker.open = true;  // 0.7.1 takes no token with a row 2. Whoever has none to set with sets nothing all the same (Broker::set)
    databroker.start();
    test::Provider provider(databroker);
    std::vector<std::string> leaves;
    for (const auto& path : Paths)
        if (path.settable) leaves.push_back(path.leaf);
    std::unique_ptr<test::Carrier> carrier;
    std::optional<std::string> so;

    for (;; std::this_thread::sleep_for(100ms)) {
        if (::waitpid(databroker.pid, nullptr, WNOHANG) == databroker.pid) databroker.start(), so.reset();
        std::string how;
        std::map<std::string, std::vector<std::string>> air;
        bool said = false;
        std::vector<std::vector<std::string>> signals;
        std::stringstream file;
        file << std::ifstream(lines).rdbuf();
        const auto all = file.str();
        file.clear();
        for (std::string line; std::getline(file, line);) {
            std::istringstream in(line);
            std::string what, name;
            in >> what >> name;
            if (what == "gateway") how = name;
            if (what == "takes" && std::find(leaves.begin(), leaves.end(), name) == leaves.end()) leaves.push_back(name), carrier.reset();
            if (what == "signal") {
                signals.push_back({name});
                for (std::string word; in >> word;) signals.back().push_back(word);
            }
            if (what != "air") continue;
            said = true;
            auto& columns = air[name];
            columns.clear();
            for (std::string word; in >> word;) columns.push_back(word);
        }
        if (!said) air = {{"cabin", {"22.5", "-", "-"}}, {"driver", {"-", "21.5", "40"}}, {"passenger", {"-", "22", "-"}}, {"rear", {"-", "23", "-"}}};

        std::error_code none;
        if (how == "refuses") std::filesystem::remove(token, none);
        else if (!std::filesystem::exists(token)) {
            std::filesystem::copy_file(data / "actuate.token", token + ".new", std::filesystem::copy_options::overwrite_existing);
            std::filesystem::rename(token + ".new", token);
        }
        {
            std::lock_guard lock(mutex);
            silent = how == "silent";
        }
        if (how == "away" || (carrier && carrier->over)) carrier.reset();
        for (const auto& path : Paths) {
            const auto zone = air.find(path.zone);
            const auto word = latest(path.leaf, zone == air.end() || zone->second.size() != 3 ? "-" : zone->second[size_t(path.column)]);
            char* end = nullptr;
            const float value = std::strtof(word.c_str(), &end);
            // Nothing is known of it: that is said once more each time, or the last number would stand for its five seconds.
            if (*end || end == word.c_str()) provider.none(path.leaf);
            else if (path.column == 2) provider.fan(uint32_t(std::max(0.f, value)));
            else provider.number(path.leaf, value);
        }
        for (const auto& s : signals) {
            const auto kind = s.size() > 1 ? s[1] : "", word = s.size() > 2 ? s[2] : "";
            provider.put(s[0], [&](auto& point) {
                if (kind == "is") point.mutable_value()->set_bool_(word == "true");
                if (kind == "number") point.mutable_value()->set_float_(std::strtof(word.c_str(), nullptr));
                if (kind == "whole") point.mutable_value()->set_uint32(uint32_t(std::strtoul(word.c_str(), nullptr, 10)));
                if (kind == "signed") point.mutable_value()->set_int32(int32_t(std::strtol(word.c_str(), nullptr, 10)));
                if (kind == "double") point.mutable_value()->set_double_(std::strtod(word.c_str(), nullptr));
                if (kind == "numbers") {
                    auto& list = *point.mutable_value()->mutable_float_array();
                    for (size_t i = 2; i < s.size(); ++i) list.add_values(std::strtof(s[i].c_str(), nullptr));
                }
                if (kind == "word") point.mutable_value()->set_string(word);
                if (kind == "list") {
                    auto& list = *point.mutable_value()->mutable_string_array();
                    for (size_t i = 2; i < s.size(); ++i) list.add_values(s[i]);
                }
            });
        }
        if (how != "away" && !carrier) {
            carrier = std::make_unique<test::Carrier>(provider, leaves, carry);
            if (!carrier->ready) carrier.reset();  // the next round asks again
        }
        if ((how == "away" || carrier) && so != all) {
            std::ofstream(lines + ".so.new") << all;
            std::filesystem::rename(lines + ".so.new", lines + ".so");
            so = all;
        }
    }
}
