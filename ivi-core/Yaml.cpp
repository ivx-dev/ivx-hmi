#include "Yaml.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <yaml.h>

namespace ivx {
namespace {

struct Reader {
    yaml_parser_t parser;
    yaml_event_t event{};
    bool held = false;
    QString error;

    explicit Reader(const QByteArray& text) {
        yaml_parser_initialize(&parser);
        yaml_parser_set_input_string(&parser, reinterpret_cast<const unsigned char*>(text.constData()),
                                     size_t(text.size()));
    }
    ~Reader() {
        if (held) yaml_event_delete(&event);
        yaml_parser_delete(&parser);
    }

    bool fail(const QString& reason, size_t line) {
        if (error.isEmpty()) error = QString("line %1: %2").arg(line + 1).arg(reason);
        return false;
    }
    bool fail(const QString& reason) { return fail(reason, event.start_mark.line); }

    bool next() {
        if (held) yaml_event_delete(&event);
        held = yaml_parser_parse(&parser, &event);
        if (!held) return fail(QString::fromUtf8(parser.problem ? parser.problem : "not YAML"), parser.problem_mark.line);
        if (event.type == YAML_ALIAS_EVENT) return fail("an alias is not allowed");
        const yaml_char_t *anchor = nullptr, *tag = nullptr;
        if (event.type == YAML_SCALAR_EVENT) anchor = event.data.scalar.anchor, tag = event.data.scalar.tag;
        if (event.type == YAML_SEQUENCE_START_EVENT) anchor = event.data.sequence_start.anchor, tag = event.data.sequence_start.tag;
        if (event.type == YAML_MAPPING_START_EVENT) anchor = event.data.mapping_start.anchor, tag = event.data.mapping_start.tag;
        if (anchor) return fail("an anchor is not allowed");
        if (tag) return fail("a tag is not allowed");
        return true;
    }

    QString text() const {
        return QString::fromUtf8(reinterpret_cast<const char*>(event.data.scalar.value), qsizetype(event.data.scalar.length));
    }

    QJsonValue scalar() const {
        const auto s = text();
        if (event.data.scalar.style != YAML_PLAIN_SCALAR_STYLE) return s;
        if (s.isEmpty() || s == "~" || s == "null" || s == "Null" || s == "NULL") return QJsonValue::Null;
        if (s == "true" || s == "True" || s == "TRUE") return true;
        if (s == "false" || s == "False" || s == "FALSE") return false;
        static const QRegularExpression integer("\\A[-+]?[0-9]+\\z");
        static const QRegularExpression real("\\A[-+]?(\\.[0-9]+|[0-9]+(\\.[0-9]*)?)([eE][-+]?[0-9]+)?\\z");
        bool ok = false;
        if (integer.match(s).hasMatch())
            if (const auto n = s.toLongLong(&ok); ok) return n;
        if (real.match(s).hasMatch())
            if (const auto n = s.toDouble(&ok); ok) return n;
        return s;
    }

    // The value whose first event is the current one.
    bool value(QJsonValue& out, int depth) {
        if (depth > 32) return fail("nested too deeply");
        if (event.type == YAML_SCALAR_EVENT) {
            out = scalar();
            return true;
        }
        if (event.type == YAML_SEQUENCE_START_EVENT) {
            QJsonArray list;
            while (next()) {
                if (event.type == YAML_SEQUENCE_END_EVENT) {
                    out = list;
                    return true;
                }
                QJsonValue item;
                if (!value(item, depth + 1)) return false;
                list.append(item);
            }
            return false;
        }
        if (event.type != YAML_MAPPING_START_EVENT) return fail("a value is missing");
        QJsonObject map;
        while (next()) {
            if (event.type == YAML_MAPPING_END_EVENT) {
                out = map;
                return true;
            }
            if (event.type != YAML_SCALAR_EVENT) return fail("a key must be text");
            const auto key = text();
            if (map.contains(key)) return fail("duplicate key " + key);
            QJsonValue item;
            if (!next() || !value(item, depth + 1)) return false;
            map.insert(key, item);
        }
        return false;
    }

    bool document(QJsonValue& out) {
        if (!next() || !next()) return false;  // stream start, document start
        if (event.type != YAML_DOCUMENT_START_EVENT) return fail("empty");
        if (!next() || !value(out, 1) || !next() || !next()) return false;
        return event.type == YAML_STREAM_END_EVENT || fail("a second document");
    }
};

}  // namespace

std::optional<QJsonValue> parseYaml(const QByteArray& text, QString* error) {
    QJsonValue out;
    if (text.size() > 65536) {
        *error = "larger than 64 KiB";
        return {};
    }
    Reader reader(text);
    if (reader.document(out)) return out;
    *error = reader.error;
    return {};
}

}  // namespace ivx
