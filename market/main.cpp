// ivx-plugind: one request of the System UI's about the car's plugins, and its answer (README.md). systemd starts one for each
// connection; the connection is its standard input and output. With --refresh it looks what is offered, and answers nobody.
#include "Market.h"
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <csignal>
#include <cstdio>
#include <pwd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace ivx;

// Root, and the one user that the System UI runs as. The socket's mode says the same; this holds if somebody opens that.
static void known(const QString& user) {
    ucred peer{};
    socklen_t size = sizeof peer;
    if (::getsockopt(STDIN_FILENO, SOL_SOCKET, SO_PEERCRED, &peer, &size) != 0) throw Refused("this is started by a connection");
    const auto* one = ::getpwnam(user.toUtf8().constData());
    if (peer.uid != 0 && (!one || peer.uid != one->pw_uid)) throw Refused("not for this user");
}

// {"do": "now" | "refresh"} or {"do": "install" | "remove" | "on" | "off", "name": NAME}, a line, and nothing else in it.
static QJsonObject answer(const Market& asked, const QJsonObject& request) {
    auto market = asked;
    const auto what = request["do"].toString(), name = request["name"].toString();
    const bool named = what == "install" || what == "remove" || what == "on" || what == "off";
    if (request.size() != (named ? 2 : 1) || (named && name.isEmpty())) throw Refused("that is no request");
    if (what == "now") return market.now();
    if (what == "refresh") return {{"done", true}, {"said", market.refresh()}};
    if (what == "install") return {{"done", true}, {"said", market.install(name)}};
    if (what == "remove") return {{"done", true}, {"said", market.remove(name)}};
    if (what == "on" || what == "off") return {{"done", true}, {"said", market.turn(name, what == "on")}};
    throw Refused("that is no request");
}

// With --assets, for a part of the car that loads such assets itself (Navigation its maps) and has no token: {"do": "catalog"} or {"do": "link", "name",
// "version", "file"}, and nothing of the plugins. What was asked and answered is written nowhere: a map's name says where the car is driven.
static QJsonObject assets(const Station& station, const QString& kind, const QJsonObject& request) {
    const auto no = [](const char* why, const Refused& refused) { return QJsonObject{{"done", false}, {"why", why}, {"said", refused.what()}}; };
    try {
        if (request == QJsonObject{{"do", "catalog"}}) {
            QJsonArray all;
            for (const auto& one : station.assets(kind))
                if (Station::offered(one)) all.append(one);
            return {{"done", true}, {"assets", all}};
        }
        if (request["do"] != "link" || request.size() != 4) throw Refused("that is no request");
        const auto link = station.link(kind, request["name"].toString(), request["version"].toString(), "any", request["file"].toString());
        return {{"done", true}, {"url", link.url.toString(QUrl::FullyEncoded)}, {"ca", QString::fromLatin1(link.ca)}};
    } catch (const NoDepot& refused) {
        return no("no_depot", refused);
    } catch (const NotOffered& refused) {
        return no("not_offered", refused);
    } catch (const Refused& refused) {
        return no("refused", refused);
    }
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    ::umask(022);
    std::signal(SIGPIPE, SIG_IGN);  // who asked may be gone before it is done: the System UI starts anew with the new plugin
    MarketPlaces places;
    QCommandLineParser options;
    options.addHelpOption();
    options.addOption({"refresh", "Look once what is offered, for the timer."});
    options.addOption({"assets", "Answer for the depot's assets of this kind, and for no plugin.", "kind"});
    options.addOption({"user", "Who may ask, beside root.", "name", "agl-driver"});
    const std::pair<const char*, QString*> all[] = {{"config", &places.config}, {"state", &places.state}, {"plugins", &places.plugins}, {"platform", &places.platform},
        {"services", &places.services}, {"interface", &places.interface}, {"kept", &places.kept}, {"bundle", &places.bundle}, {"parked", &places.parked}, {"station", &places.station}, {"scheme", &places.scheme}};
    for (const auto& [name, into] : all) options.addOption({name, "Where it is, for a test.", "path", *into});
    options.process(app);
    for (const auto& [name, into] : all) *into = options.value(name);

    if (options.isSet("refresh")) {
        try {
            Market(places).refresh();
        } catch (const Refused& refused) {  // no way to the station, or no marketplace: the next day
            std::fprintf(stderr, "ivx-plugind: %s\n", refused.what());
        }
        return 0;
    }
    QJsonObject out;
    try {
        known(options.value("user"));
        ::alarm(5);  // for the request, not for what it asks
        QByteArray line;
        char c = 0;
        while (line.size() < 512 && ::read(STDIN_FILENO, &c, 1) == 1 && c != '\n') line += c;
        ::alarm(0);
        if (c != '\n') throw Refused("that is no request");
        const auto request = QJsonDocument::fromJson(line).object();
        out = options.isSet("assets") ? assets(Station(places.station), options.value("assets"), request) : answer(Market(places), request);
    } catch (const Refused& refused) {
        out = {{"done", false}, {"said", refused.what()}};
    }
    const auto text = QJsonDocument(out).toJson(QJsonDocument::Compact) + "\n";
    for (qsizetype at = 0; at < text.size();) {
        const auto n = ::write(STDOUT_FILENO, text.constData() + at, size_t(text.size() - at));
        if (n <= 0) break;
        at += n;
    }
    return 0;
}
