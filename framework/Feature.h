#pragma once

#include <QObject>
#include <QUrl>

namespace ivx {

// Private to a matched host/plugin build. The host owns the model and surface.
class Feature {
public:
    virtual ~Feature() = default;
    virtual QUrl panel() const = 0;
};

}  // namespace ivx

#define IVX_FEATURE_IID "org.ivx.hmi.Feature/1.0"
Q_DECLARE_INTERFACE(ivx::Feature, IVX_FEATURE_IID)
