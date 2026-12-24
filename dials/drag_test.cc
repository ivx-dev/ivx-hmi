// Ctrl and a drag of the mouse: what the two fingers do (Drag.hh).
#include "Drag.hh"

#include <cstdio>

using system_dials::Drag;

static int failed = 0;
#define CHECK(what) ((what) ? void() : (std::printf("FAIL line %d: %s\n", __LINE__, #what), void(++failed)))

int main() {
    {
        Drag d;
        CHECK(!d.taken() && d.report(300, 100, true).empty() && d.report(500, 100, true).empty());
        d.ctrl(true);
        CHECK(!d.taken());  // a drag that began as the mouse's stays the mouse's
        CHECK(d.report(600, 100, true).empty() && d.report(600, 100, false).empty());
        CHECK(d.taken());
    }
    {
        Drag d;
        d.ctrl(true);
        CHECK(d.taken() && d.report(200, 100, false).empty());
        CHECK(d.report(200, 100, true).empty() && d.report(205, 103, true).empty() && d.report(205, 103, false).empty());  // a click
        CHECK(d.report(200, 100, true).empty());
        auto f = d.report(230, 105, true);
        CHECK(f.size() == 2 && f[0].down && f[0].fingers[0] == std::pair(200, 100) && f[0].fingers[1] == std::pair(200, 210));
        CHECK(f.size() == 2 && f[1].down && f[1].fingers[0] == std::pair(230, 105) && f[1].fingers[1] == std::pair(230, 215));
        d.ctrl(false);
        CHECK(d.taken());  // Ctrl let go first: the fingers go on until the button is up
        f = d.report(400, 105, false);
        CHECK(f.size() == 2 && f[0].down && f[0].fingers[1] == std::pair(400, 215) && !f[1].down);
        CHECK(!d.taken() && !d.down());
    }
    {
        Drag d;
        d.ctrl(true);
        d.taken();
        d.report(1000, 390, true);
        const auto f = d.report(2000, 500, true);
        CHECK(f.size() == 2 && f[0].fingers[1] == std::pair(1000, 280));  // low on the screen the second is above
        CHECK(f.size() == 2 && f[1].fingers[0] == std::pair(1279, 399) && f[1].fingers[1] == std::pair(1279, 390));
        CHECK(d.lost().size() == 1 && !d.down() && d.lost().empty());
    }
    if (!failed) std::puts("PASS Ctrl and a drag are two fingers side by side, a click with Ctrl is nothing, and a plain drag is the mouse's");
    return failed;
}
