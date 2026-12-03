#include "sgdb.h"
#include "../http.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>

namespace ftp {

SteamGridDb::SteamGridDb(QString key, QString apiBase) : m_key(std::move(key)) {
    m_api = !apiBase.isEmpty() ? apiBase : qEnvironmentVariable("FTPLUS_SGDB_API");
    if (m_api.isEmpty()) m_api = QStringLiteral("https://www.steamgriddb.com/api/v2");
    while (m_api.endsWith('/')) m_api.chop(1);
}

bool SteamGridDb::get(const QString& path, QByteArray& body, QString* error) {
    if (m_key.isEmpty()) { if (error) *error = QStringLiteral("no SteamGridDB key"); return false; }
    const HttpResponse r = http::get(QUrl(m_api + path), {{"Accept", "application/json"}}, "Bearer " + m_key.toUtf8(), m_api + "/");
    if (r.status == 401 || r.status == 403) { if (error) *error = QStringLiteral("SteamGridDB refused the key"); return false; }
    if (r.status == 404) { body = "{\"success\":true,\"data\":[]}"; return true; }
    if (!r.ok()) {
        if (error) *error = r.error.isEmpty() ? QStringLiteral("SteamGridDB answered HTTP %1").arg(r.status) : r.error;
        return false;
    }
    body = r.body;
    return true;
}

bool SteamGridDb::searchGame(const QString& name, int& gameId, QString* error) {
    QByteArray body;
    if (!get("/search/autocomplete/" + QString::fromLatin1(QUrl::toPercentEncoding(name)), body, error)) return false;
    const QJsonArray data = QJsonDocument::fromJson(body).object()["data"].toArray();
    if (data.isEmpty()) { if (error) *error = QStringLiteral("SteamGridDB has nothing for %1").arg(name); return false; }
    gameId = data.first().toObject()["id"].toInt();
    return gameId > 0;
}

QString SteamGridDb::pathFor(int gameId, ArtKind kind) {
    const QString id = QString::number(gameId);
    const QString common = QStringLiteral("types=static&nsfw=false&humor=false");
    switch (kind) {
    case ArtKind::Portrait: return "/grids/game/" + id + "?dimensions=600x900,342x482,660x930&mimes=image/png,image/jpeg&" + common;
    case ArtKind::Wide: return "/grids/game/" + id + "?dimensions=920x430,460x215&mimes=image/png,image/jpeg&" + common;
    case ArtKind::Hero: return "/heroes/game/" + id + "?mimes=image/png,image/jpeg&" + common;
    case ArtKind::Logo: return "/logos/game/" + id + "?mimes=image/png&" + common;
    case ArtKind::Icon: return "/icons/game/" + id + "?mimes=image/png&" + common;
    }
    return {};
}

QList<ArtCandidate> SteamGridDb::parseArt(const QByteArray& json, ArtKind kind) {
    QList<ArtCandidate> out;
    for (const auto& v : QJsonDocument::fromJson(json).object()["data"].toArray()) {
        const QJsonObject o = v.toObject();
        const QString mime = o["mime"].toString();
        if (mime != "image/png" && mime != "image/jpeg") continue;
        if (o["nsfw"].toBool() || o["humor"].toBool()) continue;
        ArtCandidate c;
        c.kind = kind;
        c.id = QString::number(o["id"].toInteger());
        c.url = o["url"].toString();
        c.thumbUrl = o["thumb"].toString(c.url);
        c.mime = mime;
        c.author = o["author"].toObject()["name"].toString();
        out << c;
    }
    return out;
}

bool SteamGridDb::art(int gameId, ArtKind kind, QList<ArtCandidate>& out, QString* error) {
    QByteArray body;
    if (!get(pathFor(gameId, kind), body, error)) return false;
    out.clear();
    // https only (a plain-http API base is a test server).
    for (const auto& c : parseArt(body, kind))
        if (c.url.startsWith("https://") || m_api.startsWith("http://")) out << c;
    return true;
}

} // namespace ftp
