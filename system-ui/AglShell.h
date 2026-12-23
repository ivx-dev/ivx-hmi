// The System UI as agl-compositor's shell client (agl_shell, IVX-HMI on AGL):
// Home's window is the output's background, the compositor is told when the
// shell is ready, an application is activated by its app id when it starts
// (agl-compositor runs with activate-by-default off: the shell decides), and the
// persona component's window floats where its region is.
//
// Built only when agl-compositor's protocol files are found (IVX_AGL_SHELL).
// Without them, or at run time without agl_shell (a desktop session, the host
// tests), Home is an ordinary window. When another client holds the role the
// System UI cannot go on: agl-compositor (05cf370) then refuses the next
// application's connection, so attach() says Held and main() exits.
#pragma once
#include <QPoint>
#include <functional>

class QQuickWindow;
class QString;

namespace ivx::ui {
struct AglShell {
    enum Result { Attached, NotOffered, Held };
    // Binds agl_shell (v3 or later) on the window's Wayland display, makes the
    // window the background of its output and, once Qt has finished its own
    // setup, sends ready and calls `ready`. NotOffered: no agl_shell (or not
    // built with it). Held: another client has the role, or the background
    // could not be set. The reason goes to stderr.
    static Result attach(QQuickWindow* home, std::function<void()> ready);
    // The window of this app id floats over Home with its corner there, and is not
    // activated as an application is (agl_shell v6; moved while it is shown: v9).
    // Said before attach() or later, as often as the place changes. A Wayland window
    // that hides is gone for the compositor: it is asked again for each new one.
    static void floating(const QString& appId, QPoint at);
};
}  // namespace ivx::ui
