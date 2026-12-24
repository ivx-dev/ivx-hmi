#pragma once

#include <QString>
#include <QVariantMap>
#include <QtGlobal>
#include <functional>

// Between IVI Core and the view node of a plugin, which Core loads as a library. All
// that crosses is data of Qt's own types, copied: nothing of the library may stay
// with Core after the unload. So no QStringLiteral in what is handed over: its text
// would be in the library.
namespace ivx {

// What a person did in the view.
struct ViewCall {
    quint64 id = 0;
    QString operation;
    QVariantMap arguments;
};

// Core's side. The library calls it on the node's thread; nothing here waits.
class ViewLink {
public:
    virtual ~ViewLink() = default;

    // The plugin's node answers, or it does not.
    virtual void reached(bool yes) = 0;
    // A whole state of it, asked for (`read`) or told as an event. Core puts them in
    // order, and shows none of a start that has not attached.
    virtual void told(const QString& start, quint64 revision, const QVariantMap& state, bool read) = 0;
    // `came` false: nobody knows whether it was done.
    virtual void answered(quint64 call, bool came, const QVariantMap& answer) = 0;
    // What it tells beside its state, for a panel that is a page: an event by its name, with its data as text.
    virtual void said(const QString& name, const QString& data) = 0;
    // The next call to make; false: there is none.
    virtual bool next(ViewCall* call) = 0;

    // Set by the library while its node lives: there are calls. For Core, on the
    // thread that loads and unloads.
    std::function<void()> wake;
};

}  // namespace ivx

// Whose view this is, and what it was built for. Core compares it before the library
// is loaded; the number is this interface's.
#define IVX_VIEW_NODE(plugin) plugin " org.ivx.hmi.View/2 Qt " QT_VERSION_STR
