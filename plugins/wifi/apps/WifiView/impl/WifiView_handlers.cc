// The presenter's state as qml/ reads it, and what a person asks for as the presenter's operations. Words, not numbers, cross to the QML.
// The view keeps nothing of its own, and a password passes through it once: from the page's call into the message, whose bytes are wiped
// when it is answered. Apache-2.0.
#include "lib/WifiView.hh"
#include "lib/ivx_plugin_codecs.hh"
#include "Tracer.hh"

#include <QVariantList>
#include <algorithm>
#include <cstring>

namespace system_wifi {

namespace rt = ::theia::runtime;

namespace {

QString text(const char* s) { return QString::fromUtf8(s); }

QString word(system_wifi_WifiStatus s) {
    switch (s) {
    case system_wifi_WifiStatus_WifiStatus_WIFI_NO_ADAPTER: return "no_adapter";
    case system_wifi_WifiStatus_WifiStatus_WIFI_OFF: return "off";
    case system_wifi_WifiStatus_WifiStatus_WIFI_ON: return "on";
    default: return "no_service";
    }
}
QString word(system_wifi_WifiSecurity s) {
    switch (s) {
    case system_wifi_WifiSecurity_WifiSecurity_WIFI_PASSWORD: return "password";
    case system_wifi_WifiSecurity_WifiSecurity_WIFI_WEP: return "wep";
    case system_wifi_WifiSecurity_WifiSecurity_WIFI_ENTERPRISE: return "enterprise";
    default: return "open";
    }
}
QString word(system_wifi_WifiLink l) {
    switch (l) {
    case system_wifi_WifiLink_WifiLink_WIFI_LINK_JOINING: return "joining";
    case system_wifi_WifiLink_WifiLink_WIFI_LINK_CONNECTED: return "connected";
    case system_wifi_WifiLink_WifiLink_WIFI_LINK_ONLINE: return "online";
    default: return "";
    }
}
QString word(system_wifi_WifiProblem p) {
    static const char* const words[] = {"", "wrong_password", "out_of_reach", "no_address", "not_found", "not_usable",
                                        "failed", "busy", "unavailable", "needs_password", "password_length", "set_with_the_car"};
    return size_t(p) < std::size(words) ? words[p] : "failed";
}

// A text into a fixed field: false when it does not fit (nothing is cut short).
template <size_t N> bool put(char (&to)[N], const QVariant& from) {
    QByteArray bytes = from.toString().toUtf8();
    const bool fits = size_t(bytes.size()) < N && !bytes.contains('\0');
    if (fits) std::memcpy(to, bytes.constData(), size_t(bytes.size()));
    explicit_bzero(bytes.data(), size_t(bytes.size()));  // the copy made here; the page's own text is Qt's to free
    return fits;
}

QVariantMap refused(const char* why) { return {{"done", false}, {"problem", why}}; }

template <class M> std::optional<QVariantMap> asked(WifiInView::Ref& plugin, M& m, const WifiInView::Tell& tell) {
    const auto r = rt::call<WifiAnswer>(plugin, m, 0, 3000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    if (r.reply.has_state) tell(r.reply.state);
    return QVariantMap{{"done", r.reply.reason == system_ivx_plugin::PLUGIN_OK}, {"problem", word(r.reply.problem)}};
}

// WifiConnect and WifiJoin: a password is in the message, and is wiped from it however the call ends.
template <class M> std::optional<QVariantMap> with_password(WifiInView::Ref& plugin, M& m, const ivx::ViewCall& call, const WifiInView::Tell& tell) {
    if (!put(m.passphrase, call.arguments.value("password"))) return refused("password_length");
    const auto out = asked(plugin, m, tell);
    explicit_bzero(m.passphrase, sizeof m.passphrase);
    return out;
}

}  // namespace

std::optional<WifiState> WifiInView::read(Ref& plugin) {
    const auto r = rt::call<WifiState>(plugin, WifiNow{}, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    return r.reply;
}

QVariantMap WifiInView::map(const State& s) {
    QVariantList networks;
    QString connected;   // the one that is in use
    bool online = false;
    for (pb_size_t i = 0; i < s.networks_count; ++i) {
        const auto& n = s.networks[i];
        const bool up = n.link == system_wifi_WifiLink_WifiLink_WIFI_LINK_CONNECTED || n.link == system_wifi_WifiLink_WifiLink_WIFI_LINK_ONLINE;
        if (up && (connected.isEmpty() || n.link == system_wifi_WifiLink_WifiLink_WIFI_LINK_ONLINE)) {
            connected = text(n.name);
            online = n.link == system_wifi_WifiLink_WifiLink_WIFI_LINK_ONLINE;
        }
        const uint32_t strength = n.strength;
        networks.append(QVariantMap{{"network", text(n.network)}, {"name", text(n.name)}, {"strength", strength},
                                    {"bars", strength >= 70 ? 4 : strength >= 50 ? 3 : strength >= 30 ? 2 : 1}, {"security", word(n.security)},
                                    {"link", word(n.link)}, {"known", n.known}, {"fixed", n.fixed}});
    }
    // The same in a sentence, which Settings, System shows too.
    const QString headline = s.status == system_wifi_WifiStatus_WifiStatus_WIFI_NO_SERVICE   ? "Wi-Fi does not answer"
                             : s.status == system_wifi_WifiStatus_WifiStatus_WIFI_NO_ADAPTER ? "The car has no Wi-Fi"
                             : s.status == system_wifi_WifiStatus_WifiStatus_WIFI_OFF        ? "Wi-Fi is off"
                             : connected.isEmpty()                                ? "Not connected"
                             : online ? "Connected to " + connected : "Connected to " + connected + ", no internet";
    return {{"status", word(s.status)}, {"scanning", s.scanning}, {"networks", networks}, {"connected", connected}, {"online", online},
            {"headline", headline}, {"in_settings", headline}, {"connecting", text(s.connecting)}, {"connecting_name", text(s.connecting_name)},
            {"problem", word(s.problem)}, {"problem_name", text(s.problem_name)}, {"problem_network", text(s.problem_network)}};
}

std::optional<QVariantMap> WifiInView::act(Ref& plugin, const ivx::ViewCall& call, const Tell& tell) {
    const QString& op = call.operation;
    const auto& a = call.arguments;
    if (op == "power") {
        WifiPower m{};
        m.on = a.value("on").toBool();
        return asked(plugin, m, tell);
    }
    if (op == "scan") {
        WifiScan m{};
        return asked(plugin, m, tell);
    }
    if (op == "connect") {
        WifiConnect m{};
        if (!put(m.network, a.value("network"))) return refused("out_of_reach");
        return with_password(plugin, m, call, tell);
    }
    if (op == "join") {
        WifiJoin m{};
        if (!put(m.name, a.value("name"))) return refused("not_found");
        return with_password(plugin, m, call, tell);
    }
    if (op == "disconnect") {
        WifiDisconnect m{};
        if (!put(m.network, a.value("network"))) return refused("out_of_reach");
        return asked(plugin, m, tell);
    }
    if (op == "forget") {
        WifiForget m{};
        if (!put(m.network, a.value("network"))) return refused("out_of_reach");
        return asked(plugin, m, tell);
    }
    return refused("failed");
}

void WifiView::init(WifiViewState& s) {
    rt::tracer_for(kNodeName).set_reporting(false);  // no trace records of this node: its calls carry a password (the presenter's init)
    s.view.init(*this);
}
void WifiView::handle_cast(const WifiState& m, WifiViewState& s) { s.view.event(m); }
void WifiView::handle_info(const char* info, WifiViewState& s) { s.view.info(*this, info); }

}  // namespace system_wifi
