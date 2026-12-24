// The weather with a service of the test's own: where the car is at each query, and what the view says of it
// (../plugin_check.cpp has the rest).
#include "Rig.h"

#include <QRegularExpression>
#include "FakeMet.h"

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Rig rig(argc, argv);
    auto& weather = rig.plugin("weather");
    FakeMet met;
    weather.env["IVX_WEATHER_FROM"] = QString::fromStdString(met.env());
    weather.env["IVX_WEATHER_CONTACT"] = "weather@example.org";
    CHECK(rig.area("none") && rig.start() && rig.show(weather, "full"));
    auto& core = rig.core;
    const auto phase = [&](const char* word, int ms = 5000) {
        return Rig::wait([&] { return core->see("weather")["state"].toObject()["phase"] == word; }, ms);
    };
    const auto link = [&](const char* word) {
        return Rig::wait([&] { return core->see("weather")["state"].toObject()["link"].toString() == word; }, 5000);
    };
    // Nina Live's card in the page: its words on now, or that it is not there.
    const auto live = [&](const char* part) {
        return core->ask(QString("page weather document.querySelector('nina-weather-card')?.shadowRoot?.querySelector('%1')?.textContent ?? 'none'").arg(part));
    };
    const auto shows = [&](const char* part, const char* text) {
        const bool so = Rig::wait([&] { return live(part) == text; }, 5000);
        if (!so) qCritical() << part << live(part);
        return so;
    };
    const auto asked = [&] { return rig.supervisor->logged.contains("the area in tenths of a degree"); };
    CHECK(phase("noPlace") && link("") && Rig::wait(asked) && core->says("weather", "weather.line", "The car does not know where it is"));
    QTest::qWait(3000);
    CHECK(core->says("weather", "#caution", "") && met.server.calls == 0);
    std::puts("PASS WE-01 nobody knows where the car is: no request, and nobody is asked for anything");

    CHECK(rig.area("485 -23") && phase("ready") && link("well") && shows(".big", "21°") && live(".what b").startsWith("Light rain"));
    CHECK(core->says("weather", "#caution", "Stand-in: not a real forecast"));
    // The graph is drawn, whose forecast it is stands under it, and the page is not wider than its place.
    CHECK(live(".src").startsWith("Forecast: Stand-in: not a real forecast.") && live(".scroll").contains(" mm"));
    CHECK(core->ask("page weather document.documentElement.scrollWidth <= innerWidth") == "true");
    // Its words are in Live's order, "Thu 24", and the head does not say the card's first line again.
    CHECK(live(".scroll").contains(QLocale(QLocale::English).toString(QDate::currentDate(), "ddd d")) && core->ask("text weather weather.line") == "");
    QTest::qWait(500);
    CHECK(core->ask("grab weather forecast") == "ok");
    for (const auto& pid : Rig::renderers())
        std::printf("the page's process:\n%s", qPrintable(Rig::run("/bin/grep", {"-E", "^Rss(Anon|Shmem)", "/proc/" + pid + "/status"}).second));
    {   // All of it, by the names that Nina Live's card reads: 48 hours, then steps of six, to the tenth day.
        const auto all = QJsonDocument::fromJson(core->ask("call weather series {}").toUtf8()).object();
        const auto hours = all["hours"].toArray();
        const auto first = hours[0].toObject(), last = hours[hours.size() - 1].toObject();
        CHECK(hours.size() == 80 && first["h"] == 1 && last["h"] == 6 && first["temp"] == 21 && first["sym"] == "lightrain" && first["feels"] == 21);
        for (const char* key : {"t", "dew", "hum", "cloud", "low", "pres", "wind", "dir", "rain", "pop"}) CHECK(first.contains(key) && last.contains(key));
        CHECK(first["t"].toString().endsWith("Z") && qAbs(QDateTime::fromString(first["t"].toString(), Qt::ISODate).secsTo(QDateTime::currentDateTime())) < 3700);
        CHECK(all["lat"] == 48.5 && all["lon"] == -2.3 && all["invented"] == true && all["source"] == "Stand-in: not a real forecast");
    }
    CHECK(rig.show(weather, "card") && Rig::wait([&] {  // Nina Live's line: now; today and the next two days, each with what is known of it
        static const QRegularExpression line("^Stand-in: 21 °C, light rain; today [a-z ]+ 21/\\d+ °C( \\S+ mm)?, \\S+ [a-z ]+ \\d+/36 °C \\S+ mm");
        return line.match(core->ask("text weather weather.line")).hasMatch();
    }, 5000));
    std::printf("the card: %s\n", qPrintable(core->ask("text weather weather.line")));
    CHECK(core->ask("grab weather card") == "ok");
    CHECK(rig.show(weather, "full"));
    const auto request = QString::fromStdString(met.last());
    CHECK(met.server.calls == 1 && request.startsWith("GET /weatherapi/locationforecast/2.0/complete?lat=48.5&lon=-2.3 HTTP/1.1\r\n"));
    CHECK(request.contains("\r\nUser-Agent: ivx-weather/0.1 weather@example.org\r\n") && !request.contains("ookie"));
    std::puts("PASS WE-02 the forecast of the area, asked once and with nothing else in the question; the screen says stand-in");

    CHECK(rig.area("488 -23") && Rig::wait([&] { return met.server.calls == 2; }, 15000) && phase("ready"));  // it drove on, 30 km
    CHECK(QString::fromStdString(met.last()).startsWith("GET /weatherapi/locationforecast/2.0/complete?lat=48.8&lon=-2.3 HTTP/1.1\r\n"));
    CHECK(rig.area("489 -23") && rig.kill(weather) && Rig::wait([&] { return met.server.calls == 3; }) && phase("ready"));
    CHECK(QString::fromStdString(met.last()).contains("lat=48.9&lon=-2.3 "));  // where it is at that query
    std::puts("PASS WE-03 the car drives on: the forecast of where it is then, asked by itself");

    met.status = 500;
    CHECK(rig.kill(weather) && phase("unreachable") && link("unreachable"));
    CHECK(core->says("weather", "weather.line", "The weather service does not answer") && shows(".big", "none"));
    QTest::qWait(3000);
    CHECK(met.server.calls == 4);
    std::puts("PASS WE-04 the service fails: it says so, shows no weather, and does not press");

    met.status = 403;
    CHECK(rig.kill(weather) && phase("unreachable") && link("refused") && core->says("weather", "weather.line", "The weather service refuses to answer"));
    met.status = 200;
    CHECK(rig.kill(weather) && phase("ready") && link("well") && shows(".big", "21°"));
    std::puts("PASS WE-05 it refuses, and is well again");

    // As an image has it that sets neither.
    const int calls = met.server.calls;
    core.reset();
    CHECK(rig.supervisor->end());
    for (const char* key : {"IVX_WEATHER_FROM", "IVX_WEATHER_CONTACT"}) weather.env.remove(key);
    CHECK(rig.start() && rig.show(weather, "full") && phase("notSetUp") && link("unset") && core->says("weather", "#caution", "Stand-in: not the car's place"));
    CHECK(core->says("weather", "weather.line", "The weather service is not set up in this car"));
    CHECK(rig.supervisor->logged.contains("is not asked: IVX_WEATHER_CONTACT") && !rig.supervisor->logged.contains("resolve") && met.server.calls == calls);
    CHECK(core->ask("grab weather full") == "ok");
    CHECK(rig.show(weather, "card") && core->says("weather", "weather.line", "The weather service is not set up in this car"));
    std::puts("PASS WE-06 nobody to reach is named: the service is not asked");
    return 0;
}
