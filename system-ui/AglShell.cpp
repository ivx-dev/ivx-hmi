// SPDX-License-Identifier: Apache-2.0
// The agl_shell part is taken over from meta-ivx-emu's ivx-shell (main.cpp,
// Apache-2.0), which follows AGL's homescreen (apps/homescreen, Apache-2.0).
#include "AglShell.h"

#include <QGuiApplication>
#include <QQuickWindow>
#include <QScreen>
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
};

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
    std::fprintf(stderr, "ivx-system-ui: %s %s\n", app_id, state < 4 ? names[state] : "?");
    if (state == AGL_SHELL_APP_STATE_STARTED && s->output)
        agl_shell_activate_app(shell, app_id, s->output);
}
void app_on_output(void*, agl_shell*, const char*, const char*) {}
const agl_shell_listener listener = {bound_ok, bound_fail, app_state, app_on_output};

void global_add(void* data, wl_registry* reg, uint32_t name, const char* iface, uint32_t ver) {
    auto* s = static_cast<State*>(data);
    if (std::strcmp(iface, agl_shell_interface.name) == 0 && ver >= 3) {
        s->shell = static_cast<agl_shell*>(
            wl_registry_bind(reg, name, &agl_shell_interface, ver < 4 ? ver : 4));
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
    static State state;  // lives as long as the process: the listener holds it
    wl_registry* reg = wl_display_get_registry(display);
    wl_registry_add_listener(reg, &registry_listener, &state);
    wl_display_roundtrip(display);
    wl_registry_destroy(reg);
    if (!state.shell) {
        std::fprintf(stderr, "ivx-system-ui: agl_shell (v3+) not advertised, an ordinary window\n");
        return NotOffered;
    }
    while (state.waiting && wl_display_dispatch(display) != -1) {}
    if (!state.bound) {
        std::fprintf(stderr, "ivx-system-ui: agl_shell held by another shell client\n");
        return Held;
    }
    QScreen* screen = home->screen() ? home->screen() : QGuiApplication::primaryScreen();
    state.output = static_cast<wl_output*>(native->nativeResourceForScreen("output", screen));
    home->setFlags(home->flags() | Qt::FramelessWindowHint);
    home->show();
    auto* surface = static_cast<wl_surface*>(native->nativeResourceForWindow("surface", home));
    if (!state.output || !surface) {
        std::fprintf(stderr, "ivx-system-ui: no output or surface for the background\n");
        return Held;
    }
    agl_shell_set_background(state.shell, surface, state.output);
    std::fprintf(stderr, "ivx-system-ui: background on %s (%dx%d)\n", qPrintable(screen->name()),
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
}  // namespace ivx::ui
