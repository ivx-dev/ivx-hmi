#include "Story.h"

#include <expat.h>

#include <cctype>
#include <cstring>
#include <ctime>
#include <memory>

namespace ivx::feeds {
namespace {

constexpr size_t MaxField = 64 * 1024;  // of raw text, before the mark-up is taken out

void utf8(std::string& to, uint32_t c) {
    if (c == 0 || c > 0x10FFFF || (c >= 0xD800 && c < 0xE000)) return;
    if (c < 0x80) {
        to += char(c);
    } else if (c < 0x800) {
        to += char(0xC0 | c >> 6);
        to += char(0x80 | (c & 63));
    } else if (c < 0x10000) {
        to += char(0xE0 | c >> 12);
        to += char(0x80 | (c >> 6 & 63));
        to += char(0x80 | (c & 63));
    } else {
        to += char(0xF0 | c >> 18);
        to += char(0x80 | (c >> 12 & 63));
        to += char(0x80 | (c >> 6 & 63));
        to += char(0x80 | (c & 63));
    }
}

// The entity that begins at `at` ('&'), appended to `to`. Returns its length; 0: it is none, and '&' is a letter.
size_t entity(std::string_view text, size_t at, std::string& to) {
    const size_t end = text.find(';', at);
    if (end == text.npos || end - at > 10) return 0;
    const std::string_view name = text.substr(at + 1, end - at - 1);
    if (name.size() > 1 && name[0] == '#') {
        const bool hex = name[1] == 'x' || name[1] == 'X';
        uint32_t c = 0;
        size_t i = hex ? 2 : 1;
        if (i == name.size()) return 0;
        for (; i < name.size(); ++i) {
            if (hex ? !std::isxdigit((unsigned char)name[i]) : !std::isdigit((unsigned char)name[i])) return 0;
            const char d = char(std::tolower((unsigned char)name[i]));
            c = c * (hex ? 16 : 10) + uint32_t(d <= '9' ? d - '0' : d - 'a' + 10);
            if (c > 0x10FFFF) return 0;
        }
        utf8(to, c);
        return end - at + 1;
    }
    static constexpr struct { const char* name; uint32_t c; } Known[] = {
        {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", ' '}, {"ndash", 0x2013},
        {"mdash", 0x2014}, {"lsquo", 0x2018}, {"rsquo", 0x2019}, {"ldquo", 0x201C}, {"rdquo", 0x201D},
        {"hellip", 0x2026}, {"pound", 0xA3}, {"euro", 0x20AC}, {"eacute", 0xE9}, {"egrave", 0xE8}, {"auml", 0xE4},
        {"ouml", 0xF6}, {"uuml", 0xFC}, {"szlig", 0xDF}, {"ccedil", 0xE7}, {"middot", 0xB7}, {"bull", 0x2022}};
    for (const auto& k : Known)
        if (name == k.name) {
            utf8(to, k.c);
            return end - at + 1;
        }
    return 0;
}

// Letters without a shape, and those that turn the line round: a title could hide or reorder words with them.
bool unseen(uint32_t c) {
    return (c >= 0x7F && c < 0xA0) || c == 0xAD || c == 0x061C || (c >= 0x200B && c <= 0x200F) ||
           (c >= 0x2028 && c <= 0x202E) || (c >= 0x2060 && c <= 0x206F) || c == 0xFEFF || (c >= 0xE0000 && c <= 0xE0FFF);
}

// One character of valid UTF-8 (expat gives no other). Its length.
size_t next(std::string_view s, size_t i, uint32_t& c) {
    const unsigned char a = (unsigned char)s[i];
    const size_t n = a < 0x80 ? 1 : a < 0xE0 ? 2 : a < 0xF0 ? 3 : 4;
    if (n == 1 || i + n > s.size()) {
        c = a;
        return 1;
    }
    c = a & (0xFF >> (n + 1));
    for (size_t k = 1; k < n; ++k) c = c << 6 | ((unsigned char)s[i + k] & 63);
    return n;
}

// Single spaces, no unseen letters, and never more than `max` bytes: cut at a word, with "…".
std::string tidy(std::string_view s, size_t max) {
    std::string out;
    bool space = false;
    for (size_t i = 0; i < s.size();) {
        uint32_t c = 0;
        const size_t n = next(s, i, c);
        if (c <= ' ' || c == 0xA0 || c == 0x2028 || c == 0x2029) {
            space = !out.empty();
        } else if (!unseen(c)) {
            if (space) out += ' ';
            space = false;
            out.append(s.substr(i, n));
        }
        i += n;
    }
    if (out.size() <= max) return out;
    size_t cut = max - 3;  // the room of "…"
    while (cut && ((unsigned char)out[cut] & 0xC0) == 0x80) --cut;
    const size_t word = out.rfind(' ', cut);
    if (word != out.npos && word > cut / 2) cut = word;
    out.resize(cut);
    while (!out.empty() && (out.back() == ' ' || out.back() == ',')) out.pop_back();
    return out + "…";
}

std::string lower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = char(std::tolower((unsigned char)c));
    return out;
}

const char* const Rss1 = "http://purl.org/rss/1.0/";
const char* const Atom = "http://www.w3.org/2005/Atom";
const char* const Dc = "http://purl.org/dc/elements/1.1/";
const char* const Rdf = "http://www.w3.org/1999/02/22-rdf-syntax-ns#";

struct Reader {
    enum Field { None, Title, Summary, Content, Published, Updated };

    XML_Parser parser = nullptr;
    Parsed out;
    std::string own;  // the name space of the feed's own elements
    int depth = 0, item = 0, field = 0;  // `item`, `field`: the depth at which they began; 0: not in one
    Field which = None;
    std::string text[6];

    void stop(const char* why) {
        if (out.problem.empty()) out.problem = why;
        XML_StopParser(parser, XML_FALSE);
    }

    static Field named(std::string_view space, std::string_view name, const std::string& own) {
        if (space == Dc) return name == "date" ? Published : None;
        if (space != own) return None;
        if (name == "title") return Title;
        if (own == Atom)
            return name == "summary" ? Summary : name == "content" ? Content : name == "published" ? Published
                 : name == "updated" ? Updated : None;
        return name == "description" ? Summary : name == "pubDate" ? Published : None;
    }

    void begin(const char* full) {
        ++depth;
        const std::string_view all = full;
        const size_t bar = all.rfind('|');
        const std::string_view space = bar == all.npos ? "" : all.substr(0, bar);
        const std::string_view name = bar == all.npos ? all : all.substr(bar + 1);
        if (depth == 1) {
            if (name == "rss" && space.empty()) own.clear();
            else if (name == "RDF" && space == Rdf) own = Rss1;
            else if (name == "feed" && space == Atom) own = Atom;
            else stop("neither RSS nor Atom");
            return;
        }
        if (!item) {
            if (space == own && name == (own == Atom ? "entry" : "item")) {
                item = depth;
                for (auto& t : text) t.clear();
            }
            return;
        }
        if (field) return;  // mark-up inside a field (Atom's xhtml): its words count
        if (depth == item + 1 && (which = named(space, name, own)) != None) {
            field = depth;
            if (!text[which].empty()) which = None;  // the first one counts
        }
    }

    void end() {
        if (field == depth) {
            field = 0;
            which = None;
        } else if (field) {
            letters(" ", 1);
        }
        if (item == depth) {
            item = 0;
            Story s;
            s.title = plain(text[Title], MaxTitle);
            s.summary = plain(text[text[Summary].empty() ? Content : Summary], MaxSummary);
            s.published = when(text[Published]);
            if (!s.published) s.published = when(text[Updated]);
            if (!s.title.empty()) out.stories.push_back(std::move(s));
            if (out.stories.size() == MaxStories) XML_StopParser(parser, XML_FALSE);
        }
        --depth;
    }

    void letters(const char* s, int n) {
        if (which != None && text[which].size() + size_t(n) <= MaxField) text[which].append(s, size_t(n));
    }
};

}  // namespace

std::string plain(std::string_view html, size_t max) {
    std::string out, skipping;
    for (size_t i = 0; i < html.size();) {
        const char c = html[i];
        const char after = i + 1 < html.size() ? html[i + 1] : ' ';
        if (c == '<' && (std::isalpha((unsigned char)after) || after == '/' || after == '!')) {
            const size_t end = html.substr(i, 4) == "<!--" ? html.find("-->", i) : html.find('>', i);
            if (end == html.npos) break;
            size_t from = i + 1 + (after == '/'), to = from;
            while (to < end && std::isalnum((unsigned char)html[to])) ++to;
            const std::string name = lower(html.substr(from, to - from));
            if (skipping.empty() && after != '/' && (name == "script" || name == "style")) skipping = name;
            else if (after == '/' && name == skipping) skipping.clear();
            else if (skipping.empty() && after == '/' && name == "p" && !tidy(out, max).empty()) break;
            if (name == "p" || name == "br" || name == "div" || name == "li") out += ' ';
            i = html.find('>', end) + 1;
            continue;
        }
        if (skipping.empty()) {
            if (const size_t n = c == '&' ? entity(html, i, out) : 0) {
                i += n;
                continue;
            }
            out += c;
        }
        ++i;
    }
    return tidy(out, max);
}

int64_t when(std::string_view text) {
    const std::string s = tidy(text, 64);
    std::tm t{};
    int used = 0;
    long off = 0;  // seconds east of Greenwich
    const char* rest = nullptr;
    const auto digits = [](const char* p, int n) {
        for (int i = 0; i < n; ++i)
            if (!std::isdigit((unsigned char)p[i])) return false;
        return true;
    };
    if (std::sscanf(s.c_str(), "%4d-%2d-%2d%n", &t.tm_year, &t.tm_mon, &t.tm_mday, &used) == 3 && used == 10) {
        rest = s.c_str() + 10;
        if (*rest == 'T' || *rest == ' ') {
            int n = 0;
            if (std::sscanf(rest + 1, "%2d:%2d%n", &t.tm_hour, &t.tm_min, &n) != 2) return 0;
            rest += 1 + n;
            if (std::sscanf(rest, ":%2d%n", &t.tm_sec, &n) == 1) rest += n;
            if (*rest == '.')
                do ++rest;
                while (std::isdigit((unsigned char)*rest));
        } else if (*rest) {
            return 0;
        }
        --t.tm_mon;
    } else {
        const char* p = std::strchr(s.c_str(), ',');
        p = p ? p + 1 : s.c_str();
        char month[4] = {};
        t = {};
        if (std::sscanf(p, " %2d %3[A-Za-z]%*[a-z] %4d%n", &t.tm_mday, month, &t.tm_year, &used) != 3 &&
            std::sscanf(p, " %2d %3[A-Za-z] %4d%n", &t.tm_mday, month, &t.tm_year, &used) != 3)
            return 0;
        static const std::string Months = "janfebmaraprmayjunjulaugsepoctnovdec";
        const size_t at = Months.find(lower(month));
        if (std::strlen(month) != 3 || at == Months.npos || at % 3) return 0;
        t.tm_mon = int(at / 3);
        if (t.tm_year < 100) t.tm_year += t.tm_year < 70 ? 2000 : 1900;
        rest = p + used;
        int n = 0;
        if (std::sscanf(rest, " %2d:%2d%n", &t.tm_hour, &t.tm_min, &n) != 2) return 0;
        rest += n;
        if (std::sscanf(rest, ":%2d%n", &t.tm_sec, &n) == 1) rest += n;
    }
    while (*rest == ' ') ++rest;
    if (*rest == '+' || *rest == '-') {
        const long sign = *rest++ == '-' ? -1 : 1;
        if (!digits(rest, 2)) return 0;
        const char* m = rest + 2 + (rest[2] == ':');
        off = sign * (((rest[0] - '0') * 10 + rest[1] - '0') * 3600L + (digits(m, 2) ? ((m[0] - '0') * 10 + m[1] - '0') * 60L : 0));
    } else if (*rest) {
        static constexpr struct { const char* name; int hours; } Zones[] = {
            {"Z", 0}, {"GMT", 0}, {"UT", 0}, {"UTC", 0}, {"EST", -5}, {"EDT", -4}, {"CST", -6}, {"CDT", -5},
            {"MST", -7}, {"MDT", -6}, {"PST", -8}, {"PDT", -7}, {"BST", 1}, {"CET", 1}, {"CEST", 2}};
        bool known = false;
        for (const auto& z : Zones)
            if (!std::strcmp(rest, z.name)) {
                off = z.hours * 3600L;
                known = true;
            }
        if (!known) return 0;
    }
    if (t.tm_year < 1990 || t.tm_year > 2200 || t.tm_mon < 0 || t.tm_mon > 11 || t.tm_mday < 1 || t.tm_mday > 31 ||
        t.tm_hour < 0 || t.tm_hour > 23 || t.tm_min < 0 || t.tm_min > 59 || t.tm_sec < 0 || t.tm_sec > 60)
        return 0;
    t.tm_year -= 1900;
    return int64_t(timegm(&t)) - off;
}

Parsed parse(std::string_view xml) {
    Reader r;
    const std::unique_ptr<std::remove_pointer_t<XML_Parser>, decltype(&XML_ParserFree)> parser(
        XML_ParserCreateNS(nullptr, '|'), XML_ParserFree);
    if (!parser || xml.size() > size_t(1) << 30) return {false, "no parser", {}};
    r.parser = parser.get();
    XML_SetUserData(r.parser, &r);
    XML_SetElementHandler(
        r.parser, [](void* u, const XML_Char* name, const XML_Char**) { static_cast<Reader*>(u)->begin(name); },
        [](void* u, const XML_Char*) { static_cast<Reader*>(u)->end(); });
    XML_SetCharacterDataHandler(r.parser, [](void* u, const XML_Char* s, int n) { static_cast<Reader*>(u)->letters(s, n); });
    // A feed has no use for entities of its own; an attack has.
    XML_SetStartDoctypeDeclHandler(r.parser, [](void* u, const XML_Char*, const XML_Char*, const XML_Char*, int internal) {
        if (internal) static_cast<Reader*>(u)->stop("it declares entities of its own");
    });
    const auto status = XML_Parse(r.parser, xml.data(), int(xml.size()), XML_TRUE);
    if (status != XML_STATUS_OK && r.out.stories.size() < MaxStories) {
        if (r.out.problem.empty())
            r.out.problem = std::string(XML_ErrorString(XML_GetErrorCode(r.parser))) + ", line " +
                            std::to_string(XML_GetCurrentLineNumber(r.parser));
        r.out.stories.clear();
        return std::move(r.out);
    }
    r.out.ok = true;
    return std::move(r.out);
}

}  // namespace ivx::feeds
