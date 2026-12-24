#pragma once

#include "PageView.h"

#include "system/ivi_core/ivi_core.pb.h"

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

namespace ivx {

struct CorePortNode {
    static constexpr const char* kNodeName = "core_port";
};

// A PageCard whose page also asks IVI Core for the plugins of this car (ivx manifests/ivi_core.art): `plugins` {}: {plugins},
// `plugin_restart` {name}, `plugin_configure` {name}.
template <class R> struct CarPluginsCard : PageCard<R> {
    using Page = PageCard<R>;

    static std::optional<QVariantMap> act(R& nina, const ViewCall& call, const typename Page::Tell& tell) {
        rt::RemoteRef<CorePortNode, 0xd0495302, 0> core;
        const auto name = call.arguments["name"].toString().toUtf8();
        const auto ask = [&](auto m) -> std::optional<QVariantMap> {
            if (name.size() >= qsizetype(sizeof m.name)) return QVariantMap{{"done", false}};
            std::copy(name.begin(), name.end(), m.name);
            if (!core.connect(500)) return std::nullopt;
            const auto r = rt::call<system_ivi_core_CarPluginAnswer>(core, m, 0, 1000);
            if (r.tag != rt::CallTag::Reply) return std::nullopt;
            return QVariantMap{{"done", r.reply.reason == system_ivx_plugin_PluginReason_PluginReason_PLUGIN_OK}};
        };
        if (call.operation == QLatin1String("plugin_restart")) return ask(system_ivi_core_CarPluginRestart{});
        if (call.operation == QLatin1String("plugin_configure")) return ask(system_ivi_core_CarPluginConfigure{});
        if (call.operation != QLatin1String("plugins")) return Page::act(nina, call, tell);
        if (!core.connect(500)) return std::nullopt;
        const auto r = rt::call<system_ivi_core_CarPlugins>(core, system_ivi_core_CarPluginsNow{}, 0, 1000);
        if (r.tag != rt::CallTag::Reply) return std::nullopt;
        QVariantList all;
        for (pb_size_t i = 0; i < r.reply.plugins_count; ++i) {
            const auto& p = r.reply.plugins[i];
            all.append(QVariantMap{{"name", QString::fromUtf8(p.name)}, {"version", QString::fromUtf8(p.version)}, {"category", QString::fromUtf8(p.category)},
                                   {"about", QString::fromUtf8(p.about)}, {"state", QString::fromUtf8(p.state)}, {"why", QString::fromUtf8(p.why)},
                                   {"process", p.process}, {"settings", p.settings}});
        }
        return QVariantMap{{"plugins", all}};
    }
};

}  // namespace ivx
