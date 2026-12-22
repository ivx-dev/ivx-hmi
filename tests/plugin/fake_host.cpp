// A plugin host for tests: `fake_host SOCKET`. Speaks the view's side of IVX-HMI §19
// (HTTP/1.1, /ui/events as a server-sent stream) and does what stdin says:
//   state JSON      what GET /ui/state answers
//   event JSON      tell it to the open streams (the state stays as it was)
//   answer N JSON   what any other route answers from now on
//   on PATH N JSON  what this one answers, instead
//   raw TEXT        write TEXT to the open streams; \n is a line end
//   late N JSON     answer the oldest POST that `mode late` kept back
//   mode M          ok | late | mute (accept, never answer) | close (close unanswered)
//                   | big (70000 bytes of a longer answer, then nothing); of every route but state and events
//   hold, release   keep back the answers to GET /ui/state
//   deaf            from now on a new stream gets no answer
//   drop            close the open streams
// Each request is printed as "METHOD PATH BODY", each order carried out as "done".
#include <QCoreApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QHash>
#include <QPointer>
#include <QSocketNotifier>
#include <cstdio>
#include <unistd.h>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (argc != 2) return 2;
    QByteArray state = "{}", answer = "{}", mode = "ok", input;
    int code = 200;
    QHash<QByteArray, std::pair<int, QByteArray>> own;
    bool held = false, deaf = false;
    QList<QPointer<QLocalSocket>> streams, waiting, kept;

    auto reply = [](QLocalSocket* to, int status, const QByteArray& body) {
        to->write("HTTP/1.1 " + QByteArray::number(status) + " X\r\nContent-Type: application/json\r\nContent-Length: " +
                  QByteArray::number(body.size()) + "\r\n\r\n" + body);
    };
    auto tell = [&](const QByteArray& text) {
        for (const auto& s : streams) if (s) s->write(text);
    };
    auto serve = [&](QLocalSocket* s, const QByteArray& method, const QByteArray& path, const QByteArray& body) {
        std::printf("%s %s %s\n", method.constData(), path.constData(), body.constData());
        std::fflush(stdout);
        if (path == "/ui/events") {
            if (deaf) return;
            s->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\n\r\n");
            streams.append(s);
        } else if (path == "/ui/state") {
            if (held) waiting.append(s);
            else reply(s, 200, state);
        } else if (mode == "close") s->abort();
        else if (mode == "big") s->write("HTTP/1.1 200 X\r\nContent-Length: 100000000\r\n\r\n" + QByteArray(70000, 'x'));
        else if (mode == "late" && method == "POST") kept.append(s);
        else if ((mode == "ok" || mode == "late") && own.contains(path)) reply(s, own[path].first, own[path].second);
        else if (mode == "ok") reply(s, code, answer);
    };

    QLocalServer server;
    QLocalServer::removeServer(argv[1]);
    if (!server.listen(argv[1])) return 1;
    QObject::connect(&server, &QLocalServer::newConnection, [&] {
        auto* s = server.nextPendingConnection();
        auto* buffer = new QByteArray;
        QObject::connect(s, &QObject::destroyed, [buffer] { delete buffer; });
        QObject::connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
        QObject::connect(s, &QLocalSocket::readyRead, s, [&, s, buffer] {
            *buffer += s->readAll();
            for (qsizetype end; (end = buffer->indexOf("\r\n\r\n")) >= 0;) {
                const auto head = buffer->first(end);
                qsizetype length = 0;
                for (const auto& line : head.split('\n'))
                    if (line.toLower().startsWith("content-length:")) length = line.mid(15).trimmed().toLongLong();
                if (buffer->size() < end + 4 + length) return;
                const auto first = head.left(head.indexOf('\r')).split(' ');
                const auto body = buffer->mid(end + 4, length);
                buffer->remove(0, end + 4 + length);
                serve(s, first.value(0), first.value(1), body);
            }
        });
    });

    QSocketNotifier commands(0, QSocketNotifier::Read);
    QObject::connect(&commands, &QSocketNotifier::activated, [&] {
        char chunk[4096];
        const auto n = ::read(0, chunk, sizeof chunk);
        if (n <= 0) return app.quit();
        input.append(chunk, n);
        for (qsizetype end; (end = input.indexOf('\n')) >= 0;) {
            const auto line = input.first(end);
            input.remove(0, end + 1);
            const auto word = line.split(' ').first(), rest = line.mid(word.size() + 1);
            if (word == "state") state = rest;
            else if (word == "event") tell("data: {\"kind\":\"radio_state\",\"data\":" + rest + "}\n\n");
            else if (word == "raw") tell(QByteArray(rest).replace("\\n", "\n"));
            else if (word == "answer") code = rest.left(3).toInt(), answer = rest.mid(4);
            else if (word == "on") {
                const auto path = rest.split(' ').first(), what = rest.mid(path.size() + 1);
                own[path] = {what.left(3).toInt(), what.mid(4)};
            } else if (word == "mode") mode = rest;
            else if (word == "late") {
                const auto s = kept.isEmpty() ? QPointer<QLocalSocket>() : kept.takeFirst();
                if (s) reply(s, rest.left(3).toInt(), rest.mid(4));
                else std::puts("nobody to answer");
            }
            else if (word == "hold") held = true;
            else if (word == "deaf") deaf = true;
            else if (word == "release") {
                held = false;
                for (const auto& s : std::exchange(waiting, {})) if (s) reply(s, 200, state);
            } else if (word == "drop") {
                for (const auto& s : std::exchange(streams, {})) if (s) s->abort();
            } else qFatal("unknown command %s", line.constData());
            std::puts("done");  // the test waits for it: a request must not overtake its order
            std::fflush(stdout);
        }
    });
    std::puts("listening");
    std::fflush(stdout);
    return app.exec();
}
