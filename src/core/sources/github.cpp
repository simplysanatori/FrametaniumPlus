#include "github.h"
#include "../fileutil.h"
#include "../http.h"
#include <QCryptographicHash>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUrlQuery>

namespace ftp {

QString GitHub::defaultApiBase() {
    const QString env = qEnvironmentVariable("FTPLUS_GITHUB_API");
    return env.isEmpty() ? QStringLiteral("https://api.github.com") : env;
}

GitHub::GitHub(QString token, QString cacheDir, QString apiBase)
    : m_token(std::move(token)), m_cacheDir(std::move(cacheDir)), m_api(apiBase.isEmpty() ? defaultApiBase() : apiBase) {
    while (m_api.endsWith('/')) m_api.chop(1);
}

RepoRef GitHub::parseRepo(const QString& in) {
    QString s = in.trimmed();
    static const QRegularExpression scheme("^(https?://)?(www\\.)?github\\.com/", QRegularExpression::CaseInsensitiveOption);
    const bool hadHost = scheme.match(s).hasMatch();
    s.remove(scheme);
    if (!hadHost && s.contains("://")) return {};
    const QStringList parts = s.split('/', Qt::SkipEmptyParts);
    if (parts.size() < 2 || (!hadHost && parts.size() != 2)) return {};
    static const QRegularExpression ok("^[A-Za-z0-9_.-]+$");
    QString name = parts[1];
    if (name.endsWith(".git")) name.chop(4);
    if (!ok.match(parts[0]).hasMatch() || !ok.match(name).hasMatch() || name == "." || name == "..") return {};
    return {parts[0], name};
}

QList<Release> GitHub::parseReleases(const QByteArray& json) {
    QList<Release> out;
    for (const auto& v : QJsonDocument::fromJson(json).array()) {
        const QJsonObject o = v.toObject();
        if (o["draft"].toBool()) continue;
        Release r;
        r.tag = o["tag_name"].toString();
        r.title = o["name"].toString();
        if (r.title.isEmpty()) r.title = r.tag;
        QString d = o["published_at"].toString();
        if (d.isEmpty()) d = o["created_at"].toString();
        r.date = QDateTime::fromString(d, Qt::ISODate);
        r.notes = o["body"].toString();
        r.prerelease = o["prerelease"].toBool();
        for (const auto& av : o["assets"].toArray()) {
            const QJsonObject a = av.toObject();
            Asset x;
            x.name = a["name"].toString();
            x.url = a["browser_download_url"].toString();
            x.size = qint64(a["size"].toDouble());
            const QString dg = a["digest"].toString();
            if (dg.startsWith("sha256:")) x.sha256 = dg.mid(7).toLower();
            r.assets << x;
        }
        out << r;
    }
    return out;
}

bool GitHub::getJson(const QString& path, QByteArray& body, FetchError* err) {
    const QString url = m_api + path;
    const QString key = QString::fromLatin1(QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Sha1).toHex());
    const QString etagFile = m_cacheDir.isEmpty() ? QString() : m_cacheDir + "/" + key + ".etag";
    const QString bodyFile = m_cacheDir.isEmpty() ? QString() : m_cacheDir + "/" + key + ".json";
    Headers h{{"Accept", "application/vnd.github+json"}, {"X-GitHub-Api-Version", "2022-11-28"}};
    QByteArray etag, cached;
    if (!etagFile.isEmpty() && readFile(etagFile, etag) && readFile(bodyFile, cached) && !etag.trimmed().isEmpty())
        h << qMakePair(QByteArrayLiteral("If-None-Match"), etag.trimmed());
    const QByteArray auth = m_token.isEmpty() ? QByteArray() : "Bearer " + m_token.toUtf8();
    HttpResponse r = http::get(QUrl(url), h, auth, m_api + "/");

    if (r.headers.contains("x-ratelimit-remaining")) {
        m_remaining = r.headers.value("x-ratelimit-remaining").toInt();
        m_reset = QDateTime::fromSecsSinceEpoch(r.headers.value("x-ratelimit-reset").toLongLong());
        if (onRateLimit) onRateLimit(m_remaining, m_reset);
    }
    auto fail = [&](const QString& msg) {
        if (err) err->message = msg;
        return false;
    };
    if (r.status == 304 && !cached.isEmpty()) { body = cached; return true; }
    if (r.status == 0) return fail(r.error);
    if ((r.status == 403 || r.status == 429) && (m_remaining == 0 || r.headers.contains("retry-after"))) {
        if (err) err->rateLimited = true;
        const QString when = m_reset.isValid() ? m_reset.toLocalTime().toString("HH:mm") : QString();
        return fail(when.isEmpty() ? QStringLiteral("GitHub's rate limit is reached; try again later")
                                   : QStringLiteral("GitHub's rate limit is reached; try again after %1").arg(when));
    }
    if (r.status == 404) {
        if (err) err->notFound = true;
        return fail(QStringLiteral("not found on GitHub"));
    }
    if (r.status == 401) return fail(QStringLiteral("GitHub refused the token"));
    if (!r.ok()) return fail(QStringLiteral("GitHub answered HTTP %1").arg(r.status));
    body = r.body;
    if (!etagFile.isEmpty() && r.headers.contains("etag")) {
        atomicWrite(bodyFile, body, 0600);
        atomicWrite(etagFile, r.headers.value("etag"), 0600);
    }
    return true;
}

bool GitHub::releases(const RepoRef& repo, QList<Release>& out, FetchError* err) {
    QByteArray body;
    if (!getJson("/repos/" + repo.slug() + "/releases?per_page=20", body, err)) return false;
    if (!QJsonDocument::fromJson(body).isArray()) {
        if (err) err->message = QStringLiteral("GitHub sent something unexpected");
        return false;
    }
    out = parseReleases(body);
    return true;
}

bool GitHub::repoInfo(const RepoRef& repo, QJsonObject& out, FetchError* err) {
    QByteArray body;
    if (!getJson("/repos/" + repo.slug(), body, err)) return false;
    out = QJsonDocument::fromJson(body).object();
    return !out.isEmpty();
}

bool GitHub::search(const QString& query, QList<QJsonObject>& out, FetchError* err) {
    QUrlQuery q;
    q.addQueryItem("q", query);
    q.addQueryItem("per_page", "10");
    QByteArray body;
    if (!getJson("/search/repositories?" + q.toString(QUrl::FullyEncoded), body, err)) return false;
    for (const auto& v : QJsonDocument::fromJson(body).object()["items"].toArray()) out << v.toObject();
    return true;
}

} // namespace ftp
