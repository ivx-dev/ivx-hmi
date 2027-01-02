// The radio's node in IVI Core: the messages of the radio, as what its QML reads (qml/Radio.qml).
#include "lib/WebRadioView.hh"

#include "lib/ivx_plugin_codecs.hh"

namespace system_web_radio {
namespace {

namespace rt = ::theia::runtime;
constexpr int Read = 1000, Act = 2500;  // an act: the audio service's time in it, too

QString word(RadioPhase p) {
    switch (p) {
    case RADIO_STOPPED: return "stopped";
    case RADIO_WAITING: return "waiting";
    case RADIO_STARTING: return "starting";
    case RADIO_PLAYING: return "playing";
    case RADIO_PAUSED: return "paused";
    default: return {};
    }
}

QString word(RadioWaits w) {
    switch (w) {
    case RADIO_WAITS_FOR_ITS_TURN: return "turn";
    case RADIO_WAITS_FOR_ANOTHER_SOUND: return "otherSound";
    case RADIO_WAITS_FOR_THE_CARS_SOUND: return "carsSound";
    default: return {};
    }
}

QString word(RadioProblem p) {
    switch (p) {
    case RADIO_PROBLEM_NONE: return {};
    case RADIO_STATION_DID_NOT_PLAY: return "didNotPlay";
    case RADIO_STATION_STOPPED_AT_ONCE: return "stoppedAtOnce";
    case RADIO_STATION_NO_SOUND: return "noSound";
    case RADIO_STATION_STOPPED: return "stoppedPlaying";
    case RADIO_STATION_WENT_QUIET: return "wentQuiet";
    case RADIO_NO_OTHER_STATION: return "noOtherStation";
    case RADIO_PLAYER_NOT_REACHABLE: return "playerNotReachable";
    case RADIO_PLAYER_NO_ANSWER: return "playerNoAnswer";
    case RADIO_PLAYER_REFUSED: return "playerRefused";
    case RADIO_OTHER_SOURCE: return "otherSource";
    case RADIO_AUDIO_NO_ANSWER: return "audioNoAnswer";
    case RADIO_AUDIO_GONE: return "audioGone";
    case RADIO_TURN_RAN_OUT: return "turnRanOut";
    case RADIO_NO_SUCH_STATION: return "noSuchStation";
    case RADIO_NOTHING_PLAYS: return "nothingPlays";
    case RADIO_NOT_KEPT: return "notKept";
    case RADIO_NO_INTERNET: return "noInternet";
    default: return "unknown";  // of a later radio
    }
}

QString word(RadioSearch s) {
    switch (s) {
    case RADIO_SEARCHING: return "searching";
    case RADIO_SEARCH_DONE: return "done";
    case RADIO_SEARCH_OFFLINE: return "offline";
    default: return {};
    }
}

template <size_t N, size_t M> QVariantList ids(const char (&from)[N][M], size_t count) {
    QVariantList out;
    for (size_t i = 0; i < count; ++i) out.append(QString::fromUtf8(from[i]));
    return out;
}

template <class M> std::optional<QVariantMap> asked(RadioInView::Ref& radio, const M& m, const RadioInView::Tell& tell) {
    const auto r = rt::call<RadioAnswer>(radio, m, 0, Act);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    tell(r.reply.state);
    return QVariantMap{{"done", r.reply.reason == system_ivx_plugin::PLUGIN_OK}, {"problem", word(r.reply.problem)}};
}

}  // namespace

std::optional<RadioState> RadioInView::read(Ref& radio) {
    const auto r = rt::call<RadioState>(radio, RadioNow{}, 0, Read);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    return r.reply;
}

QVariantMap RadioInView::map(const State& s) {
    return {{"state", word(s.phase)},
            {"station", QString::fromUtf8(s.station)},
            {"name", QString::fromUtf8(s.name)},
            {"problem", word(s.problem)},
            {"about", QString::fromUtf8(s.problem_station)},
            {"before", QString::fromUtf8(s.before)},
            {"liked", ids(s.liked, s.liked_count)},
            {"lately", ids(s.lately, s.lately_count)},
            {"query", QString::fromUtf8(s.query)},
            {"search", word(s.search)},
            {"waits", word(s.waits_for)}};
}

std::optional<QVariantMap> RadioInView::act(Ref& radio, const ivx::ViewCall& call, const Tell& tell) {
    const auto station = call.arguments["station"].toString().toUtf8();
    if (station.size() >= qsizetype(sizeof RadioPlay{}.station)) return QVariantMap{{"done", false}, {"problem", word(RADIO_NO_SUCH_STATION)}};
    if (call.operation == QLatin1String("play")) {
        RadioPlay m{};
        std::copy(station.begin(), station.end(), m.station);
        return asked(radio, m, tell);
    }
    if (call.operation == QLatin1String("like")) {  // {station, on}
        RadioLike m{};
        std::copy(station.begin(), station.end(), m.station);
        m.on = call.arguments["on"].toBool();
        return asked(radio, m, tell);
    }
    if (call.operation == QLatin1String("next")) return asked(radio, RadioNext{}, tell);
    if (call.operation == QLatin1String("stop")) return asked(radio, RadioStop{}, tell);
    if (call.operation == QLatin1String("find")) {  // {name}; the state says when it is done, and `found` has them
        RadioFind m{};
        const auto name = call.arguments["name"].toString().trimmed().toUtf8();
        if (name.size() >= qsizetype(sizeof m.name)) return QVariantMap{{"done", false}, {"problem", word(RADIO_NO_SUCH_STATION)}};
        std::copy(name.begin(), name.end(), m.name);
        return asked(radio, m, tell);
    }
    if (const bool all = call.operation == QLatin1String("list"); all || call.operation == QLatin1String("found")) {
        const auto r = all ? rt::call<RadioStations>(radio, RadioList{}, 0, Read) : rt::call<RadioStations>(radio, RadioFound{}, 0, Read);
        if (r.tag != rt::CallTag::Reply) return std::nullopt;
        QVariantList stations;
        for (size_t i = 0; i < r.reply.stations_count; ++i) {
            const auto& s = r.reply.stations[i];
            stations.append(QVariantMap{{"id", QString::fromUtf8(s.station)}, {"name", QString::fromUtf8(s.name)},
                                        {"genre", QString::fromUtf8(s.genre)}, {"aside", s.aside}});
        }
        return QVariantMap{{"done", true}, {"stations", stations}};
    }
    return QVariantMap{{"done", false}, {"problem", word(RADIO_PROBLEM_NONE)}};
}

void WebRadioView::init(WebRadioViewState& s) { s.view.init(*this); }
void WebRadioView::handle_cast(const RadioState& m, WebRadioViewState& s) { s.view.event(m); }
void WebRadioView::handle_info(const char* info, WebRadioViewState& s) { s.view.info(*this, info); }

}  // namespace system_web_radio
