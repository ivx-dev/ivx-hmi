// The dial's logic without its board: the lines, the ring, the push, the moves that wait, the arc, the colours.
#include "dials/firmware/dial/Dial.h"
#include "dials/firmware/dial/Look.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>

using namespace ivx::dial;

static int failed = 0;
#define CHECK(what) ((what) ? void() : (std::printf("FAIL line %d: %s\n", __LINE__, #what), void(++failed)))

namespace {

// A line with its end, as the other side gets it.
std::string_view bare(const std::string& s) { return std::string_view(s).substr(0, s.size() - 1); }

void lines() {
    const auto hello = fromDial(bare(helloLine("0.1.0", "dial-0200000000aa")));
    CHECK(hello && hello->what == FromDial::Hello && hello->protocol == Protocol && hello->version == "0.1.0" && hello->name == "dial-0200000000aa");
    const auto beat = fromDial(bare(beatLine(7, 4294967295u)));
    CHECK(beat && beat->what == FromDial::Beat && beat->n == 7 && beat->ms == 4294967295u);
    for (const auto kind : {Kind::Back, Kind::Pressed, Kind::Forward}) {
        const auto move = fromDial(bare(moveLine(kind, 12)));
        CHECK(move && move->what == FromDial::Move && move->kind == kind && move->ms == 12);
    }
    for (const auto side : {Side::None, Side::Left, Side::Right}) {
        const auto m = fromUnit(bare(sideLine(side)));
        CHECK(m && m->what == FromUnit::Side && m->side == side);
    }
    const std::string word = "Lautst\xc3\xa4rke  innen";
    const auto title = fromUnit(bare(titleLine(word)));
    CHECK(title && title->what == FromUnit::Title && title->title == word);
    const auto words = fromUnit(bare(wordsLine("45 %")));
    CHECK(words && words->what == FromUnit::Words && words->title == "45 %" && wordsLine("") == "words\n" && fromUnit("words")->title.empty());
    CHECK(fromUnit(bare(turnsLine(true)))->yes && !fromUnit(bare(turnsLine(false)))->yes && fromUnit("turns no")->what == FromUnit::Turns);
    CHECK(titleLine("") == "title\n" && fromUnit("title") && fromUnit("title")->title.empty());
    for (const Value v : {Value{2150, 1600, 2800}, Value{-5, -50, 0}, Value{-105, -1000, 1}, Value{0, 0, 99999999}}) {
        const auto m = fromUnit(bare(valueLine(v)));
        CHECK(m && m->what == FromUnit::Value && m->value == v);
    }
    CHECK(valueLine(Value{2150, 1600, 2800}) == "value 21.5 16 28\n" && text(-5) == "-0.05" && text(1234) == "12.34");
    CHECK(valueLine({}) == "value\n" && fromUnit("value") && !fromUnit("value")->value);
    CHECK(fromUnit("look day")->yes && !fromUnit("look night")->yes && fromUnit("asleep yes")->yes && !fromUnit("asleep no")->yes);
    CHECK(fromUnit("beat 3")->n == 3 && fromUnit("hello")->what == FromUnit::Hello);

    for (const char* line : {"", " ", "hello ", " hello", "hello 1", "beat", "beat -1", "beat 1 2", "beat 4294967296", "side", "side up", "side left right", "Side left", "titles", "title \x01", "title \xff", "title \xc3",
                             "title 1234567890123456789012345678901234567890123456789", "value 1", "value 1 2", "value 1 0 2 3", "value 3 0 2", "value 1 2 1", "value 1 1 1", "value 1. 0 2", "value .5 0 2",
                             "value 1.234 0 2", "value 1,5 0 2", "value 1e1 0 20", "value --1 -2 2", "value 1234567 0 9999999", "value a b c", "look", "look dark", "asleep", "asleep maybe", "forward 1", "sleep yes", "words \x01", "wordy", "turns", "turns maybe", "turns yes no"})
        CHECK(!fromUnit(line) || (std::printf("taken: '%s'\n", line), false));

    // The longest of each fits.
    const std::string longest(200, 'w');
    for (const auto& line : {titleLine(longest), wordsLine(longest), valueLine(Value{-99999899, -99999999, 99999999}), helloLine(std::string(16, 'v'), std::string(32, 'n')), beatLine(~0u, ~0u), moveLine(Kind::Forward, ~0u)})
        CHECK(line.size() <= MaxLine + 1);
    CHECK(asTitle(std::string(47, 'a') + "\xc3\xa4").size() == 47);  // not half of a character

    std::vector<std::string> got;
    Lines l;
    for (const char c : std::string("one\r\n") + std::string(MaxLine, 'x') + "\n" + std::string(MaxLine + 1, 'y') + "\n" + std::string(9999, 'z') + "\ntwo\nthr")
        l.take(c, [&](std::string_view s) { got.emplace_back(s); });
    CHECK((got == std::vector<std::string>{"one", std::string(MaxLine, 'x'), "two"}));
    std::puts("PASS DIAL-FW-1 each line says at the other end what it said; a broken, a long and an unknown one say nothing");
}

// The contacts as the ring goes: forward is A before B.
struct Contacts {
    int at;
    bool a() const { return at == 1 || at == 2; }
    bool b() const { return at == 2 || at == 3; }
    void go(int by) { at = (at + by) & 3; }
};

void ring() {
    for (int rest = 0; rest < 4; ++rest) {  // wherever the board's notches rest
        Contacts c{rest};
        Ring r(c.a(), c.b());
        int sum = 0, count = 0;
        const auto step = [&](int by) {
            c.go(by);
            if (const auto k = r.edge(c.a(), c.b())) ++count, sum += *k == Kind::Forward ? 1 : -1;
        };
        for (int i = 0; i < 400; ++i) step(1);
        CHECK(sum == 100 && count == 100);
        for (int i = 0; i < 400; ++i) step(-1);
        CHECK(sum == 0 && count == 200);
        for (int i = 0; i < 40; ++i) step(1), step(-1), step(1);  // every contact bounces
        CHECK(sum == 10 && count == 210);
        for (int i = 0; i < 50; ++i) step(1), step(1), step(-1), step(-1);  // half a notch and back
        CHECK(sum == 10 && count == 210);
        for (int i = 0; i < 10; ++i) step(1), step(1), step(2);  // fast: one change in each notch is not seen
        CHECK(sum == 20 && count == 220);
        for (int i = 0; i < 10; ++i) step(-1), step(2), step(-1);
        CHECK(sum == 10 && count == 230);
        for (int i = 0; i < 9; ++i) r.edge(c.a(), c.b());  // an interrupt for nothing
        CHECK(sum == 10 && count == 230);
    }
    std::puts("PASS DIAL-FW-2 the ring: each notch once, in both directions, with bounce and with a change that was not seen");
}

void push() {
    Push p;
    std::vector<uint32_t> pressed;
    const auto hold = [&](bool down, uint32_t from, uint32_t to) {
        for (uint32_t ms = from; ms < to; ms += 2)
            if (const auto at = p.level(down, ms)) pressed.push_back(*at);
    };
    hold(false, 0, 100);
    hold(true, 100, 104), hold(false, 104, 106), hold(true, 106, 110), hold(false, 110, 112);  // bounce
    hold(true, 112, 400);
    hold(false, 400, 404), hold(true, 404, 408), hold(false, 408, 600);  // and when it is let go
    CHECK((pressed == std::vector<uint32_t>{112}));
    hold(true, 600, 606), hold(false, 606, 700);  // a spark
    CHECK(pressed.size() == 1);
    hold(true, 700, 730), hold(false, 730, 760), hold(true, 760, 790), hold(false, 790, 820);  // two quick ones
    CHECK((pressed == std::vector<uint32_t>{112, 700, 760}));
    Push round;
    round.level(false, 4294967290u), round.level(true, 4294967292u);
    CHECK(round.level(true, 6) == 4294967292u);  // the clock goes round
    std::puts("PASS DIAL-FW-3 the push: one press for each, with the time it began, and none for bounce or for letting go");
}

void waiting() {
    Moves m;
    CHECK(!m.take(0));
    m.put(Kind::Back, 4294967000u), m.put(Kind::Pressed, 4294967200u), m.put(Kind::Forward, 10);
    const auto one = m.take(200);  // the clock has gone round: 496, 296 and 190 ms ago
    CHECK(one && one->kind == Kind::Pressed && m.take(200)->kind == Kind::Forward && !m.take(200));
    for (uint32_t i = 0; i < 300; ++i) m.put(Kind::Forward, i);
    CHECK(m.take(300)->ms == 300 - 128);

    Dial d("0.1.0", "dial-0200000000aa");
    CHECK(d.say(0) == "hello 1 0.1.0 dial-0200000000aa\n" && d.say(0).empty() && !d.linked(0));
    const auto hear = [&](const std::string& s, uint32_t ms) { for (const char c : s) d.hear(c, ms); };
    hear("nonsense\nforward 3\n", 5);
    CHECK(!d.linked(5) && d.face() == Face{});
    hear("\nhello\nside left\ntitle Volume\nvalue 12.5 0 100\nlook day\nbeat 4\n", 1000);
    CHECK((d.face() == Face{Side::Left, "Volume", Value{1250, 0, 10000}, true, false}) && d.linked(4000) && !d.linked(4001));
    hear("words Muted\nturns no\n", 1000);
    CHECK((d.face() == Face{Side::Left, "Volume", Value{1250, 0, 10000}, true, false, "Muted", false}));
    d.moved(Kind::Forward, 3990), d.moved(Kind::Back, 4001);
    CHECK(d.say(4005) == "hello 1 0.1.0 dial-0200000000aa\n" && d.say(4005) == "beat 4 4005\n" && d.say(4005) == "forward 3990\n");
    CHECK(d.say(4302).empty());  // the second has waited 301 ms
    const auto before = d.face();
    hear("value 12 0 1\nside up\nlook\ntitle \x02\n" + std::string(300, 'a') + "\n", 4400);
    CHECK(d.face() == before && !d.linked(4400));
    std::puts("PASS DIAL-FW-4 a move waits at most 300 ms; the dial shows what it was told, and a broken line changes nothing");
}

// The value of a role in one of the two palettes of the catalog's Look.qml, which tests/theme holds to the System UI's Theme.qml.
uint32_t role(const std::string& qml, const char* palette, const char* name) {
    auto at = qml.find(std::string("QtObject ") + palette);
    if (at == qml.npos) return ~0u;
    at = qml.find(std::string("color ") + name + ": \"#", at);
    return at == qml.npos ? ~0u : uint32_t(std::stoul(qml.substr(qml.find('#', at) + 1, 6), nullptr, 16));
}

void look(int argc, char** argv) {
    std::string qml;
    for (int i = 1; i < argc; ++i)
        if (const auto n = std::strlen(argv[i]); n > 9 && !std::strcmp(argv[i] + n - 9, "/Look.qml")) {
            std::stringstream s;
            s << std::ifstream(argv[i]).rdbuf();
            qml = s.str();
        }
    for (const auto& [palette, colours] : {std::pair("night", Night), std::pair("day", Day)}) {
        CHECK(colours.background == role(qml, palette, "ground") && colours.surface == role(qml, palette, "quiet"));
        CHECK(colours.text == role(qml, palette, "text") && colours.muted == role(qml, palette, "second") && colours.accent == role(qml, palette, "accent"));
    }
    CHECK(arc({0, 0, 100}) == 0 && arc({50, 0, 100}) == 135 && arc({100, 0, 100}) == 270 && arc({2150, 1600, 2800}) == 123 && arc({5, 9, 1}) == 0);
    CHECK(arc({99999999, -99999999, 99999999}) == 270);
    CHECK(ascii("Lautst\xc3\xa4rke \xe2\x82\xac") == "Lautst?rke ?");
    std::puts("PASS DIAL-FW-5 the arc, and the System UI's colours by day and by night");
}

}  // namespace

int main(int argc, char** argv) {
    lines();
    ring();
    push();
    waiting();
    look(argc, argv);
    return failed != 0;
}
