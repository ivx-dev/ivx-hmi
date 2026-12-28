// SPDX-License-Identifier: Apache-2.0
// The agl_shell part is taken over from meta-ivx-emu's ivx-shell (main.cpp,
// Apache-2.0), which follows AGL's homescreen (apps/homescreen, Apache-2.0).
#include "AglShell.h"
#include "IvxLog.h"

#include <QByteArray>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QScreen>
#include <QString>
#include <QTimer>
#include <cstdio>

#ifdef IVX_AGL_SHELL
#include <QtGui/qpa/qplatformnativeinterface.h>
#include <cstring>
#include <wayland-client.h>

#include "agl-shell-client-protocol.h"

namespace {
struct State {
    agl_shell* shell = nullptr;
    wl_output* output = nullptr;
    bool waiting = true, bound = false;
    // The one component with a window of its own: where it floats, and whether that window is there.
    QByteArray component;
    QPoint at;
    bool window = false, armed = false;

    // The compositor forgets a floating window when it goes, and a hidden one goes: said again for the next.
    void floatNext() {
        if (!shell || !bound || component.isEmpty() || window || armed) return;
        if (agl_shell_get_version(shell) < AGL_SHELL_SET_APP_FLOAT_SINCE_VERSION) return;
        agl_shell_set_app_float(shell, component.constData(), at.x(), at.y());
        armed = true;
    }
    void move() {
        if (window && agl_shell_get_version(shell) >= AGL_SHELL_SET_APP_POSITION_SINCE_VERSION)
            agl_shell_set_app_position(shell, component.constData(), at.x(), at.y());
    }
};
State state;  // lives as long as the process: the listener holds it

void bound_ok(void* data, agl_shell*) {
    auto* s = static_cast<State*>(data);
    s->waiting = false;
    s->bound = true;
}
void bound_fail(void* data, agl_shell*) {
    auto* s = static_cast<State*>(data);
    s->waiting = false;
    s->bound = false;
}
void app_state(void* data, agl_shell* shell, const char* app_id, uint32_t state) {
    auto* s = static_cast<State*>(data);
    static const char* names[] = {"started", "terminated", "activated", "deactivated"};
    ivx::log::say(ivx::log::Info, "ivx-system-ui: %s %s\n", app_id, state < 4 ? names[state] : "?");
    if (s->component == app_id && (s->armed || s->window)) {  // floats over Home: never activated, that is for full windows
        if (state == AGL_SHELL_APP_STATE_STARTED) {
            s->window = true;
            s->armed = false;
            s->move();  // the region may have moved since it was armed
        } else if (state == AGL_SHELL_APP_STATE_TERMINATED) {
            s->window = false;
            s->floatNext();
        }
        return;
    }
    if (state == AGL_SHELL_APP_STATE_STARTED && s->output)
        agl_shell_activate_app(shell, app_id, s->output);
}
void app_on_output(void*, agl_shell*, const char*, const char*) {}
const agl_shell_listener listener = {bound_ok, bound_fail, app_state, app_on_output};

void global_add(void* data, wl_registry* reg, uint32_t name, const char* iface, uint32_t ver) {
    auto* s = static_cast<State*>(data);
    if (std::strcmp(iface, agl_shell_interface.name) == 0 && ver >= 3) {
        s->shell = static_cast<agl_shell*>(
            wl_registry_bind(reg, name, &agl_shell_interface, ver < 9 ? ver : 9));
        agl_shell_add_listener(s->shell, &listener, s);
    }
}
void global_remove(void*, wl_registry*, uint32_t) {}
const wl_registry_listener registry_listener = {global_add, global_remove};
}  // namespace
#endif

namespace ivx::ui {
AglShell::Result AglShell::attach(QQuickWindow* home, std::function<void()> ready) {
#ifdef IVX_AGL_SHELL
    if (!home || QGuiApplication::platformName() != "wayland") return NotOffered;
    auto* native = QGuiApplication::platformNativeInterface();
    auto* display = static_cast<wl_display*>(native->nativeResourceForIntegration("display"));
    if (!display) return NotOffered;
    wl_registry* reg = wl_display_get_registry(display);
    wl_registry_add_listener(reg, &registry_listener, &state);
    wl_display_roundtrip(display);
    wl_registry_destroy(reg);
    if (!state.shell) {
        ivx::log::say(ivx::log::Warn, "ivx-system-ui: agl_shell (v3+) not advertised, an ordinary window\n");
        return NotOffered;
    }
    while (state.waiting && wl_display_dispatch(display) != -1) {}
    if (!state.bound) {
        ivx::log::say(ivx::log::Warn, "ivx-system-ui: agl_shell held by another shell client\n");
        return Held;
    }
    QScreen* screen = home->screen() ? home->screen() : QGuiApplication::primaryScreen();
    state.output = static_cast<wl_output*>(native->nativeResourceForScreen("output", screen));
    // A car has no mouse: a pointer that the compositor knows (the emulator's, for a finger) has no arrow. It hides its own
    // only until the shell is started a second time. IVX_POINTER=1: a bench with a mouse sees its arrow.
    if (qEnvironmentVariable("IVX_POINTER") != "1") QGuiApplication::setOverrideCursor(Qt::BlankCursor);
    home->setFlags(home->flags() | Qt::FramelessWindowHint);
    home->show();
    auto* surface = static_cast<wl_surface*>(native->nativeResourceForWindow("surface", home));
    if (!state.output || !surface) {
        ivx::log::say(ivx::log::Warn, "ivx-system-ui: no output or surface for the background\n");
        return Held;
    }
    agl_shell_set_background(state.shell, surface, state.output);
    state.floatNext();
    ivx::log::say(ivx::log::Info, "ivx-system-ui: background on %s (%dx%d)\n", qPrintable(screen->name()),
                 screen->size().width(), screen->size().height());
    // ready after Qt has finished its own setup, as AGL's homescreen does
    QTimer::singleShot(500, home, [display, ready = std::move(ready)] {
        agl_shell_ready(state.shell);
        wl_display_flush(display);
        if (ready) ready();
    });
    return Attached;
#else
    (void)home;
    (void)ready;
    return NotOffered;
#endif
}

void AglShell::floating(const QString& appId, QPoint at) {
#ifdef IVX_AGL_SHELL
    const auto id = appId.toUtf8();
    if (id.isEmpty() || (id == state.component && at == state.at)) return;
    state.component = id;
    state.at = at;
    if (!state.shell || !state.bound) return;  // attach() says it
    state.floatNext();
    state.move();
    auto* native = QGuiApplication::platformNativeInterface();
    wl_display_flush(static_cast<wl_display*>(native->nativeResourceForIntegration("display")));
#else
    (void)appId;
    (void)at;
#endif
}
}  // namespace ivx::ui
