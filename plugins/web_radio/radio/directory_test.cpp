// What is taken of the directory's answer, which anybody can write into.
#include "Directory.h"

#include <cstdio>
#include <cstdlib>

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "Failed at %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

using namespace ivx::radio;

static std::string one(const std::string& name, const std::string& url, int n = 1, const std::string& more = R"("codec": "MP3", "hls": 0, "tags": "jazz,swing")") {
    char id[40];
    std::snprintf(id, sizeof id, "00000000-0000-0000-0000-%012d", n);
    return R"({"stationuuid": ")" + std::string(id) + R"(", "name": ")" + name + R"(", "url_resolved": ")" + url + R"(", )" + more + "}";
}

int main() {
    CHECK(searchPath("Jazz & Söul/1").rfind("/json/stations/search?name=Jazz%20%26%20S%C3%B6ul%2F1&order=", 0) == 0);

    const auto some = readFound("[" + one("  Swiss\\n Jazz ", "http://a.example/1") + "," + one("Swiss Pop", "http://a.example/2", 2) + "," +
                                one("Jazz Swiss 2", "https://b.example/3", 3, R"("codec": "AAC")") + "," + one("Radio Swiss Jazz", "http://a.example/1", 4) + "," +
                                one("Swiss Jazz 5", "http://c.example/5", 5) + "," + one("SWISS JAZZ 5", "https://c.example/5", 7) + "," + one("Swiss Jazz 6", "http://c.example/6", 6, R"("hls": 1)") + "]", "radio swiss jazz", {"aac"});
    CHECK(some && some->size() == 3 && some->at(0).name == "Swiss Jazz" && some->at(0).genre == "jazz" && some->at(0).id == "rb-00000000-0000-0000-0000-000000000001");
    CHECK(some->at(1).name == "Swiss Jazz 5" && some->at(2).name == "Jazz Swiss 2");
    std::puts("PASS every telling word is in the name, each name and each address once, MP3 first, no playlists");

    std::string mixed;
    const char* const codecs[] = {"AAC", "AAC+", "OGG", "MP3", "UNKNOWN", "", "AAC,H.264", "FLAC"};
    for (int n = 0; n < 8; ++n) mixed += (n ? "," : "[") + one("Kind " + std::to_string(n), "http://k.example/" + std::to_string(n), n, "\"codec\": \"" + std::string(codecs[n]) + "\"");
    mixed += "]";
    const auto names = [&](const std::set<std::string>& plays) {
        std::string all;
        for (const auto& s : *readFound(mixed, "kind", plays)) all += s.name.substr(5);
        return all;
    };
    CHECK(names({"mp3", "ogg", "oga"}) == "32");
    CHECK(names({"mp3", "aac", "ogg", "flac"}) == "30127");
    CHECK(names({}) == "3");
    std::puts("PASS only what the player has a decoder for; MP3 before it has said so");

    for (const char* wrong : {"", "{}", "[", "null", "\"x\""}) CHECK(!readFound(wrong, "x"));
    for (const char* odd : {"[]", "[1, null, {}, {\"stationuuid\": 5}, {\"stationuuid\": \"../../x\", \"name\": \"x\", \"url_resolved\": \"http://a.example/\"}]"})
        CHECK(readFound(odd, "x")->empty());
    std::string many = "[";
    for (int n = 0; n < 40; ++n) many += (n ? "," : "") + one("Long " + std::to_string(n) + std::string(400, 'x') + "é", "http://a.example/" + std::to_string(n), n);
    const auto long_ = readFound(many + "]", "long");
    CHECK(long_->size() == MostFound && long_->at(0).name.size() <= 95);
    std::puts("PASS an answer that is none, or odd, or too much");

    for (const char* good : {"http://stream.example.org:8000/a?b=1", "https://a.example/", "http://93.184.216.34:80/x"}) CHECK(outside(good));
    for (const char* bad : {"http://127.0.0.1/", "http://127.1/", "http://2130706433/", "http://0x7f.0.0.1/", "http://10.0.0.1/", "http://192.168.1.1/", "http://172.20.0.1/",
                            "http://169.254.169.254/", "http://100.64.0.1/", "http://0.0.0.0/", "http://224.0.0.1/", "http://localhost/", "http://localhost./", "http://nas.local/",
                            "http://router.lan/x", "http://nas/", "http://[::1]/", "http://a.example@127.0.0.1/", "http://a.example\\@b/", "file:///etc/passwd", "ftp://a.example/",
                            "http://a.example/ x", "http://a.example/\nstop", "http:///x", "", "http://.", "http://192.168.1.1./"})
        CHECK(!outside(bad) || !std::fprintf(stderr, "%s\n", bad));
    std::puts("PASS nothing inside the car or a home by its address, and nothing but http");
}
