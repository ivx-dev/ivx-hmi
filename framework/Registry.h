#pragma once

#include "Feature.h"
#include <QHash>
#include <QJsonObject>
#include <QPluginLoader>
#include <memory>

namespace ivx {

class Registry {
public:
    // The SITL host supplies a trusted build artifact and matching manifest.
    // Inspect metadata before instantiating any code. No plugin path scanning.
    Feature* load(const QString& path, const QJsonObject& expected) {
        const auto id = expected.value("id").toString();
        if (id.isEmpty() || loaders_.contains(id) || expected.value("hostApi").toInt() != 1 ||
            expected.value("profile") != "sitl")
            return nullptr;

        auto loader = std::make_shared<QPluginLoader>(path);
        const auto metadata = loader->metaData();
        if (metadata.value("IID") != IVX_FEATURE_IID ||
            metadata.value("MetaData").toObject() != expected)
            return nullptr;
        auto* feature = qobject_cast<Feature*>(loader->instance());
        if (!feature) {
            qWarning() << loader->errorString();
            return nullptr;
        }
        loaders_.insert(id, loader);
        return feature;
    }

private:
    QHash<QString, std::shared_ptr<QPluginLoader>> loaders_;
};

}  // namespace ivx
