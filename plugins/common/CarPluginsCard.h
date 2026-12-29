#pragma once

#include "PageView.h"

#include "system/ivi_core/ivi_core.pb.h"

#include <cstring>

#ifndef THEIA_CODEC_system_ivi_core_CarPluginsNow
#define THEIA_CODEC_system_ivi_core_CarPluginsNow
THEIA_DECLARE_REMOTE_CODEC(system_ivi_core_CarPluginsNow)
#endif
#ifndef THEIA_CODEC_system_ivi_core_CarPlugins
#define THEIA_CODEC_system_ivi_core_CarPlugins
THEIA_DECLARE_REMOTE_CODEC(system_ivi_core_CarPlugins)
#endif
#ifndef THEIA_CODEC_system_ivi_core_CarPluginRestart
#define THEIA_CODEC_system_ivi_core_CarPluginRestart
THEIA_DECLARE_REMOTE_CODEC(system_ivi_core_CarPluginRestart)
#endif
#ifndef THEIA_CODEC_system_ivi_core_CarPluginConfigure
#define THEIA_CODEC_system_ivi_core_CarPluginConfigure
THEIA_DECLARE_REMOTE_CODEC(system_ivi_core_CarPluginConfigure)
#endif
#ifndef THEIA_CODEC_system_ivi_core_CarPluginAnswer
#define THEIA_CODEC_system_ivi_core_CarPluginAnswer
THEIA_DECLARE_REMOTE_CODEC(system_ivi_core_CarPluginAnswer)
#endif
#ifndef THEIA_CODEC_system_ivi_core_CarMarketNow
#define THEIA_CODEC_system_ivi_core_CarMarketNow
THEIA_DECLARE_REMOTE_CODEC(system_ivi_core_CarMarketNow)
#endif
#ifndef THEIA_CODEC_system_ivi_core_CarMarket
#define THEIA_CODEC_system_ivi_core_CarMarket
THEIA_DECLARE_REMOTE_CODEC(system_ivi_core_CarMarket)
#endif
#ifndef THEIA_CODEC_system_ivi_core_CarPluginInstall
#define THEIA_CODEC_system_ivi_core_CarPluginInstall
THEIA_DECLARE_REMOTE_CODEC(system_ivi_core_CarPluginInstall)
#endif
#ifndef THEIA_CODEC_system_ivi_core_CarPluginRemove
#define THEIA_CODEC_system_ivi_core_CarPluginRemove
THEIA_DECLARE_REMOTE_CODEC(system_ivi_core_CarPluginRemove)
#endif
#ifndef THEIA_CODEC_system_ivi_core_CarPluginLive
#define THEIA_CODEC_system_ivi_core_CarPluginLive
THEIA_DECLARE_REMOTE_CODEC(system_ivi_core_CarPluginLive)
#endif
#ifndef THEIA_CODEC_system_ivi_core_CarMarketRefresh
#define THEIA_CODEC_system_ivi_core_CarMarketRefresh
THEIA_DECLARE_REMOTE_CODEC(system_ivi_core_CarMarketRefresh)
#endif
#if defined(IVX_MARKET_DEV_SOURCE) && !defined(THEIA_CODEC_system_ivi_core_CarMarketSource)
#define THEIA_CODEC_system_ivi_core_CarMarketSource
THEIA_DECLARE_REMOTE_CODEC(system_ivi_core_CarMarketSource)
#endif

namespace ivx {

struct CorePortNode {
    static constexpr const char* kNodeName = "core_port";
};

// A PageCard whose page also asks IVI Core for the plugins of this car (ivx manifests/ivi_core.art): `plugins` {}: {plugins},
// `plugin_restart` {name}, `plugin_configure` {name}. And for the marketplace: `market` {}: {there, valid, doing, last, offers};
// `plugin_install` {name}, `plugin_remove` {name}, `market_refresh` {}: {done, said}, done: it was asked, and is in `doing` or `last`.
// `plugin_switch` {name, on}: the same answer; in `doing` and `last` its `what` is "on" or "off". Of `plugins`, `off` is true of one that is switched off.
// With IVX_MARKET_DEV_SOURCE, the development door (market/README.md): `market` has `source` {server, number, valid} where the car's
// marketplace has the door, and `market_source` {server} sets it, "" takes it away: {done, said}.
template <class R> struct CarPluginsCard : PageCard<R> {
    using Page = PageCard<R>;

    static std::optional<QVariantMap> act(R& nina, const ViewCall& call, const typename Page::Tell& tell) {
        rt::RemoteRef<CorePortNode, 0xd0495302, 0> core;
        const auto name = call.arguments["name"].toString().toUtf8();
        const auto send = [&](const auto& m) -> std::optional<QVariantMap> {
            if (!core.connect(500)) return std::nullopt;
            const auto r = rt::call<system_ivi_core_CarPluginAnswer>(core, m, 0, 1500);
            if (r.tag != rt::CallTag::Reply) return std::nullopt;
            return QVariantMap{{"done", r.reply.reason == system_ivx_plugin_PluginReason_PluginReason_PLUGIN_OK}, {"said", QString::fromUtf8(r.reply.said)}};
        };
        const auto ask = [&](auto m) -> std::optional<QVariantMap> {
            if (name.size() >= qsizetype(sizeof m.name)) return QVariantMap{{"done", false}};
            std::copy(name.begin(), name.end(), m.name);
            return send(m);
        };
        if (call.operation == QLatin1String("plugin_restart")) return ask(system_ivi_core_CarPluginRestart{});
        if (call.operation == QLatin1String("plugin_configure")) return ask(system_ivi_core_CarPluginConfigure{});
        if (call.operation == QLatin1String("plugin_install")) return ask(system_ivi_core_CarPluginInstall{});
        if (call.operation == QLatin1String("plugin_remove")) return ask(system_ivi_core_CarPluginRemove{});
        if (call.operation == QLatin1String("plugin_switch")) {
            system_ivi_core_CarPluginLive m{};
            const auto on = call.arguments["on"];
            if (on.typeId() != QMetaType::Bool) return QVariantMap{{"done", false}, {"said", "on or off?"}};
            std::strcpy(m.what, on.toBool() ? "switch_on" : "switch_off");
            return ask(m);
        }
        if (call.operation == QLatin1String("market_refresh")) return send(system_ivi_core_CarMarketRefresh{});
#ifdef IVX_MARKET_DEV_SOURCE
        // DEVELOPMENT DOOR. A second marketplace typed in Settings is a tool for an attacker who reaches the screen or the shell's socket:
        // it points the car at a server of their choosing. It is safe only while every package must still be signed by the fleet's release
        // key. Remove the request, the stored file and the Settings path before any car goes to a person (owner, 27 Dec 2026).
        if (call.operation == QLatin1String("market_source")) {
            system_ivi_core_CarMarketSource m{};
            const auto server = call.arguments["server"].toString().toUtf8();
            if (server.size() >= qsizetype(sizeof m.server)) return QVariantMap{{"done", false}, {"said", "that address is too long"}};
            std::copy(server.begin(), server.end(), m.server);
            return send(m);
        }
#endif
        if (call.operation == QLatin1String("market")) return market(core);
        if (call.operation != QLatin1String("plugins")) return Page::act(nina, call, tell);
        if (!core.connect(500)) return std::nullopt;
        const auto r = rt::call<system_ivi_core_CarPlugins>(core, system_ivi_core_CarPluginsNow{}, 0, 1000);
        if (r.tag != rt::CallTag::Reply) return std::nullopt;
        QVariantList all;
        for (pb_size_t i = 0; i < r.reply.plugins_count; ++i) {
            const auto& p = r.reply.plugins[i];
            all.append(QVariantMap{{"name", QString::fromUtf8(p.name)}, {"version", QString::fromUtf8(p.version)}, {"category", QString::fromUtf8(p.category)},
                                   {"about", QString::fromUtf8(p.about)}, {"state", QString::fromUtf8(p.state)}, {"why", QString::fromUtf8(p.why)},
                                   {"process", p.process}, {"settings", p.settings}, {"removable", p.removable}, {"off", !std::strcmp(p.state, "off")}});
        }
        return QVariantMap{{"plugins", all}};
    }

private:
    static std::optional<QVariantMap> market(rt::RemoteRef<CorePortNode, 0xd0495302, 0>& core) {
        if (!core.connect(500)) return std::nullopt;
        const auto r = rt::call<system_ivi_core_CarMarket>(core, system_ivi_core_CarMarketNow{}, 0, 3000);
        if (r.tag != rt::CallTag::Reply) return std::nullopt;
        const auto did = [](const system_ivi_core_CarMarketDid& d) {
            return QVariantMap{{"what", QString::fromUtf8(d.what)}, {"name", QString::fromUtf8(d.name)}, {"done", d.done}, {"said", QString::fromUtf8(d.said)}};
        };
        QVariantList offers;
        for (pb_size_t i = 0; i < r.reply.offers_count; ++i) {
            const auto& o = r.reply.offers[i];
            offers.append(QVariantMap{{"name", QString::fromUtf8(o.name)}, {"category", QString::fromUtf8(o.category)}, {"about", QString::fromUtf8(o.about)}, {"version", QString::fromUtf8(o.version)}});
        }
        QVariantMap out{{"there", r.reply.there}, {"valid", r.reply.valid}, {"doing", did(r.reply.doing)}, {"last", did(r.reply.last)}, {"offers", offers}};
#ifdef IVX_MARKET_DEV_SOURCE
        if (r.reply.has_source)
            out["source"] = QVariantMap{{"server", QString::fromUtf8(r.reply.source.server)}, {"number", qulonglong(r.reply.source.number)}, {"valid", r.reply.source.valid}};
#endif
        return out;
    }
};

}  // namespace ivx
