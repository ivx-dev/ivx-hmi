#pragma once

#include <QByteArray>
#include <QJsonValue>
#include <QString>
#include <optional>

namespace ivx {

// One YAML document as JSON, strictly: at most 64 KiB and 32 levels; duplicate
// keys, anchors, aliases, tags and a second document are refused, with the line.
// Plain scalars follow YAML 1.2's core schema (yes, no, on and off are text).
std::optional<QJsonValue> parseYaml(const QByteArray& text, QString* error);

}  // namespace ivx
