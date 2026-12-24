// A fake Presenter (PLT-COM-T03), test only: its own process, its views as lines of JSON on stdout. It is told on stdin
// what happens to Nina; what it says is its own. No Nina is behind it, and the wire is not hers: that one is upstream's.
//   presenter <session>
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QString session = argc > 1 ? argv[1] : "";
    int revision = 0;
    QStringList options{"home", "lake"};
    const auto say = [&](int of, const QStringList& ids) {
        QJsonArray all;
        for (const auto& id : ids) all.append(QJsonObject{{"id", id}, {"text", id.toUpper()}});
        const QJsonObject view{{"presentation", "where"}, {"session", session}, {"activity", "trip"}, {"profile", "ada"}, {"policy", 3},
                               {"revision", of}, {"text", "Where to?"}, {"options", all}};
        std::puts(QJsonDocument(view).toJson(QJsonDocument::Compact).constData());
        std::fflush(stdout);
    };
    QFile in;
    if (!in.open(stdin, QIODevice::ReadOnly)) return 1;
    for (QByteArray line; !(line = in.readLine()).isEmpty();) {
        line = line.trimmed();
        if (line == "show") say(++revision, options);
        else if (line == "change") say(++revision, options = QStringList{"home", "work"});
        else if (line == "late") say(1, {"home", "lake"});  // what it said first, once more
        else if (line == "junk") { std::puts("{\"presentation\": \"where\", \"options\": 7"); std::fflush(stdout); }
    }
}
