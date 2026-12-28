#pragma once

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringList>
#include <algorithm>
#include <climits>

// As much of JSON Schema 2020-12 as protocol/plugin.schema.json uses. unknown() names the words that it does not know.
class Schema {
public:
    explicit Schema(const QJsonObject& root) : root_(root) {}

    QStringList unknown() const {
        QStringList out;
        look(root_, out);
        return out;
    }
    // Empty: the value is valid. Else where, and the rule.
    QString problem(const QJsonValue& value) const { return check(root_, value, "."); }

private:
    static inline const QStringList Notes{"$schema", "$id", "$comment", "title", "description", "default", "deprecated"},
        One{"additionalProperties", "propertyNames", "items", "contains", "not", "if", "then", "else"}, Some{"allOf", "anyOf"},
        Named{"$defs", "properties", "dependentSchemas"},
        Plain{"$ref", "type", "const", "enum", "pattern", "maxLength", "minimum", "maximum", "required", "dependentRequired", "minProperties",
              "maxProperties", "minItems", "maxItems", "uniqueItems", "minContains", "maxContains"};
    const QJsonObject root_;

    static void look(const QJsonValue& schema, QStringList& out) {
        if (schema.isBool()) return;
        if (!schema.isObject()) out << "a schema that is none";
        const auto s = schema.toObject();
        for (const auto& key : s.keys()) {
            if (One.contains(key)) look(s[key], out);
            else if (Some.contains(key)) for (const auto& one : s[key].toArray()) look(one, out);
            else if (Named.contains(key)) for (const auto& one : s[key].toObject()) look(one, out);
            else if (!Plain.contains(key) && !Notes.contains(key)) out << key;
            // ^ and $ stand at the text's ends, and PCRE's $ also before a last new line: so both or neither, and said here.
            if (key == "pattern" && s[key].toString().endsWith('$') && !s[key].toString().startsWith('^')) out << "a pattern with $ alone";
        }
    }
    static bool is(const QString& type, const QJsonValue& v) {
        return type == "object" ? v.isObject() : type == "array" ? v.isArray() : type == "string" ? v.isString() : type == "boolean" ? v.isBool()
             : type == "integer" && v.isDouble() && v.toDouble() == double(v.toInteger());
    }
    static bool matches(QString pattern, const QString& text) {
        if (pattern.endsWith('$')) pattern = pattern.chopped(1) + "\\z";
        return QRegularExpression(pattern).match(text).hasMatch();
    }
    bool valid(const QJsonValue& schema, const QJsonValue& v) const { return check(schema, v, {}).isEmpty(); }

    QString check(const QJsonValue& schema, const QJsonValue& v, const QString& at) const {
        if (schema.isBool()) return schema.toBool() ? QString() : at + " is not allowed";
        const auto s = schema.toObject();
        const auto has = [&](const char* key) { return s.contains(QLatin1String(key)); };
        QString why;
        const auto in = [&](const QJsonValue& other, const QJsonValue& value, const QString& where) { return !(why = check(other, value, where)).isEmpty(); };
        if (has("$ref") && in(root_["$defs"][s["$ref"].toString().section('/', -1)], v, at)) return why;
        if (has("type") && !is(s["type"].toString(), v)) return at + " is no " + s["type"].toString();
        if (has("const") && v != s["const"]) return at + " is not the one value";
        if (has("enum") && !s["enum"].toArray().contains(v)) return at + " is not one of the values";
        if (v.isString()) {
            if (has("pattern") && !matches(s["pattern"].toString(), v.toString())) return at + " does not match " + s["pattern"].toString();
            if (has("maxLength") && v.toString().toUcs4().size() > s["maxLength"].toInt()) return at + " is too long";
        }
        if (v.isDouble()) {
            if (has("minimum") && v.toDouble() < s["minimum"].toDouble()) return at + " is too small";
            if (has("maximum") && v.toDouble() > s["maximum"].toDouble()) return at + " is too large";
        }
        if (v.isObject()) {
            const auto map = v.toObject();
            const auto needs = [&](const QJsonValue& names) {
                for (const auto& name : names.toArray()) if (!map.contains(name.toString())) return !(why = at + " has no " + name.toString()).isEmpty();
                return false;
            };
            if (needs(s["required"])) return why;
            if (has("minProperties") && map.size() < s["minProperties"].toInt()) return at + " has too few keys";
            if (has("maxProperties") && map.size() > s["maxProperties"].toInt()) return at + " has too many keys";
            const auto known = s["properties"].toObject(), required = s["dependentRequired"].toObject(), more = s["dependentSchemas"].toObject();
            for (const auto& key : map.keys()) {
                if (has("propertyNames") && in(s["propertyNames"], key, at + " key " + key)) return why;
                if (known.contains(key) ? in(known[key], map[key], at + key + ".") : has("additionalProperties") && in(s["additionalProperties"], map[key], at + key + ".")) return why;
                if (needs(required[key]) || (more.contains(key) && in(more[key], v, at))) return why;
            }
        }
        if (v.isArray()) {
            const auto list = v.toArray();
            if (list.size() < s["minItems"].toInt() || list.size() > s["maxItems"].toInt(INT_MAX)) return at + " has too few or too many items";
            int held = 0;
            for (qsizetype i = 0; i < list.size(); ++i) {
                if (has("items") && in(s["items"], list[i], at + "[]")) return why;
                if (s["uniqueItems"].toBool()) for (qsizetype j = 0; j < i; ++j) if (list[i] == list[j]) return at + " has one twice";
                held += has("contains") && valid(s["contains"], list[i]);
            }
            if (has("contains") && (held < s["minContains"].toInt(1) || held > s["maxContains"].toInt(INT_MAX))) return at + " contains too few or too many";
        }
        for (const auto& one : s["allOf"].toArray()) if (in(one, v, at)) return why;
        if (const auto any = s["anyOf"].toArray(); !any.isEmpty() && std::none_of(any.begin(), any.end(), [&](const QJsonValue& one) { return valid(one, v); })) return at + " fits none of anyOf";
        if (has("not") && valid(s["not"], v)) return at + " fits what it must not";
        if (has("if"))
            if (const auto* next = valid(s["if"], v) ? "then" : "else"; has(next) && in(s[QLatin1String(next)], v, at)) return why;
        return {};
    }
};
