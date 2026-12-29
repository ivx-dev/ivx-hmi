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

    enum class Outcome { Done, NoSuchApp, OnlyParked, NotSeen, NothingThere, AtItsLargest, Stays };
    struct Wish {
        // Fold, Larger, Smaller: of what is at the left. Attend: no word of hers, but what follows a deed of hers that was taken.
        enum What { Show, Fold, Larger, Smaller, Attend } what = Show;
        QString app = {};
        // Of Attend: the node of the plugin's menu (empty: its page as it stands), the tool, and how long ago the person said it.
        QString view = {}, cause = {};
        quint32 spokenMs = 0;
    };
    using Answer = std::function<void(Outcome, const Screen& after)>;  // called once, on the Qt thread
};

}  // namespace ivx
