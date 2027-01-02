// IVX System UI, host SITL:
//   ivx-system-ui [--sitl] [--persona component.json] [--plugins DIR] [--installed DIR]
//                 [--platform FILE] [--services DIR] [--off FILE] [--rules experience.rules] [--kept FILE]
//                 (<app.so> <backend> <manifest.json>)...
// --sitl feeds each radio-provider feature a fixed sample (a labelled provider fixture).
// Plugins (IVX-HMI 19) are read from the image's directory and, where the image's
// platform.yaml allows installing, from the installed ones. The options move these
// and the platform's table, and the list of the plugins switched off.
#include "AglShell.h"
#include "IvxLog.h"
#include "Fonts.h"
#include "Shell.h"
#include <QGuiApplication>
#include <QStandardPaths>
#include <QSurfaceFormat>
#include <QTimer>
#include <QtQml/qqmlextensionplugin.h>
#include <cstdio>

Q_IMPORT_QML_PLUGIN(IVX_SystemUIPlugin)

int main(int argc, char** argv) {
    // Its log through Theia's logger, Qt's and QML's messages with it (log/IvxLog.h; the owner, 28 December 2026)
    ivx::log::start("system_ui");
    // Eight bits a colour: without this Qt takes the first that EGL offers, on a virtual or
    // embedded GPU 5-6-5, and the dark tiles turn green.
    QSurfaceFormat format;
    format.setRedBufferSize(8);
    format.setGreenBufferSize(8);
    format.setBlueBufferSize(8);
    QSurfaceFormat::setDefaultFormat(format);
#ifdef IVX_WEB_PAGES
    ivx::prepareWebPages();
#endif
    QGuiApplication app(argc, argv);
    if (!ivx::ui::useFamily()) ivx::log::say(ivx::log::Warn, "ivx-system-ui: %s is not installed: another font is used\n", ivx::ui::Family);
    auto args = app.arguments().mid(1);
    const bool sitl = args.removeAll("--sitl") > 0;
    QString personaManifest;
    if (const int at = args.indexOf("--persona"); at >= 0 && at + 1 < args.size()) {
        personaManifest = args[at + 1];
        args.remove(at, 2);
    }
    auto directory = [&](const char* option, const QString& standard) {
        const int at = args.indexOf(option);
        if (at < 0 || at + 1 >= args.size()) return standard;
        const auto value = args[at + 1];
        args.remove(at, 2);
        return value;
    };
    const auto plugins = directory("--plugins", ivx::ImagePlugins);
    const auto installed = directory("--installed", ivx::InstalledPlugins);
    const auto device = ivx::readDevice(directory("--platform", ivx::DeviceFile));
    const auto services = directory("--services", "/etc/ivx/services.d");
    const auto off = directory("--off", ivx::SwitchedOff);
    const auto rules = directory("--rules", "/usr/share/ivx/experience.rules");  // the left pane's, where this build has their engine
    const auto faces = directory("--her-faces", "/usr/share/nina/www/personas");  // of Nina's own view (nina-qt), for her picture in the settings
    // What the person set on the screen and finds again after a start: of itself only on the image (its environment file).
    const auto kept = directory("--kept", qEnvironmentVariable("IVX_REQUIRE_AGL_SHELL") == "1"
        ? QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/ivx/system-ui.json" : QString());
    if (args.size() % 3) {
        std::fprintf(stderr, "usage: ivx-system-ui [--sitl] [--persona component.json] [--plugins DIR] [--installed DIR] [--platform FILE] [--services DIR] [--off FILE] [--rules FILE] [--her-faces DIR] [--kept FILE] (<app.so> <backend> <manifest.json>)...\n");
        return 2;
    }
    if (!device.problem.isEmpty())
        ivx::log::say(ivx::log::Warn, "platform: %s: only the image's plugins are read\n", qPrintable(device.problem));
    ivx::ui::Shell shell;
    shell.core.herFaces = faces;
    for (int i = 0; i < args.size(); i += 3)
        if (!shell.discover(args[i], args[i + 1], args[i + 2]))
            ivx::log::say(ivx::log::Warn, "refused feature %s\n", qPrintable(args[i + 2]));
    // A plugin that plays gets its focus from ivx-audiod; without it there is none to offer.
    QStringList facilities{"ivx-view/1"};
#ifdef IVX_PLUGIN_NODES
    shell.core.useNodes(ivx::makePluginNodes());
    shell.dialScreens.use(ivx::makeDialLink());
    facilities << "ivx-view/2";
#endif
#ifdef IVX_WEB_PAGES
    shell.core.useWeb(ivx::makeWebPages());
    facilities << ivx::WebView;
#endif
    if (qEnvironmentVariable("IVX_AUDIO_BACKEND") == "service") facilities << "audio-focus/1";
    const auto platform = [&] {
        auto now = ivx::readPlatform(services, facilities);
        now.off = ivx::readSwitchedOff(off);
        return now;
    };
    for (const auto& refused : platform().refused)
        ivx::log::say(ivx::log::Warn, "platform table: not used: %s\n", qPrintable(refused));
    for (const auto& found : shell.core.discoverPlugins(ivx::pluginRoots(plugins, installed, device), platform))
        if (found.outcome != ivx::PluginRead::Loaded)
            ivx::log::say(ivx::log::Warn, "plugin %s %s: %s\n", qPrintable(found.name),
                         found.outcome == ivx::PluginRead::Skipped ? "skipped" : "refused", qPrintable(found.reason));
    if (!personaManifest.isEmpty()) {
        QString error;
        if (!shell.usePersona(personaManifest, &error))  // degraded, not the shell-only mode
            ivx::log::say(ivx::log::Warn, "persona component invalid, running without it: %s\n", qPrintable(error));
    }
#ifdef IVX_WEB_PAGES
    // the pages collect their memory only while she neither speaks nor hears (WebPages.h, bugs.md #16)
    QObject::connect(&shell.persona, &ivx::ui::PersonaComponent::changed, &shell.persona, [&shell] {
        const auto mood = shell.persona.mood();
        ivx::pagesHearHer(mood == "speaking" || mood == "hearing");
    });
#endif
#ifdef IVX_PANE_RULES
    shell.usePane(rules);  // it says why not
#endif
    if (!shell.load()) return 1;
    if (!kept.isEmpty()) shell.host.keep(kept);
    // One line on stdout when Home is on the screen: its first frame drawn and,
    // under agl-compositor, the compositor told the shell is ready (the rig and
    // the unit read it). Without agl_shell Home is an ordinary window.
    bool framed = false, ready = false, said = false;
    auto shown = [&] {
        if (!framed || !ready || said) return;
        said = true;
        std::printf("ivx-system-ui: home shown\n");
        std::fflush(stdout);
    };
    QObject::connect(shell.window, &QQuickWindow::frameSwapped, shell.window, [&] {
        framed = true;
        shown();
    });
    // Her window is placed by the compositor, not by her: before it is asked for, and when it moves.
    auto placed = [&] {
        if (const auto region = shell.persona.region(); !region.isEmpty())
            ivx::ui::AglShell::floating(shell.persona.appId(), region.topLeft());
    };
    QObject::connect(&shell.persona, &ivx::ui::PersonaComponent::changed, shell.window, placed);
    // Another shell client has the role: exit 3, always (AglShell.h says why).
    // No agl_shell at all: an ordinary window, unless IVX_REQUIRE_AGL_SHELL=1
    // (the image's environment file), where it is also exit 3.
    switch (ivx::ui::AglShell::attach(shell.window, [&] { ready = true; shown(); })) {
    case ivx::ui::AglShell::Attached:
        placed();  // Home is shown now, so the region has its place; she is not ready before the event loop runs
        break;
    case ivx::ui::AglShell::Held:
        ivx::log::say(ivx::log::Warn, "ivx-system-ui: not agl-compositor's shell client: exit 3\n");
        return 3;
    case ivx::ui::AglShell::NotOffered:
        if (qEnvironmentVariable("IVX_REQUIRE_AGL_SHELL") == "1") {
            ivx::log::say(ivx::log::Warn, "ivx-system-ui: IVX_REQUIRE_AGL_SHELL=1 and no agl_shell: exit 3\n");
            return 3;
        }
        ready = true;
        break;
    }
#ifdef IVX_FEATURE_RADIO
    QTimer fixture;
    uint64_t sequence = 0;
    if (sitl) {
        QObject::connect(&fixture, &QTimer::timeout, [&] {
            ++sequence;
            int n = 0;
            for (const auto& id : shell.radios.keys())
                shell.inject(id, sequence, 100900000 + 600000 * n++);
        });
        fixture.start(1000);
    }
#else
    if (sitl) ivx::log::say(ivx::log::Warn, "--sitl: this build has no radio feature\n");
#endif
    return app.exec();
}
