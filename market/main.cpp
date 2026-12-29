// ivx-plugind: one request of the System UI's about the car's plugins, and its answer (README.md). systemd starts one for each
// connection; the connection is its standard input and output. With --refresh it looks at the listing, and answers nobody.
#include "Market.h"
#include <QCommandLineParser>
#include <QCoreApplication>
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

// {"do": "now" | "refresh"} or {"do": "install" | "remove" | "on" | "off", "name": NAME}, a line, and nothing else in it; and, behind the switch,
// {"do": "source", "server": URL}.
static QJsonObject answer(const Market& asked, const QJsonObject& request) {
    auto market = asked;
    const auto what = request["do"].toString(), name = request["name"].toString();
#ifdef IVX_MARKET_DEV_SOURCE
    // DEVELOPMENT DOOR. A second marketplace typed in Settings is a tool for an attacker who reaches the screen or the shell's socket: it
    // points the car at a server of their choosing. It is safe only while every package must still be signed by the fleet's release key.
    // Remove the request, the stored file and the Settings path before any car goes to a person (owner, 27 Dec 2026).
    if (what == "source") {
        if (request.size() != 2 || !request["server"].isString()) throw Refused("that is no request");
        return {{"done", true}, {"said", market.source(request["server"].toString())}};
    }
#endif
    const bool named = what == "install" || what == "remove" || what == "on" || what == "off";
    if (request.size() != (named ? 2 : 1) || (named && name.isEmpty())) throw Refused("that is no request");
    if (what == "now") return market.now();
    if (what == "refresh") return {{"done", true}, {"said", market.refresh()}};
    if (what == "install") return {{"done", true}, {"said", market.install(name)}};
    if (what == "remove") return {{"done", true}, {"said", market.remove(name)}};
    if (what == "on" || what == "off") return {{"done", true}, {"said", market.turn(name, what == "on")}};
    throw Refused("that is no request");
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    ::umask(022);
    std::signal(SIGPIPE, SIG_IGN);  // who asked may be gone before it is done: the System UI starts anew with the new plugin
    MarketPlaces places;
    QCommandLineParser options;
    options.addHelpOption();
    options.addOption({"refresh", "Look at the listing once, for the timer."});
    options.addOption({"user", "Who may ask, beside root.", "name", "agl-driver"});
    const std::pair<const char*, QString*> all[] = {{"config", &places.config}, {"state", &places.state}, {"plugins", &places.plugins}, {"platform", &places.platform},
        {"services", &places.services}, {"interface", &places.interface}, {"kept", &places.kept}, {"bundle", &places.bundle}, {"parked", &places.parked}, {"scheme", &places.scheme}};
    for (const auto& [name, into] : all) options.addOption({name, "Where it is, for a test.", "path", *into});
    options.process(app);
    for (const auto& [name, into] : all) *into = options.value(name);

    if (options.isSet("refresh")) {
        try {
            Market(places).refresh();
        } catch (const Refused& refused) {  // no network, or no marketplace: the next day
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
        while (line.size() < 256 && ::read(STDIN_FILENO, &c, 1) == 1 && c != '\n') line += c;
        ::alarm(0);
        if (c != '\n') throw Refused("that is no request");
        out = answer(Market(places), QJsonDocument::fromJson(line).object());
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
