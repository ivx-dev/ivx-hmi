// Nina's node for the plugins' intents (protocol/INTENTS.md), without Nina: what a test writes is what she says, and what a plugin
// asks of her is written down. $NINA_INTENTS_STANDIN is the test's file, looked at ten times a second:
//   able                                she can be asked; without this line she cannot
//   doing PLUGIN ACTION SUBJECT [ID]    what she does for an intent
//   lacks PLUGIN.ACTION                 one that needs another plugin's tool
//   no WORDS                            what she answers to every intent; without this line she takes them
// Beside it, FILE.asked has a line for each question: "do PLUGIN ACTION SUBJECT ID TEXT", "show PLUGIN SUBJECT ID" or "left PLUGIN".
#include "lib/NinaIntents.hh"

#include "TimerService.hh"

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>

namespace system_nina_intents {
namespace {

std::string file() {
    const char* path = std::getenv("NINA_INTENTS_STANDIN");
    return path ? path : "";
}
std::string read() {
    std::ifstream in(file());
    return {std::istreambuf_iterator<char>(in), {}};
}
template <size_t N> void put(char (&to)[N], const std::string& from) { to[from.copy(to, N - 1)] = '\0'; }
void asked(const std::string& line) { std::ofstream(file() + ".asked", std::ios::app) << line << std::endl; }

IntentsState stateOf(const std::string& said) {
    IntentsState m{};
    std::istringstream lines(said);
    for (std::string line; std::getline(lines, line);) {
        std::istringstream words(line);
        std::string what, a, b, c, d;
        words >> what >> a >> b >> c >> d;
        if (what == "able") m.able = true;
        if (what == "doing") put(m.plugin, a), put(m.action, b), put(m.subject, c), put(m.id, d);
        if (what == "lacks" && m.lacks_count < std::size(m.lacks)) put(m.lacks[m.lacks_count++], a);
    }
    return m;
}

IntentAnswer yes() {
    IntentAnswer m{};
    m.reason = system_ivx_plugin_PluginReason_PluginReason_PLUGIN_OK;
    return m;
}

}  // namespace

void NinaIntents::init(NinaIntentsState&) {
    static ::theia::runtime::TimerService clock;  // the contract's node needs none, so its main gives none
    ::theia::runtime::set_process_timers(&clock);
    ::theia::runtime::post_info(*this, "look");
}

void NinaIntents::handle_info(const char*, NinaIntentsState& s) {
    if (const auto now = read(); now != s.said) broadcast_events_intents_state(stateOf(s.said = now));
    ::theia::runtime::process_timers().send_after(100, *this, "look");
}

IntentsState NinaIntents::handle_call(const IntentsNow&, NinaIntentsState&) { return stateOf(read()); }

IntentAnswer NinaIntents::handle_call(const Intent& q, NinaIntentsState&) {
    asked(std::string("do ") + q.plugin + " " + q.action + " " + q.subject + " " + q.id + " " + q.text);
    auto m = yes();
    std::istringstream lines(read());
    for (std::string line; std::getline(lines, line);)
        if (line.rfind("no ", 0) == 0) m.reason = system_ivx_plugin_PluginReason_PluginReason_PLUGIN_REFUSED, put(m.why, line.substr(3));
    return m;
}

IntentAnswer NinaIntents::handle_call(const IntentShown& q, NinaIntentsState&) {
    asked(q.open ? std::string("show ") + q.plugin + " " + q.subject + " " + q.id : std::string("left ") + q.plugin);
    return yes();
}

}  // namespace system_nina_intents
