#include "Listing.h"
#include <QCryptographicHash>
#include <QBuffer>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSet>
#include <memory>

namespace ivx {
namespace {

constexpr qint64 MaxListing = 4 << 20;

QString text(const QJsonValue& value, const QString& where, const char* pattern) {
    const auto s = value.toString();
    if (!QRegularExpression(QString("\\A(?:%1)\\z").arg(pattern)).match(s).hasMatch())
        throw Refused("the listing's " + where + " is not valid");
    return s;
}

QStringList texts(const QJsonValue& value, const QString& where, const char* pattern) {
    if (!value.isUndefined() && !value.isArray()) throw Refused("the listing's " + where + " is not a list");
    QStringList out;
    for (const auto& item : value.toArray()) out.append(text(item, where, pattern));
    return out;
}

constexpr auto Name = "[a-z][a-z0-9-]{0,63}";
constexpr auto Number = "[0-9]+\\.[0-9]+\\.[0-9]+";

// At most `limit` bytes of `url` into `out`; what arrives is hashed on its way.
QByteArray get(const QUrl& url, qint64 limit, QIODevice& out) {
    QNetworkAccessManager network;
    QNetworkRequest request(url);
    request.setTransferTimeout(15000);  // of silence
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    const std::unique_ptr<QNetworkReply> reply(network.get(request));
    QCryptographicHash hash(QCryptographicHash::Sha256);
    qint64 size = 0;
    QString problem;
    const auto take = [&] {
        const auto part = reply->readAll();
        if (!problem.isEmpty() || part.isEmpty()) return;
        size += part.size();
        if (size > limit) problem = "is larger than the listing says";
        else if (out.write(part) != part.size()) problem = "cannot be written: " + out.errorString();
        hash.addData(part);
        if (!problem.isEmpty()) reply->abort();
    };
    QEventLoop loop;
    QObject::connect(reply.get(), &QNetworkReply::readyRead, &loop, take);
    QObject::connect(reply.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
    if (!reply->isFinished()) loop.exec();
    const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    if (reply->error() == QNetworkReply::NoError) take();
    if (problem.isEmpty() && reply->error() != QNetworkReply::NoError) problem = "did not arrive: " + reply->errorString();
    if (problem.isEmpty() && status.isValid() && status.toInt() != 200)
        problem = "did not arrive: HTTP " + status.toString();
    if (!problem.isEmpty()) throw Refused(url.fileName() + " " + problem);
    return hash.result().toHex();
}

QUrl below(const QUrl& base, const QString& path) {
    auto url = base;
    url.setPath(base.path() + "/" + path);
    return url;
}

}  // namespace

Listed readListed(const QJsonObject& entry, const QJsonObject& version) {
    Listed out;
    out.name = text(entry["name"], "name", Name);
    const auto of = [&](const char* key) { return out.name + ": " + key; };
    out.version = text(version["version"], of("version"), Number);
    out.carried = entry["carried"].toBool();
    for (const auto& [key, into] : {std::pair{"preinstalled", &out.preinstalled}, {"removable", &out.removable}}) {
        if (!version.contains(key)) continue;
        if (!version[key].isBool()) throw Refused("the listing's " + of(key) + " is not true or false");
        *into = version[key].toBool();
    }
    if (version.contains("withdrawn")) out.withdrawn = text(version["withdrawn"], of("withdrawn"), "[^\\x00-\\x1f]+");
    out.targets = texts(version["targets"], of("targets"), "[a-z][a-z0-9-]*");
    out.needs = texts(version["needs"], of("needs"), "[a-z][a-z0-9-]*/[0-9]+");
    out.services = texts(version["services"], of("services"), Name);
    out.brings = texts(version["brings"], of("brings"), Name);
    for (const auto value : version["views"].toArray()) {
        const auto view = value.toObject();
        out.views.append(text(view["machine"], of("views"), "[a-z0-9_]+") + " " + text(view["qt"], of("views"), Number));
    }
    QSet<QString> paths;
    for (const auto value : version["files"].toArray()) {
        const auto item = value.toObject();
        // Plain names below the plugin's folder: none hidden, so neither `..` nor `.`.
        const ListedFile file{text(item["path"], of("path"), "[A-Za-z0-9_-][A-Za-z0-9._-]*(/[A-Za-z0-9_-][A-Za-z0-9._-]*){0,7}"),
                              item["size"].toInteger(-1), text(item["sha256"], of("sha256"), "[0-9a-f]{64}").toLatin1()};
        if (file.size < 0) throw Refused("the listing's " + of("size") + " is not valid");
        if (paths.contains(file.path)) throw Refused("the listing's " + of("path") + ": twice: " + file.path);
        paths.insert(file.path);
        out.files.append(file);
    }
    out.sources = version.contains("source") && out.files.isEmpty();
    return out;
}

Listing::Listing(QUrl base) : base_(std::move(base)) {
    QBuffer raw;
    raw.open(QIODevice::ReadWrite);
    get(below(base_, "marketplace.json"), MaxListing, raw);
    const auto root = QJsonDocument::fromJson(raw.data()).object();
    if (root["schema"] != 1) throw Refused("marketplace.json is not a listing of schema 1");
    for (const auto value : root["plugins"].toArray()) {
        const auto name = text(value.toObject()["name"], "name", Name);
        if (entries_.contains(name)) throw Refused("the listing has twice: " + name);
        entries_[name] = value;
    }
}

QStringList Listing::names() const { return entries_.keys(); }

Listed Listing::find(const QString& name, const QString& version) const {
    if (!entries_.contains(name)) throw Refused(name + " is not in the listing");
    const auto entry = entries_[name].toObject();
    QString withdrawn;
    for (const auto value : entry["versions"].toArray()) {
        const auto item = value.toObject();
        if (!version.isEmpty() && item["version"] != version) continue;
        const auto listed = readListed(entry, item);
        if (listed.withdrawn.isEmpty()) return listed;
        if (withdrawn.isEmpty()) withdrawn = name + " " + listed.version + " is withdrawn: " + listed.withdrawn;
    }
    if (!withdrawn.isEmpty()) throw Refused(withdrawn);
    throw Refused(version.isEmpty() ? name + " has no version in the listing" : name + " " + version + " is not in the listing");
}

void Listing::fetch(const Listed& plugin, const ListedFile& file, QIODevice& out) const {
    const auto hash = get(below(base_, "packages/" + plugin.name + "/" + plugin.version + "/" + file.path), file.size, out);
    if (out.size() != file.size) throw Refused(file.path + " is shorter than the listing says");
    if (hash != file.sha256) throw Refused(file.path + " is not the listed file: its SHA-256 is " + hash);
}

}  // namespace ivx
