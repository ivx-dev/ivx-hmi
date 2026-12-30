#include "Station.h"
#include <QDeadlineTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QThread>

namespace ivx {
namespace {

constexpr qint64 MaxAnswer = 17 << 20;  // the helper's own limit is 16 MB
constexpr int MaxAssets = 1000;

// As the depot has them (gs_depot/form.py); all of a path is made of these, and none has a slash or begins with a dot.
bool named(const QString& name, const QString& version, const QString& machine, const QString& file) {
    static const QRegularExpression all("\\A[a-z][a-z0-9_-]{0,47}/[0-9][0-9.-]{0,22}/[a-z0-9_]{1,16}/[A-Za-z0-9][A-Za-z0-9._+-]{0,199}\\z");
    return all.match(name + "/" + version + "/" + machine + "/" + file).hasMatch();
}

}  // namespace

bool Station::there() const { return QFileInfo(helper_).isExecutable(); }

QByteArray Station::ask(const QString& what, int status) const {
    QProcess p;
    p.setStandardErrorFile(QProcess::nullDevice());  // it may say what was asked, and that is nobody's to read
    p.start(helper_, QStringList());
    if (!p.waitForStarted()) throw NoDepot(Silent);
    p.write("GET /depot/v1/" + what.toLatin1() + "\n");
    p.closeWriteChannel();
    QByteArray all;
    const QDeadlineTimer until(90000);  // it gives up after 60 s itself
    while (all.size() <= MaxAnswer && p.waitForReadyRead(int(until.remainingTime()))) all += p.readAllStandardOutput();
    all += p.readAllStandardOutput();
    if (all.size() > MaxAnswer || (p.state() != QProcess::NotRunning && !p.waitForFinished(int(until.remainingTime())))) {
        p.kill();
        p.waitForFinished();
        throw Refused(all.size() > MaxAnswer ? "the ground station's answer cannot be read" : Silent);
    }
    const auto NotSignedIn = "this car is not signed in to its ground station";
    switch (p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1) {
    case 0: break;
    case 3: throw Refused(NotSignedIn);
    case 5: throw Refused("the ground station's certificate is not trusted");
    case 6: throw NoDepot(Silent);
    default: throw Refused(Silent);
    }
    const auto end = all.indexOf('\n');
    const int is = all.left(end).trimmed().toInt();
    if (is == status) return all.mid(end + 1);
    if (is == 401) throw Refused(NotSignedIn);
    if (is == 403) throw Refused("the ground station does not serve this car");
    if (is == 404) throw NoDepot(Silent);
    throw Refused(Silent);
}

QList<QJsonObject> Station::assets(const QString& kind) const {
    const auto said = QJsonDocument::fromJson(ask("catalog?kind=" + kind, 200)).object();
    if (said["schema"] != 1 || said["kind"] != kind || !said["assets"].isArray()) throw Refused("the ground station's answer cannot be read");
    QList<QJsonObject> out;
    for (const auto value : said["assets"].toArray()) {
        const auto one = value.toObject(), its = one["signed"].toObject();
        if (one["schema"] != 1 || one["kind"] != kind || !one["state"].isString() || its["size"].toInteger() < 1) continue;
        if (named(one["name"].toString(), one["version"].toString(), one["machine"].toString(), its["file"].toString())) out.append(one);
        if (out.size() == MaxAssets) break;
    }
    return out;
}

bool Station::offered(const QJsonObject& asset) { return asset["state"] == "released" || asset["state"] == "trial"; }

Station::Link Station::link(const QString& kind, const QString& name, const QString& version, const QString& machine, const QString& file) const {
    if (!named(name, version, machine, file)) throw Refused("that is no request");
    QList<QByteArray> lines;
    try {
        lines = ask(QStringList{"file", kind, name, version, machine, file}.join('/'), 302).split('\n');
    } catch (const NoDepot&) {
        throw NotOffered("the ground station does not offer it any more: check again");
    }
    Link out{QUrl::fromEncoded(lines.value(0).trimmed(), QUrl::StrictMode), {}};
    if (out.url.scheme() != "https" || out.url.host().isEmpty()) throw Refused(Silent);
    if (const auto ca = lines.value(1).trimmed(); ca.startsWith("ca ")) {
        QFile from(QFile::decodeName(ca.mid(3)));
        if (!from.open(QIODevice::ReadOnly) || (out.ca = from.read(1 << 20)).isEmpty()) throw Refused("the ground station's certificate is not trusted");
    }
    return out;
}

void Station::load(const QJsonObject& asset, QFile& to) const {
    const auto its = asset["signed"].toObject();
    const auto size = its["size"].toInteger();
    for (int breaks = 0, idle = 0;; QThread::sleep(1)) {
        const auto had = to.size();
        const auto from = link(asset["kind"].toString(), asset["name"].toString(), asset["version"].toString(), asset["machine"].toString(), its["file"].toString());
        more(from.url, from.ca, size, to);  // a new link each time: the one before may have run out
        if (to.size() == size) return;
        idle = to.size() > had ? 0 : idle + 1;
        if (idle == 3 || ++breaks == 20) throw Refused("it did not come whole from the ground station: try again");
    }
}

}  // namespace ivx
