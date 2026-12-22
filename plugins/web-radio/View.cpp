// The library of the web radio's view: its QML as resources, and whose it is.
#include "Plugin.h"
#include <QObject>
#include <QtPlugin>

class View final : public QObject {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID IVX_VIEW_IID FILE "view.json")
};

#include "View.moc"
