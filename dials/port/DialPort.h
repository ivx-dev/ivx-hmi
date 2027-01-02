#pragma once

#include "Dial.h"

#include <QString>

#include <functional>
#include <memory>

// The System UI's end of the dials (ivx manifests/dials.art): the node DialPort in its process, without Theia in this header. It is no part
// of IVI Core, which is layout only (INV-2).
namespace ivx {

// What the screen of a dial shows, as a person reads it.
struct DialFace {
    QString title, value, unit;
    bool turns = false;   // a turn does something now
    bool ranged = false;  // the next three are said, in hundredths: for an arc
    int at = 0, least = 0, most = 0;
    friend bool operator==(const DialFace& a, const DialFace& b) {
        return a.title == b.title && a.value == b.value && a.unit == b.unit && a.turns == b.turns && a.ranged == b.ranged && a.at == b.at && a.least == b.least && a.most == b.most;
    }
};
struct DialFaces {
    DialFace left, right;
    bool day = false, asleep = false;
    friend bool operator==(const DialFaces& a, const DialFaces& b) { return a.left == b.left && a.right == b.right && a.day == b.day && a.asleep == b.asleep; }
};

// Which of the two are there, and what a person is to be asked or told of them, as who reads them says.
struct DialsThere {
    enum class Ask { Nothing, OtherDial, PressLeft, OneName };
    bool left = false, right = false;
    Ask ask = Ask::Nothing;
    friend bool operator==(const DialsThere& a, const DialsThere& b) { return a.left == b.left && a.right == b.right && a.ask == b.ask; }
};

class DialLink {
public:
    virtual ~DialLink() = default;
    // Both on the node's thread, set before start(). A move, with when it was made in ms of CLOCK_BOOTTIME; and who is there, once a second
    // while somebody reads dials that have screens.
    std::function<void(Dial, qint64 made)> moved;
    std::function<void(const DialsThere&)> there;
    virtual bool start() = 0;                    // false: no address, or another System UI has it. The dials do nothing then.
    virtual void show(const DialFaces& now) = 0;  // from any thread; said at each change, and to who has just started, and never waits
};

std::unique_ptr<DialLink> makeDialLink();

}  // namespace ivx
