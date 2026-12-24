#pragma once

#include <QString>

#include <functional>
#include <vector>

namespace ivx {

// What stands on the screen, for Nina, and what she asks of it (plugins/screen). The shell fills it in and answers
// (system-ui/ScreenByWord.h); the node that she speaks to is in node/.
struct Screen {
    enum class Place { Nowhere, Left, LeftLarge, LeftFolded, Middle };
    struct App {
        QString id, name;
        Place place = Place::Nowhere;
        bool operator==(const App& o) const { return id == o.id && name == o.name && place == o.place; }
    };
    bool home = true;
    std::vector<App> apps;
    bool operator==(const Screen& o) const { return home == o.home && apps == o.apps; }

    enum class Outcome { Done, NoSuchApp, OnlyParked, NotSeen, NothingThere, AtItsLargest };
    struct Wish {
        enum What { Show, Fold, Larger, Smaller } what = Show;  // all but the first: of what is at the left
        QString app = {};
    };
    using Answer = std::function<void(Outcome, const Screen& after)>;  // called once, on the Qt thread
};

}  // namespace ivx
