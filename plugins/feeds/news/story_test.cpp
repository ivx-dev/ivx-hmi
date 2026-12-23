#include "Story.h"

#include <cstdio>
#include <fstream>
#include <iterator>

using namespace ivx::feeds;
namespace {
int failed = 0;
#define CHECK(x) ((x) ? void() : (void)(++failed, std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x)))
template <class T> void same(const T& a, const T& b, int line) {
    if (a != b) ++failed, std::printf("line %d: not as wanted\n", line);
}
void same(const std::string& a, const char* b, int line) {
    if (a != b) ++failed, std::printf("line %d: \"%s\", wanted \"%s\"\n", line, a.c_str(), b);
}
#define SAME(a, b) same(a, b, __LINE__)

std::string rss(const std::string& items) {
    return "<?xml version=\"1.0\"?><rss version=\"2.0\" xmlns:media=\"http://search.yahoo.com/mrss/\" "
           "xmlns:dc=\"http://purl.org/dc/elements/1.1/\"><channel><title>The Herald</title>"
           "<image><title>logo</title></image>" + items + "</channel></rss>";
}

void rss2() {
    const auto p = parse(rss(
        "<item><title><![CDATA[Bridge opens]]></title><media:title>a picture</media:title>"
        "<description>&lt;p&gt;It &lt;b&gt;opens&lt;/b&gt; at noon.&lt;/p&gt;&lt;p&gt;More.&lt;/p&gt;</description>"
        "<pubDate>Wed, 23 Dec 2026 12:19:49 -0500</pubDate></item>"
        "<item><title>  </title><description>no title</description></item>"
        "<item><title>Second</title><dc:date>2026-12-23T21:26:51Z</dc:date></item>"));
    CHECK(p.ok && p.stories.size() == 2);
    if (p.stories.size() != 2) return;
    SAME(p.stories[0].title, "Bridge opens");
    SAME(p.stories[0].summary, "It opens at noon.");
    SAME(p.stories[0].published, int64_t(1798046389));
    SAME(p.stories[1].published, int64_t(1798061211));
    SAME(p.stories[1].summary, "");
}

void rss1() {
    const auto p = parse("<rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\" "
                         "xmlns=\"http://purl.org/rss/1.0/\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\">"
                         "<channel><title>Station</title></channel>"
                         "<item><title>One</title><description>First.</description><dc:date>2026-12-23T22:26:51+01:00</dc:date></item></rdf:RDF>");
    CHECK(p.ok && p.stories.size() == 1);
    if (p.stories.empty()) return;
    SAME(p.stories[0].title, "One");
    SAME(p.stories[0].published, int64_t(1798061211));
}

void atom() {
    const auto p = parse("<feed xmlns=\"http://www.w3.org/2005/Atom\"><title>A blog</title><entry>"
                         "<title type=\"xhtml\"><div xmlns=\"http://www.w3.org/1999/xhtml\">Salt &amp; <i>pepper</i></div></title>"
                         "<updated>2026-12-23T21:26:51.250Z</updated><content type=\"html\">&lt;p&gt;Text&lt;/p&gt;</content></entry></feed>");
    CHECK(p.ok && p.stories.size() == 1);
    if (p.stories.empty()) return;
    SAME(p.stories[0].title, "Salt & pepper");
    SAME(p.stories[0].summary, "Text");
    SAME(p.stories[0].published, int64_t(1798061211));
}

void strangers() {
    CHECK(!parse("").ok);
    CHECK(!parse("<html><body>Sign in to the hotel's network</body></html>").ok);
    CHECK(!parse(rss("<item><title>cut off</title>").substr(0, 250)).ok);
    CHECK(parse(rss("<item><title>cut off</title>").substr(0, 250)).stories.empty());
    CHECK(parse(rss("")).ok);  // a feed with no story is one
    const std::string bomb = "<!DOCTYPE rss [<!ENTITY a \"ha\"><!ENTITY b \"&a;&a;&a;&a;\">]>"
                             "<rss version=\"2.0\"><channel><item><title>&b;</title></item></channel></rss>";
    CHECK(!parse(bomb).ok);
    CHECK(!parse("<!DOCTYPE rss [<!ENTITY a SYSTEM \"file:///etc/passwd\">]><rss><channel><item><title>&a;</title></item></channel></rss>").ok);
    std::string many;
    for (int i = 0; i < 500; ++i) many += "<item><title>t" + std::to_string(i) + "</title></item>";
    CHECK(parse(rss(many)).stories.size() == MaxStories && parse(rss(many)).ok);
    const auto long_ = parse(rss("<item><title>" + std::string(500000, 'x') + "</title></item><item><title>" +
                                 std::string(3000, 'y') + "</title></item>"));
    CHECK(long_.ok);
    for (const auto& s : long_.stories) CHECK(s.title.size() <= MaxTitle);
    std::string deep;
    for (int i = 0; i < 20000; ++i) deep += "<a>";
    CHECK(!parse(rss(deep)).ok);
}

void text() {
    SAME(plain("a  \n b\t c", 99), "a b c");
    SAME(plain("Q&amp;A &#8217;s &#x20AC;5 &unknown; R&D", 99), "Q&A \u2019s \u20AC5 &unknown; R&D");
    SAME(plain("3 < 4 and 5 > 2", 99), "3 < 4 and 5 > 2");
    SAME(plain("<script>evil()</script>good<style>p{}</style>", 99), "good");
    SAME(plain("<!-- <b>no</b> -->yes", 99), "yes");
    SAME(plain("<p> </p><p>the first with words</p><p>second</p>", 99), "the first with words");
    SAME(plain("one<br>two", 99), "one two");
    SAME(plain("ab\u202Ecd\u2060e\u200B", 99), "abcde");  // letters that turn the line round, or are not seen
    SAME(plain("<a href=\"x\"", 99), "");
    SAME(plain("&#0;&#xD800;&#x110000;x", 99), "&#x110000;x");
    const auto cut = plain("The quick brown fox jumps over the lazy dog", 20);
    SAME(cut, "The quick brown\u2026");
    for (size_t max = 4; max < 40; ++max) {  // never half a character
        const auto s = plain("\u00E4\u00F6\u00FC\u20AC\u20AC\u20AC\U0001F600\U0001F600\U0001F600\U0001F600", max);
        CHECK(s.size() <= max);
        CHECK(parse(rss("<item><title>" + s + "</title></item>")).ok);
    }
}

void dates() {
    SAME(when("Wed, 23 Dec 2026 21:26:51 GMT"), int64_t(1798061211));
    SAME(when("23 Dec 26 16:26:51 EST"), int64_t(1798061211));
    SAME(when("23 December 2026 21:26:51 +0000"), int64_t(1798061211));
    SAME(when("2026-12-23T21:26:51+00:00"), int64_t(1798061211));
    SAME(when("2026-12-23"), int64_t(1797984000));
    for (const char* bad : {"", "yesterday", "Wed, 23 Foo 2026 21:26:51 GMT", "2026-13-01T00:00:00Z", "2026-12-23T25:00:00Z",
                            "23 Dec 2026 21:26:51 XYZ", "0001-01-01T00:00:00Z", "2026-12-23x"})
        SAME(when(bad), int64_t(0));
}
}  // namespace

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {  // feeds from files, to look at
        std::ifstream f(argv[i], std::ios::binary);
        const std::string s{std::istreambuf_iterator<char>(f), {}};
        const auto p = parse(s);
        std::printf("%s: %s %zu %s\n", argv[i], p.ok ? "ok" : "NO", p.stories.size(), p.problem.c_str());
        for (size_t k = 0; k < p.stories.size() && k < 3; ++k)
            std::printf("  %lld | %s | %s\n", (long long)p.stories[k].published, p.stories[k].title.c_str(), p.stories[k].summary.c_str());
    }
    rss2(), rss1(), atom(), strangers(), text(), dates();
    std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed != 0;
}
