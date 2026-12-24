#pragma once

#include "View.h"

#include "system/nina_page/nina_page.pb.h"

#include <string>

namespace ivx {

// The view node of a card that Nina serves as a page of Nina Live's (ivx manifests/nina_page.art): what the page asks goes
// to her node as it is, and what her panel tells comes to the page. Nothing here reads the JSON. `R` is the netgraph's
// reference to her node. In the page it is globalThis.__ninaTransport (ivi-core/web/nina.js).
template <class R> struct PageCard {
    using Ref = R;
    using State = system_nina_page_PageState;
    using Tell = std::function<void(const State&)>;

    static std::optional<State> read(Ref& nina) {
        const auto r = rt::call<State>(nina, system_nina_page_PageNow{}, 0, 1000);
        if (r.tag != rt::CallTag::Reply) return std::nullopt;
        return r.reply;
    }
    static QVariantMap map(const State&) { return {}; }
    // `page` {path, body}: {status, body}.
    static std::optional<QVariantMap> act(Ref& nina, const ViewCall& call, const Tell&) {
        const auto path = call.arguments["path"].toString().toUtf8(), body = call.arguments["body"].toString().toUtf8();
        auto asked = std::make_unique<system_nina_page_PageCall>();
        if (call.operation != QLatin1String("page")) return QVariantMap{{"status", 404}};
        if (path.size() >= qsizetype(sizeof asked->path) || body.size() > qsizetype(sizeof asked->body.bytes)) return QVariantMap{{"status", 413}};
        std::copy(path.begin(), path.end(), asked->path);
        std::copy(body.begin(), body.end(), asked->body.bytes);
        asked->body.size = pb_size_t(body.size());
        const auto r = rt::call<system_nina_page_PageAnswer>(nina, *asked, 0, 4000);
        if (r.tag != rt::CallTag::Reply) return std::nullopt;
        return QVariantMap{{"status", r.reply.status},
                           {"body", QString::fromUtf8(reinterpret_cast<const char*>(r.reply.body.bytes), r.reply.body.size)}};
    }
};

// `Card` is another than PageCard for a view that has a state of its own beside its page: its act() gives `page` to PageCard's.
template <class R, class Card = PageCard<R>> class PageView : public View<Card> {
    using Base = View<Card>;
    using Event = system_nina_page_PageEvent;

public:
    using Base::event;
    // Those of every such card come here.
    void event(const system_nina_page_PageState& s) {
        if (s.plugin == R::tipc_instance) Base::event(s);
    }
    void event(const Event& e) {
        if (e.plugin != R::tipc_instance) return;
        const std::string start = e.start;
        if (!start_.empty() && (start != start_ || e.number != number_ + 1)) this->link_->said("up", {});  // some were missed: read all again
        start_ = start;
        number_ = e.number;
        this->link_->said(QString::fromUtf8(e.name), QString::fromUtf8(reinterpret_cast<const char*>(e.body.bytes), e.body.size));
    }
    template <class Node> void info(Node& node, std::string_view what) {
        if (what == "groups") {  // before the base reads anew, so that nothing falls between
            node.template pg_leave<Event>();
            node.template pg_join<Event>();  // when it fails so does the base's, which asks again
        }
        Base::info(node, what);
    }

private:
    std::string start_;
    uint64_t number_ = 0;
};

}  // namespace ivx
