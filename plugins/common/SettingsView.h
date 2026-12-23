#pragma once

#include "SettingsFields.h"
#include "ViewLink.h"

#include "TimerService.hh"

#include <cmath>
#include <limits>
#include <optional>

// The settings in a plugin's view. In act():
//
//   if (ivx::isSettings(call)) return ivx::settings<MySettingsGet, MySettingsSet, MySettingsNow, MySettingsAnswer>(plugin, call);
//
// and in QML
//
//   model.call("settings", {}, answer)              answer(came, {settings, set_back})
//   model.call("settings_set", {step: 5}, answer)   the same, and {done, wrong}; what is not named stays as it is
//
// `settings` has for each key {value, default, kind} and what the kind has: number: min, max, step;
// choice: options. `set_back`: the keys that an update set back to their defaults. `wrong`: the key
// whose value the plugin does not take. The words for the person are in plugin.yaml.
namespace ivx {

inline bool isSettings(const ViewCall& call) { return call.operation == "settings" || call.operation == "settings_set"; }

namespace detail {
using namespace plugin;

template <class T> QVariantMap show(const T& v, const Number& k) {
    return {{"kind", "number"}, {"value", double(v)}, {"default", k.byDefault}, {"min", k.least}, {"max", k.most}, {"step", k.step}};
}
inline QVariantMap show(bool v, const Toggle& k) { return {{"kind", "toggle"}, {"value", v}, {"default", k.byDefault}}; }
template <class T> QVariantMap show(const T& v, const Choice& k) {
    QVariantMap out{{"kind", "choice"}};
    QVariantList options;
    for (size_t i = 0; i < k.count; ++i) {
        const auto name = QString::fromUtf8(k.options[i].name);
        options << name;
        if (k.options[i].number == int(v)) out["value"] = name;
        if (k.options[i].number == k.byDefault) out["default"] = name;
    }
    out["options"] = options;
    return out;
}
template <size_t N> QVariantMap show(const char (&v)[N], const Text& k) {
    return {{"kind", k.url ? "url" : "text"}, {"value", QString::fromUtf8(v)}, {"default", QString::fromUtf8(k.byDefault)}};
}

// False: the field cannot hold that. Whether the plugin takes it is the plugin's to say.
template <class T> bool take(T& v, const Number&, const QVariant& from) {
    bool good = false;
    const double d = from.toDouble(&good);
    if (!good || !(d >= double(std::numeric_limits<T>::lowest()) && d <= double(std::numeric_limits<T>::max()))) return false;
    if (std::is_integral_v<T> && d != std::floor(d)) return false;
    v = T(d);
    return true;
}
inline bool take(bool& v, const Toggle&, const QVariant& from) {
    v = from.toBool();
    return from.typeId() == QMetaType::Bool;
}
template <class T> bool take(T& v, const Choice& k, const QVariant& from) {
    for (size_t i = 0; i < k.count; ++i)
        if (from.toString() == QString::fromUtf8(k.options[i].name)) return v = T(k.options[i].number), true;
    return false;
}
template <size_t N> bool take(char (&v)[N], const Text&, const QVariant& from) {
    const auto text = from.toString().toUtf8();
    if (from.typeId() != QMetaType::QString || size_t(text.size()) >= N || text.contains('\0')) return false;
    std::copy_n(text.constData(), text.size() + 1, v);
    return true;
}

template <class Now> QVariantMap shown(const Now& m) {
    QVariantMap all;
    QVariantList back;
    SettingsOf<std::decay_t<decltype(m.settings)>>::each(m.settings, [&](const char* key, const auto& v, const auto& kind) {
        all[QString::fromUtf8(key)] = show(v, kind);
    });
    for (size_t i = 0; i < m.set_back_count; ++i) back << QString::fromUtf8(m.set_back[i]);
    return {{"settings", all}, {"set_back", back}};
}
}  // namespace detail

template <class Get, class Set, class Now, class Answer, class Ref>
std::optional<QVariantMap> settings(Ref& plugin, const ViewCall& call) {
    namespace rt = ::theia::runtime;
    const auto now = rt::call<Now>(plugin, Get{}, 0, 1000);
    if (now.tag != rt::CallTag::Reply) return std::nullopt;
    if (call.operation == "settings") return detail::shown(now.reply);

    Set m{};
    m.has_settings = true;
    m.settings = now.reply.settings;
    auto left = call.arguments;
    QString wrong;
    plugin::SettingsOf<std::decay_t<decltype(m.settings)>>::each(m.settings, [&](const char* name, auto& v, const auto& kind) {
        const auto key = QString::fromUtf8(name);
        if (left.contains(key) && !detail::take(v, kind, left.take(key)) && wrong.isEmpty()) wrong = key;
    });
    if (wrong.isEmpty() && !left.isEmpty()) wrong = left.firstKey();  // there is no such setting
    if (!wrong.isEmpty()) {
        auto out = detail::shown(now.reply);
        out["done"] = false;
        out["wrong"] = wrong;
        return out;
    }
    const auto r = rt::call<Answer>(plugin, m, 0, 2000);
    if (r.tag != rt::CallTag::Reply) return std::nullopt;
    auto out = detail::shown(r.reply.now);
    out["done"] = int(r.reply.reason) == 1;  // PLUGIN_OK
    out["wrong"] = QString::fromUtf8(r.reply.wrong);
    return out;
}

}  // namespace ivx
