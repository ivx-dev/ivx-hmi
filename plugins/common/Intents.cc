#include "Intents.h"

#include "Logger.hh"
#include "MachineInstance.hh"
#include "NodeRef.hh"
#include "lib/ivx_plugin_codecs.hh"

#include <algorithm>
#include <cstring>
#include <memory>
#include <utility>

namespace ivx::plugin {
namespace {

namespace rt = ::theia::runtime;
using IntentsNow = system_nina_intents_IntentsNow;
using IntentsState = system_nina_intents_IntentsState;
using IntentAnswer = system_nina_intents_IntentAnswer;

struct NinaIntents {
    static constexpr const char* kNodeName = "intents";
};
using Ref = rt::RemoteRef<NinaIntents, 0xd049530b, 0>;  // the ledger's role nina-intents
constexpr int Connect = 500, Read = 2000;
constexpr int Wait = 4000;  // she reads the subject again before she answers
constexpr auto Said = std::chrono::seconds(6);

template <size_t N> bool put(char (&to)[N], const std::string& from) {
    to[from.copy(to, N - 1)] = '\0';
    return from.size() < N;
}
template <size_t N> std::string text(const char (&from)[N]) { return {from, ::strnlen(from, N)}; }

template <class Answer, class Question> std::unique_ptr<Answer> ask(const Question& q, int wait) {
    Ref nina;
    if (!nina.connect(Connect)) return {};
    auto r = rt::call<Answer>(nina, q, 0, wait);
    if (r.tag != rt::CallTag::Reply) return {};
    return std::make_unique<Answer>(r.reply);
}

}  // namespace

Intents::Intents(Identity me, std::function<void()> changed) : me_(std::move(me)), change_(std::move(changed)) {
    const uint32_t here = rt::stack_instance_offset();
    there_.subscribe(Ref::tipc_type, here, here);
    thread_ = std::thread([this] { run(); });
    there_.start([this](const rt::TopologyEvent& e) {
        {
            const std::lock_guard lock(mutex_);
            came_ = e.present;
        }
        wake_.notify_one();
    });
}

Intents::~Intents() {
    there_.stop();
    {
        const std::lock_guard lock(mutex_);
        stop_ = true;
    }
    wake_.notify_one();
    thread_.join();
}

Intents::Now Intents::now() const {
    const std::lock_guard lock(mutex_);
    return now_;
}

void Intents::send(const std::string& action, const std::string& subject, const std::string& id, const std::string& words) {
    system_nina_intents_Intent m{};
    // One that is cut would be another's.
    if (!put(m.plugin, me_.name) || !put(m.version, me_.version) || !put(m.action, action) || !put(m.subject, subject) || !put(m.id, id) || !put(m.text, words))
        return refuse("Nina cannot do that.");
    {
        const std::lock_guard lock(mutex_);
        if (wish_) return;
        wish_ = m;
    }
    wake_.notify_one();
}

void Intents::showing(const std::string& subject, const std::string& id) {
    system_nina_intents_IntentShown m{};
    m.open = true;
    if (put(m.subject, subject) && put(m.id, id)) show(m);
}
void Intents::left() { show({}); }

void Intents::joined() {
    {
        const std::lock_guard lock(mutex_);
        if (!came_) came_ = true;
    }
    wake_.notify_one();
}

void Intents::show(const system_nina_intents_IntentShown& page) {
    {
        const std::lock_guard lock(mutex_);
        if (page.open == front_.open && text(page.subject) == text(front_.subject) && text(page.id) == text(front_.id)) return;
        page_ = front_ = page;
        put(page_->plugin, me_.name), put(page_->version, me_.version);
    }
    wake_.notify_one();
}

void Intents::told(const system_nina_intents_IntentsState& s) {
    {
        const std::lock_guard lock(mutex_);
        Now now;
        now.able = s.able;
        now.refused = now_.refused;
        if (s.plugin == me_.name) now.action = text(s.action), now.subject = text(s.subject), now.id = text(s.id);
        const auto mine = me_.name + ".";
        for (pb_size_t i = 0; i < s.lacks_count; ++i)
            if (const auto one = text(s.lacks[i]); one.compare(0, mine.size(), mine) == 0) now.lacks.insert(one.substr(mine.size()));
        if (now == now_) return;
        now_ = std::move(now);
    }
    change_();
}

void Intents::refuse(const std::string& why) {
    {
        const std::lock_guard lock(mutex_);
        now_.refused = why;
        until_ = std::chrono::steady_clock::now() + Said;
    }
    wake_.notify_one();
    change_();
}

void Intents::run() {
    std::unique_lock lock(mutex_);
    for (;;) {
        const auto due = [this] { return stop_ || wish_ || page_ || came_; };
        if (now_.refused.empty()) wake_.wait(lock, [&] { return due() || !now_.refused.empty(); });
        else if (!wake_.wait_until(lock, until_, due) && std::chrono::steady_clock::now() >= until_) {
            now_.refused.clear();
            lock.unlock();
            change_();
            lock.lock();
        }
        if (stop_) return;
        const auto came = std::exchange(came_, {});
        if (came == true && front_.open) page_ = front_, put(page_->plugin, me_.name), put(page_->version, me_.version);
        // The page before the wish: the wish is about what it shows, and is what is before them last.
        const auto page = std::exchange(page_, {});
        const auto wish = std::exchange(wish_, {});
        lock.unlock();
        if (came == true) {
            if (const auto s = ask<IntentsState>(IntentsNow{}, Read)) told(*s);
        } else if (came == false) {
            told({});
        }
        if (page) ask<IntentAnswer>(*page, Wait);
        if (wish) {
            // No answer: nobody knows whether she has it, and it is not said twice.
            const auto a = ask<IntentAnswer>(*wish, Wait);
            if (!a) refuse("Nina does not answer.");
            else if (a->reason != system_ivx_plugin::PLUGIN_OK) refuse(a->why[0] ? text(a->why) : "Nina cannot do that.");
            rt::process_logger().info("intent " + text(wish->action) + ": " + (!a ? "no answer" : a->reason == system_ivx_plugin::PLUGIN_OK ? "taken" : "refused"));
        }
        lock.lock();
    }
}

}  // namespace ivx::plugin
