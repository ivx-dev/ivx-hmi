#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <optional>

namespace ivx {

// Asks ivx-plugind (market/README.md), which is root: a line there, a line back. None: this car has none, or it says nothing. An
// empty one: it had no answer in `ms`, and is at it; it goes on without us.
std::optional<QJsonObject> askMarket(const QJsonObject& request, int ms);

}  // namespace ivx
