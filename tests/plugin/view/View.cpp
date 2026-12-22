// A plugin's view library: its QML as resources, and who it is.
#include "Plugin.h"
#include <QObject>
#include <QtPlugin>

class View final : public QObject {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID VIEW_IID FILE "view.json")
};

#include "View.moc"
