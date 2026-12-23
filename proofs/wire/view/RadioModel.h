// What a view binds to: the plugin's state as the last message told it, on Qt's thread.
#pragma once
#include "system/ivxlayer/ivxlayer.pb.h"

#include <QObject>
#include <QString>

#include <deque>
#include <mutex>

namespace system_ivxlayer { class RadioView; }

struct Ask { enum What { Play, Next, Stop } what; QByteArray station; };

class RadioModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
public:
    static RadioModel* instance;
    system_ivxlayer::RadioView* node = nullptr;

    bool available() const { return m_linked; }
    QString state() const { return QString::fromUtf8(m_state.state); }
    QString name() const { return QString::fromUtf8(m_state.name); }

    void ask(Ask a);       // on Qt's thread; never waits
    bool next(Ask* a);     // on the node's thread

    // On Qt's thread, posted by the node in the order the messages came.
    void snapshot(const system_ivxlayer_RadioState& s);
    void event(const system_ivxlayer_RadioState& s);
    void answer(const system_ivxlayer_RadioAnswer& a);
    void unknown(const QString& why);  // no answer: nobody knows if it was done
    void lost();

    quint64 events = 0, taken = 0, old = 0, foreign = 0, gaps = 0, disorder = 0, last = 0;

Q_SIGNALS:
    void changed();
    void again();  // an event of a start not known: read the state

private:
    void take(const system_ivxlayer_RadioState& s, const char* from);
    system_ivxlayer_RadioState m_state{};
    bool m_linked = false;
    std::mutex m_mutex;
    std::deque<Ask> m_asks;
};
