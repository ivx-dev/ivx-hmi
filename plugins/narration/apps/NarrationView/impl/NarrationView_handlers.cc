#include "lib/NarrationView.hh"

namespace system_nina_narration {
namespace {

namespace rt = ::theia::runtime;

// How a step ended, as a word for the QML; empty: one that this card does not know, and `reason` says it.
const char* word(NarrationEnd e) {
    switch (e) {
    case NARRATION_NOTED: return "noted";
    case NARRATION_DONE: return "done";
    case NARRATION_SENT: return "sent";
    case NARRATION_ASKS: return "asks";
    case NARRATION_LEFT: return "left";
    case NARRATION_FAILED: return "failed";
    default: return "";
    }
}

template <class M> std::optional<NarrationState> page(NarrationInView::Ref& nina, const M& m) {
    const auto r = rt::call<NarrationState>(nina, m, 0, 1000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    return r.reply;
}

}  // namespace

std::optional<NarrationState> NarrationInView::read(Ref& nina) { return page(nina, NarrationNow{}); }

QVariantMap NarrationInView::map(const State& s) {
    QVariantList steps;
    for (pb_size_t i = 0; i < s.steps_count; ++i) {
        const auto& step = s.steps[i];
        QVariantList why;
        for (pb_size_t j = 0; j < step.why_count; ++j)
            why.append(QVariantMap{{"says", QString::fromUtf8(step.why[j].says)}, {"rule", QString::fromUtf8(step.why[j].rule)}});
        steps.append(QVariantMap{{"number", qint64(step.number)},
                                 {"at", qint64(step.at)},
                                 {"who", QString::fromUtf8(step.who)},
                                 {"what", QString::fromUtf8(step.what)},
                                 {"end", QString::fromLatin1(word(step.end))},
                                 {"reason", QString::fromUtf8(step.end_why)},
                                 {"why", why},
                                 {"more", int(step.more)}});
    }
    return {{"steps", steps}, {"earlier", qint64(s.earlier)}};
}

// `earlier` {number}: the steps before that one. They are the answer's and not told: the state is the newest page.
std::optional<QVariantMap> NarrationInView::act(Ref& nina, const ivx::ViewCall& call, const Tell&) {
    if (call.operation != QLatin1String("earlier")) return QVariantMap{{"done", false}};
    NarrationBefore m{};
    m.number = call.arguments["number"].toULongLong();
    const auto before = page(nina, m);
    if (!before) return std::nullopt;
    auto answer = map(*before);
    answer.insert("done", true);
    return answer;
}

void NarrationView::init(NarrationViewState& s) { s.view.init(*this); }
void NarrationView::handle_cast(const NarrationState& m, NarrationViewState& s) { s.view.event(m); }
void NarrationView::handle_info(const char* info, NarrationViewState& s) { s.view.info(*this, info); }

}  // namespace system_nina_narration
