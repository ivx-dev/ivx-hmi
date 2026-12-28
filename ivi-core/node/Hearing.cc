#include "Hearing.h"
#include "IvxLog.h"

#include "TimerService.hh"

#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>

namespace system_keyboard {

void KeyboardEar::init(KeyboardEarState&) {}
void KeyboardEar::handle_info(const char* what, KeyboardEarState&) {
    if (std::strcmp(what, "groups")) return;
    pg_leave<PageEvent>();
    if (!pg_join<PageEvent>().ok) ::theia::runtime::process_timers().send_after(4000, *this, "groups");
}
void KeyboardEar::handle_cast(const PageState&, KeyboardEarState&) {}
void KeyboardEar::handle_cast(const PageEvent& m, KeyboardEarState& s) { s.heard(m); }

}  // namespace system_keyboard

namespace ivx {
namespace {

namespace rt = ::theia::runtime;
using system_keyboard::KeyboardEar;

struct NinaKeyboard { static constexpr const char* kNodeName = "keyboard"; };

}  // namespace

HearingLink::HearingLink(rt::TipcMux& mux, std::function<void(const QString&, bool)> dictated, std::function<void(bool, const QString&)> dictation)
    : dictated_(std::move(dictated)), dictation_(std::move(dictation)) {
    node_.state().heard = [this](const system_nina_page_PageEvent& e) {
        if (e.plugin || std::strcmp(e.name, "ev")) return;  // a card's
        const auto said = QJsonDocument::fromJson(QByteArray(reinterpret_cast<const char*>(e.body.bytes), int(e.body.size))).object();
        if (said["ev"] == "dictated") dictated_(said["text"].toString(), said["final"].toBool());
        // What we asked for ourselves is known here, and an answer to an older wish must not undo a newer one.
        if (said["ev"] == "dictation" && !said["on"].toBool() && said["why"] != "asked") dictation_(false, {});
    };
    auto* bound = mux.bind_node(node_, KeyboardEar::kTipcType, KeyboardEar::kTipcInstance);
    if (!bound) {
        ivx::log::say(ivx::log::Warn, "TIPC gives the keyboard's voice key no address: it does nothing\n");
        return;
    }
    mux.register_cast<system_nina_page_PageState>(bound, node_);
    mux.register_cast<system_nina_page_PageEvent>(bound, node_);
    node_.pg_attach(KeyboardEar::kNodeName, bound, KeyboardEar::kTipcType, KeyboardEar::kTipcInstance);
    bound_ = true;
}

void HearingLink::start() {
    if (!bound_) return;
    node_.start();
    const uint32_t groups = rt::PgClient::kSupTipcType, keeper = rt::PgClient::sup_instance();
    keeper_.subscribe(groups, keeper, keeper);
    keeper_.start([this](const rt::TopologyEvent& e) { if (e.present) rt::post_info(node_, "groups"); });
    thread_ = std::thread([this] { run(); });
    started_ = true;
}

void HearingLink::quit() {
    if (!started_) return;
    {
        const std::lock_guard lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    thread_.join();
    keeper_.stop();
}

HearingLink::~HearingLink() {
    if (started_) node_.stop("end");
}

void HearingLink::ask(Hearing wanted) {
    {
        const std::lock_guard lock(mutex_);
        wanted_ = wanted;
        asked_ = true;
    }
    wake_.notify_all();
}

void HearingLink::run() {
    std::unique_lock lock(mutex_);
    while (!stop_) {
        // That nobody hears lapses at hers after 15 s: it is said again while it is wanted.
        const auto due = [this] { return stop_ || asked_; };
        if (wanted_ == Hearing::None) wake_.wait_for(lock, std::chrono::seconds(5), due);
        else wake_.wait(lock, due);
        if (stop_) break;
        asked_ = false;
        const auto wanted = wanted_;
        lock.unlock();
        QString why;
        const bool done = say(wanted, &why);
        lock.lock();
        if (!done && wanted == Hearing::On && !asked_) {  // nobody hears: the key does not say that somebody does
            lock.unlock();
            dictation_(false, why);
            lock.lock();
        }
    }
}

bool HearingLink::say(Hearing wanted, QString* why) {
    *why = "Nina does not answer";
    rt::RemoteRef<NinaKeyboard, 0xd0495309u, 0u> nina;
    if (!nina.connect(500)) {
        if (wanted == Hearing::On) ivx::log::say(ivx::log::Warn, "voice key: Nina's keyboard node is not there\n");
        return false;
    }
    auto call = std::make_unique<system_nina_page_PageCall>();
    std::strcpy(call->path, "/api/do");
    const std::string body = std::string("{\"action\":\"dictate\",\"arg\":\"") + (wanted == Hearing::On ? "on" : wanted == Hearing::Off ? "off" : "none") + "\"}";
    std::copy(body.begin(), body.end(), call->body.bytes);
    call->body.size = pb_size_t(body.size());
    const auto r = rt::call<system_nina_page_PageAnswer>(nina, *call, 0, 2000);
    const bool done = r.tag == rt::CallTag::Reply && r.reply.status == 200;
    if (!done && wanted == Hearing::On) {
        if (r.tag == rt::CallTag::Reply) {
            const QByteArray body(reinterpret_cast<const char*>(r.reply.body.bytes), int(r.reply.body.size));
            ivx::log::say(ivx::log::Warn, "voice key: Nina refuses, %d %.300s\n", int(r.reply.status), body.constData());
            // "dictate: nobody hears now: the microphone is off": the last of it is for the person.
            *why = QJsonDocument::fromJson(body).object()["error"].toString().section(": ", -1);
        } else {
            ivx::log::say(ivx::log::Warn, "voice key: no answer from Nina (%d)\n", int(r.tag));
        }
    }
    return done;
}

}  // namespace ivx
