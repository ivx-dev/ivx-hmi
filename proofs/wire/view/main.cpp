// A small Qt program with the generated node in it: Qt keeps its event loop, the node its thread. The order of the
// start is the one of Artheia's main.example.cc: wire the mux, pump it, then start the node.
#include "RadioModel.h"
#include "lib/RadioView.hh"
#include "trace.h"

#include "HeartbeatPublisher.hh"
#include "Logger.hh"
#include "MachineInstance.hh"
#include "ParamsConfig.hh"
#include "TimerService.hh"
#include "TipcMux.hh"

#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QTimer>

#include <csignal>

int main(int argc, char** argv) {
    ::theia::runtime::set_node_tipc_arg(argc, argv);
    ::theia::runtime::init_config("system_ui");
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    std::signal(SIGTERM, [](int) { QCoreApplication::exit(0); });

    RadioModel model;
    RadioModel::instance = &model;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("radio", &model);
    QQmlComponent component(&engine);
    component.setData("import QtQml\nQtObject { property string shown: radio.available ? radio.state + ' ' + radio.name : 'not there' }", QUrl());
    std::unique_ptr<QObject> view(component.create());
    if (!view) qFatal("%s", qPrintable(component.errorString()));

    ::theia::runtime::TimerService timers;
    ::theia::runtime::set_process_timers(&timers);
    ::theia::runtime::TipcMux mux;
    ::theia::runtime::set_process_mux(&mux);
    {
        using namespace system_ivxlayer;
        RadioView node;
        auto log = MakeContextLogger("radio_view");
        ::theia::runtime::set_process_logger(log);
        node.set_logger(std::move(log));
        uint32_t type, instance;
        ::theia::runtime::resolve_node_tipc("radio_view", RadioView::kTipcType, RadioView::kTipcInstance, type, instance);
        node.set_tipc_instance(instance);
        auto* bound = mux.bind_node(node, type, instance);
        if (!bound) qFatal("the node's address is not to be had");
        mux.register_cast<platform_runtime_LogLevelPush>(bound, node);
        mux.register_cast<platform_runtime_TraceControlPush>(bound, node);
        mux.register_cast<RadioState>(bound, node);
        node.pg_attach("radio_view", bound, type, instance);
        model.node = &node;
        QObject::connect(&model, &RadioModel::again, &model, [&] { ::theia::runtime::post_info(node, "again"); });
        mux.start();
        node.start();
        ::theia::runtime::HeartbeatPublisher beat("radio_view");
        if (beat.open()) beat.start(1000);

        // Qt's thread, watched: the longest time between two turns of a 10 ms timer.
        QElapsedTimer since;
        since.start();
        qint64 longest = 0;
        QTimer turn, script, report;
        QObject::connect(&turn, &QTimer::timeout, [&] { longest = std::max(longest, since.restart()); });
        turn.start(10);
        // The person's hand: a line in ui.cmd.
        QObject::connect(&script, &QTimer::timeout, [&] {
            QFile f(QString::fromStdString(::wire::folder() + "ui.cmd"));
            if (!f.exists() || !f.rename(f.fileName() + ".taken") || !f.open(QIODevice::ReadOnly)) return;
            for (const auto& line : f.readAll().split('\n')) {
                const auto w = line.split(' ');
                if (w[0] == "play") model.ask({Ask::Play, w[1]});
                if (w[0] == "next") for (int n = w[1].toInt(); n > 0; --n) model.ask({Ask::Next, {}});
                if (w[0] == "stop") model.ask({Ask::Stop, {}});
                if (w[0] == "report") {
                    ::wire::trace("view", "report", "\"shown\":\"%s\",\"events\":%llu,\"old\":%llu,\"other_start\":%llu,\"gaps\":%llu,\"disorder\":%llu,\"longest_ms\":%lld", view->property("shown").toString().toUtf8().constData(),
                        model.events, model.old, model.foreign, model.gaps, model.disorder, (long long)longest);
                    longest = 0;
                }
            }
            f.remove();
        });
        script.start(20);
        app.exec();
        mux.stop();
        node.stop("signal");
    }
    return 0;
}
