// ivx-plugin: installs plugins on a development image (IVX-HMI §19.1; README.md).
#include "Store.h"
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QRegularExpression>
#include <cstdio>
#include <optional>
#include <sys/stat.h>

using namespace ivx;

namespace {

void line(const char* what, const QString& name, const QString& rest) {
    std::printf("%-10s %s%s\n", what, qPrintable(name), rest.isEmpty() ? "" : qPrintable(" " + rest));
}

QString versionOf(const Store& store, const QString& name) {
    try {
        return store.record(name).version;
    } catch (const Refused& refused) {
        return QString("(%1)").arg(refused.what());
    }
}

}  // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    ::umask(022);
    const Places standard;
    QCommandLineParser options;
    options.setApplicationDescription("Plugins on a development image.\n\n"
        "  list                    the image's, the installed and the listed ones\n"
        "  install NAME[@VERSION]  with what it brings\n"
        "  remove NAME             the plugin, its settings and what else it kept\n"
        "  verify                  the installed files against their record\n"
        "  check TREE              the plugins of an image that is being built");
    options.addHelpOption();
    options.addOptions({{"commit", "Another commit of the image's listing (40 hex digits).", "commit"},
                        {"base", "The listing's folder at another address, instead of a commit.", "url"},
                        {"platform", "What the image says of itself.", "file", standard.platform},
                        {"image", "The image's plugins.", "dir", standard.image},
                        {"installed", "The installed plugins.", "dir", standard.installed},
                        {"services", "The platform's table.", "dir", standard.services},
                        {"state", "What the plugins keep.", "dir", standard.state}});
    options.addPositionalArgument("command", "list, install, remove, verify or check.");
    options.process(app);
    const auto words = options.positionalArguments();
    const auto command = words.value(0);
    const bool named = command == "install" || command == "remove" || command == "check";
    if ((!named && command != "list" && command != "verify") || words.size() != (named ? 2 : 1)) {
        std::fputs(qPrintable(options.helpText()), stderr);
        return 2;
    }

    try {
        if (command == "check") {
            const auto wrong = Store::check(words[1], [](const QString& name, const QString& lacks) {
                line(lacks.isEmpty() ? "read" : "not here", name, lacks);
            });
            for (const auto& what : wrong) std::fprintf(stderr, "wrong: %s\n", qPrintable(what));
            return wrong.isEmpty() ? 0 : 1;
        }
        Store store({options.value("platform"), options.value("image"), options.value("installed"), options.value("services"), options.value("state")});
        const auto& device = store.device();
        QString from;
        const auto listing = [&] {
            const auto commit = options.isSet("commit") ? options.value("commit") : device.commit;
            if (options.isSet("base")) from = options.value("base").remove(QRegularExpression("/+\\z"));
            else if (device.repo.isEmpty()) throw Refused("this image names no listing");
            else if (!QRegularExpression("\\A[0-9a-f]{40}\\z").match(commit).hasMatch())
                throw Refused("a commit is 40 hex digits; a branch is not accepted");
            else from = "https://raw.githubusercontent.com/" + device.repo + "/" + commit;
            return Listing(QUrl(from));
        };
        if (command == "install") {
            if (!device.install)  // before anything is fetched
                throw Refused("nothing is installed on this image: " +
                              (device.problem.isEmpty() ? QString("its platform.yaml does not allow it") : device.problem));
            const auto name = words[1].section('@', 0, 0), version = words[1].section('@', 1);
            for (const auto& done : store.install(listing(), name, version, from)) line("installed", done, {});
            std::puts("Restart the audio service, the plugin's host, the System UI and, for a persona, Nina to use it.");
        } else if (command == "remove") {
            store.remove(words[1]);
            line("removed", words[1], "(its data stays)");
            std::puts("Restart the System UI and the audio service, and stop the plugin's host.");
        } else if (command == "verify") {
            bool right = true;
            for (const auto& name : store.installed()) {
                const auto wrong = store.verify(name);
                right = right && wrong.isEmpty();
                line(wrong.isEmpty() ? "right" : "wrong", name, wrong.join("; "));
            }
            return right ? 0 : 1;
        } else {
            for (const auto& name : store.carried()) line("image", name, {});
            for (const auto& name : store.installed())
                line("installed", name, versionOf(store, name) + (store.carried().contains(name) ? " (not used: the image has this name)" : ""));
            if (!device.install) std::puts("Nothing can be installed on this image.");
            const auto listed = listing();
            for (const auto& name : listed.names()) {
                try {
                    const auto plugin = listed.find(name);
                    if (store.carried().contains(name)) continue;
                    const auto why = store.unfit(plugin);
                    line(why.isEmpty() ? "listed" : "not here", name, plugin.version + (why.isEmpty() ? "" : ": " + why));
                } catch (const Refused& refused) {
                    line("not here", name, refused.what());
                }
            }
        }
        return 0;
    } catch (const Refused& refused) {
        std::fflush(stdout);
        std::fprintf(stderr, "refused: %s\n", refused.what());
        return 1;
    }
}
