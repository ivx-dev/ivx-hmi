#include "SignedListing.h"
#include <QDate>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <QTimeZone>

namespace ivx {
namespace {

bool is(const QString& text, const char* pattern) { return QRegularExpression(pattern).match(text).hasMatch(); }

// The hosts that a package may be sent on to, once; what is no host's name is not one.
QStringList hosts(const QJsonValue& value) {
    QStringList out;
    for (const auto one : value.toArray())
        if (is(one.toString(), "\\A[a-z0-9]([a-z0-9-]*[a-z0-9])?(\\.[a-z0-9]([a-z0-9-]*[a-z0-9])?)*\\z")) out.append(one.toString());
    return out;
}

// Why this is no listing; empty: it is one. Of an entry's versions each is looked at when it is offered.
QString problem(const QJsonObject& listing) {
    if (listing["schema"] != 2 && listing["schema"] != 3) return "it is not of schema 2 or 3";
    if (listing["schema"] == 3 && listing.contains("hosts") && (!listing["hosts"].isArray() || hosts(listing["hosts"]).size() != listing["hosts"].toArray().size()))
        return "a host that it names is not a host's name";
    if (!listing["number"].isDouble() || listing["number"].toInteger() < 1) return "it has no number";
    if (!QDate::fromString(listing["valid_until"].toString(), Qt::ISODate).isValid()) return "it does not say how long it is valid";
    if (!listing["plugins"].isArray()) return "it has no plugins";
    QSet<QString> names;
    for (const auto one : listing["plugins"].toArray()) {
        const auto name = one.toObject()["name"].toString();
        if (!is(name, "\\A[a-z][a-z0-9-]{0,47}\\z")) return "a plugin's name is not valid";
        if (names.contains(name)) return "it has twice: " + name;
        names.insert(name);
    }
    return {};
}

}  // namespace

SignedListing::SignedListing(const QString& config, QString kept, QString scheme) : kept_(std::move(kept)), scheme_(std::move(scheme)) {
    const auto says = object(config);
    server_ = says["server"].toString();
    ca_ = says["ca"].toString();
    hosts_ = hosts(says["hosts"]);
    if (const auto had = object(kept_); problem(had).isEmpty()) listing_ = had;
}

bool SignedListing::valid() const {
    return !listing_.isEmpty() && QDateTime::currentDateTimeUtc().date() <= QDate::fromString(listing_["valid_until"].toString(), Qt::ISODate);
}

QList<QJsonObject> SignedListing::assets() const {
    QList<QJsonObject> out;
    for (const auto plugin : listing_["plugins"].toArray())
        for (const auto version : plugin.toObject()["versions"].toArray()) {
            auto about = version.toObject();
            for (const char* key : {"description", "category", "removable", "title", "avatar"})
                if (plugin.toObject().contains(key)) about[key] = plugin.toObject()[key];
            for (const auto value : about.take("packages").toArray()) {
                auto package = value.toObject();
                // Schema 3: a package's full address, a GitHub release's asset; by this car's scheme, to a host, and nothing else in it.
                const QUrl url(listing_["schema"] == 3 && package.contains("url") ? package["url"].toString() : server_ + "/" + package["file"].toString(), QUrl::StrictMode);
                if (listing_["schema"] == 3 && package.contains("url") && (!url.isValid() || url.scheme() != scheme_ || url.host().isEmpty() || !url.userInfo().isEmpty() || url.hasFragment()))
                    package.remove("file");
                out.append(QJsonObject{{"name", plugin.toObject()["name"]}, {"version", about["version"]}, {"machine", package["machine"]}, {"state", "released"},
                                       {"about", about}, {"signed", package}, {"url", url.toString(QUrl::FullyEncoded)}});
            }
        }
    return out;
}

QString SignedListing::take(const QString& work, const std::function<QString(const QStringList&, QByteArray*)>& bundle) {
    if (server_.isEmpty()) throw Refused("this car has no marketplace");
    if (QUrl(server_).scheme() != scheme_) throw Refused("the marketplace's address is not " + scheme_ + "://");
    QFile artifact(work + "/marketplace.mender");
    if (!artifact.open(QIODevice::WriteOnly)) throw Refused(artifact.fileName() + " cannot be written: " + artifact.errorString());
    fetch(QUrl(server_ + "/marketplace.mender"), 4 << 20, artifact, ca_);
    artifact.close();
    // Whose it is, says the module, with Mender's own tool and the keys of the car's security zone.
    QByteArray bytes;
    if (const auto why = bundle({"listing", artifact.fileName()}, &bytes); !why.isEmpty()) throw Refused("the marketplace's listing is not taken: " + why);
    const auto next = QJsonDocument::fromJson(bytes).object();
    if (const auto why = problem(next); !why.isEmpty()) throw Refused("the marketplace's listing is not taken: " + why);
    const auto now = next["number"].toInteger();
    if (now < number()) throw Refused("the marketplace's listing is older than the one that this car has");
    if (now == number() && next != listing_) throw Refused("the marketplace has two listings of one number");
    write(kept_, bytes);
    listing_ = next;
    return valid() ? "the marketplace is up to date" : "the marketplace's listing is out of date: nothing can be installed from it";
}

void SignedListing::load(const QJsonObject& asset, QFile& to) const {
    const QUrl from(asset["url"].toString());
    if (from.scheme() != scheme_) throw Refused("the marketplace's address is not " + scheme_ + "://");
    // Where it may be sent on to: the hosts of the listing (schema 3) and of the car's file.
    fetch(from, asset["signed"].toObject()["size"].toInteger(), to, ca_, listing_["schema"] == 3 ? hosts_ + hosts(listing_["hosts"]) : hosts_);
}

}  // namespace ivx
