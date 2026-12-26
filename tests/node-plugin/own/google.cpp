// The person's account with a Google of the test's own: what the page says, and that nothing of the sign-in is said anywhere
// (../plugin_check.cpp has the rest).
#include "Rig.h"
#include "Server.h"

#include <mutex>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    auto& google = rig.plugin("google");
    std::mutex mutex;
    std::map<std::string, std::string> says;  // the first part of a path: the whole answer
    QStringList asked;
    ivx::net::Server server([&](const std::string& in) {
        const std::lock_guard lock(mutex);
        asked << QString::fromStdString(in);
        for (const auto& [path, answer] : says)
            if (in.find(" /" + path) != in.npos) return answer;
        return ivx::net::reply("404 Not Found", "", "");
    });
    const auto answer = [&](const std::string& path, const std::string& status, const std::string& body) {
        const std::lock_guard lock(mutex);
        says[path] = ivx::net::reply(status, "", body);
    };
    const auto well = [&] {
        answer("oauth2.googleapis.com/token", "200 OK", R"({"access_token":"ACCESS-WORD","expires_in":3600})");
        answer("www.googleapis.com/calendar/v3/calendars/primary/events?", "200 OK",
               R"({"items":[{"summary":"Dinner","start":{"date":"2026-12-26"},"end":{"date":"2026-12-27"}},{"summary":"Lunch","start":{"date":"2026-12-27"},"end":{"date":"2026-12-28"}}]})");
        answer("tasks.googleapis.com/tasks/v1/users/@me/lists?", "200 OK", R"({"items":[{"id":"l1","title":"Home"}]})");
        answer("tasks.googleapis.com/tasks/v1/lists/l1/tasks?", "200 OK", R"({"items":[{"id":"t","title":"Water the plants","position":"1"}]})");
    };
    well();
    const QString file = rig.root + "/sign-in/google-token.json", choice = rig.root + "/sign-in/google-token-services.json";
    google.env["IVX_GOOGLE_FROM"] = QString::fromStdString("http://" + server.host());
    google.env["IVX_GOOGLE_SIGN_IN"] = file;
    auto& core = rig.core;
    const auto state = [&] { return core->see("google")["state"].toObject(); };
    const auto phase = [&](const char* word) {
        const bool so = Rig::wait([&] { return state()["phase"] == word; });
        if (!so) qCritical() << word << state();
        return so;
    };

    CHECK(rig.start() && rig.show(google, "full") && phase("no sign-in") && core->says("google", "#line", "Nobody is signed in to Google in this car."));
    CHECK(core->says("google", "#calendar", "not signed in") && core->ask("page google document.getElementById('again').hidden") == "true" && server.calls == 0);
    std::puts("PASS GO-01 without a sign-in it says so and asks nobody");

    CHECK(write(file, R"({"client_id":"CLIENT-WORD","client_secret":"SECRET-WORD","refresh_token":"REFRESH-WORD","account":"a@example.org",
                          "scopes":["https://www.googleapis.com/auth/calendar.readonly","https://www.googleapis.com/auth/tasks"]})"));
    CHECK(phase("well") && state()["link"] == "well" && core->says("google", "#line", "Google is signed in and answers."));
    CHECK(core->says("google", "#calendar", "2 events in the next month, read just now") && core->says("google", "#tasks", "1 open task, read just now"));
    {
        const std::lock_guard lock(mutex);
        CHECK(asked.size() == 4 && asked[0].startsWith("POST ") && asked[0].endsWith("refresh_token=REFRESH-WORD&client_secret=SECRET-WORD"));
        CHECK(asked[1].contains("authorization: Bearer ACCESS-WORD") && !asked[1].contains("REFRESH-WORD"));
    }
    std::puts("PASS GO-02 a sign-in that is written while it runs is taken, and the calendar and the tasks are read");

    CHECK(rig.kill(google) && phase("well"));
    CHECK(write(choice, R"({"services":["calendar"]})") && core->says("google", "#tasks", "not used"));
    CHECK(phase("well") && write(choice, R"({"services":["calendar","tasks"]})") && core->says("google", "#tasks", "1 open task, read just now"));
    std::puts("PASS GO-03 what the person chose is used and nothing else, also after a crash");

    answer("www.googleapis.com/calendar/v3/calendars/primary/events?", "403 Forbidden", R"({"error":{"message":"for a@example.org","status":"PERMISSION_DENIED"}})");
    CHECK(core->press("google", "#again") && phase("refused") && state()["link"] == "refused" && core->says("google", "#calendar", "refused by Google, read just now"));
    CHECK(core->says("google", "#tasks", "1 open task, read just now"));
    well();
    CHECK(core->press("google", "#again") && phase("well"));
    std::puts("PASS GO-04 one service that Google refuses takes nothing from the other, and the person asks again");

    answer("oauth2.googleapis.com/token", "400 Bad Request", R"({"error":"invalid_grant","error_description":"REFRESH-WORD has ended"})");
    CHECK(rig.kill(google) && phase("ended") && core->says("google", "#line", "The Google sign-in has ended. Sign in again."));
    CHECK(QFile::remove(file) && phase("no sign-in"));
    std::puts("PASS GO-05 a sign-in that Google does not take any more is said to have ended");

    CHECK(rig.supervisor->logged.contains("google's token end: invalid_grant") && rig.supervisor->logged.contains("403 PERMISSION_DENIED"));
    for (const char* secret : {"CLIENT-WORD", "SECRET-WORD", "REFRESH-WORD", "ACCESS-WORD", "example.org", "Dinner", "Water"})
        CHECK(!rig.supervisor->logged.contains(secret));
    std::puts("PASS GO-06 the log has why it failed, and nothing of the sign-in, the account, the calendar or the tasks");
    return 0;
}
