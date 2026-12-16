#include "github.h"
#include "../fileutil.h"
#include "../http.h"
#include <QCryptographicHash>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMutex>
#include <QRegularExpression>
#include <QSet>
#include <QUrlQuery>
#include <QXmlStreamReader>

namespace ftp {

namespace {
// Once GitHub says the limit is used up, no API request goes out until its reset (per token; "" = none), so the
// rest of a check runs on the feed alone. Process-wide: every GitHub object is short-lived.
QMutex g_blockMutex;
QHash<QByteArray, QDateTime> g_blockedUntil;
QByteArray tokenKey(const QString& t) { return QCryptographicHash::hash(t.toUtf8(), QCryptographicHash::Sha1); }
} // namespace

void GitHub::clearRateLimitBlocks() {
    QMutexLocker l(&g_blockMutex);
    g_blockedUntil.clear();
}

QString GitHub::defaultApiBase() {
    const QString env = qEnvironmentVariable("FTPLUS_GITHUB_API");
    return env.isEmpty() ? QStringLiteral("https://api.github.com") : env;
}

QString GitHub::defaultWebBase() {
    const QString env = qEnvironmentVariable("FTPLUS_GITHUB_WEB");
    return env.isEmpty() ? QStringLiteral("https://github.com") : env;
}

GitHub::GitHub(QString token, QString cacheDir, QString apiBase, QString webBase)
    : m_token(std::move(token)), m_cacheDir(std::move(cacheDir)), m_api(apiBase.isEmpty() ? defaultApiBase() : apiBase),
      m_web(webBase.isEmpty() ? defaultWebBase() : webBase) {
    while (m_api.endsWith('/')) m_api.chop(1);
    while (m_web.endsWith('/')) m_web.chop(1);
}

QString GitHub::cacheBase(const QString& url) const {
    if (m_cacheDir.isEmpty()) return {};
    return m_cacheDir + "/" + QString::fromLatin1(QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Sha1).toHex());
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
    const QString base = cacheBase(url);
    const QString etagFile = base.isEmpty() ? QString() : base + ".etag";
    const QString bodyFile = base.isEmpty() ? QString() : base + ".json";
    Headers h{{"Accept", "application/vnd.github+json"}, {"X-GitHub-Api-Version", "2022-11-28"}};
    QByteArray etag, cached;
    if (!etagFile.isEmpty() && readFile(etagFile, etag) && readFile(bodyFile, cached) && !etag.trimmed().isEmpty() &&
        !QJsonDocument::fromJson(cached).isNull())   // a broken cached answer is fetched again in full
        h << qMakePair(QByteArrayLiteral("If-None-Match"), etag.trimmed());
    auto limitMessage = [this] {
        const QString when = m_reset.isValid() ? m_reset.toLocalTime().toString("HH:mm") : QString();
        return when.isEmpty() ? QStringLiteral("GitHub's rate limit is reached; try again later")
                              : QStringLiteral("GitHub's rate limit is reached; try again after %1").arg(when);
    };
    {
        QMutexLocker l(&g_blockMutex);
        const QDateTime until = g_blockedUntil.value(tokenKey(m_token));
        if (until.isValid() && until > QDateTime::currentDateTimeUtc()) {
            m_remaining = 0;
            m_reset = until;
            if (err) { err->rateLimited = true; err->message = limitMessage(); }
            return false;
        }
    }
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
        QDateTime until = r.headers.contains("retry-after")
                              ? QDateTime::currentDateTimeUtc().addSecs(qMax(1, r.headers.value("retry-after").toInt()))
                              : m_reset;
        if (until.isValid() && until > QDateTime::currentDateTimeUtc()) {
            QMutexLocker l(&g_blockMutex);
            g_blockedUntil.insert(tokenKey(m_token), until);
        }
        return fail(limitMessage());
    }
    if (r.status == 404) {
        if (err) err->notFound = true;
        return fail(QStringLiteral("not found on GitHub"));
    }
    if (r.status == 401) return fail(QStringLiteral("GitHub refused the token"));
    if (r.status >= 200 && r.status < 300 && !r.error.isEmpty()) return fail(r.error);
    if (!r.ok()) return fail(QStringLiteral("GitHub answered HTTP %1").arg(r.status));
    if (QJsonDocument::fromJson(r.body).isNull()) return fail(QStringLiteral("GitHub sent something unexpected"));
    body = r.body;
    if (!etagFile.isEmpty() && r.headers.contains("etag")) {
        atomicWrite(bodyFile, body, 0600);
        atomicWrite(etagFile, r.headers.value("etag"), 0600);
    }
    return true;
}

namespace {
QString releasesPath(const RepoRef& repo) { return "/repos/" + repo.slug() + "/releases?per_page=20"; }
} // namespace

bool GitHub::releases(const RepoRef& repo, QList<Release>& out, FetchError* err) {
    QByteArray body;
    if (!getJson(releasesPath(repo), body, err)) return false;
    if (!QJsonDocument::fromJson(body).isArray()) {
        if (err) err->message = QStringLiteral("GitHub sent something unexpected");
        return false;
    }
    out = parseReleases(body);
    return true;
}

bool GitHub::parseFeed(const QByteArray& xml, QList<FeedEntry>& out) {
    // Entry ids look like tag:github.com,2008:Repository/<number>/<tag>; tags can hold '/'.
    static const QRegularExpression idRe(QStringLiteral("^tag:github\\.com,2008:Repository/\\d+/(.+)$"));
    QXmlStreamReader r(xml);
    bool feed = false, inEntry = false;
    FeedEntry cur;
    while (!r.atEnd()) {
        r.readNext();
        if (r.isStartElement()) {
            const auto n = r.name();
            if (n == QLatin1String("feed")) feed = true;
            else if (n == QLatin1String("entry")) { inEntry = true; cur = {}; }
            else if (inEntry && n == QLatin1String("id")) {
                const auto m = idRe.match(r.readElementText().trimmed());
                if (!m.hasMatch()) return false;
                cur.tag = m.captured(1);
            } else if (inEntry && n == QLatin1String("updated")) cur.updated = r.readElementText().trimmed();
        } else if (r.isEndElement() && r.name() == QLatin1String("entry")) {
            if (cur.tag.isEmpty()) return false;
            out << cur;
            inEntry = false;
        }
    }
    return feed && !r.hasError();
}

bool GitHub::releasesFeedFirst(const RepoRef& repo, QList<Release>& out, FetchError* err, bool* usedApi) {
    if (usedApi) *usedApi = true;
    const QString base = cacheBase(m_api + releasesPath(repo));
    if (base.isEmpty()) return releases(repo, out, err);
    // <base>.feed.json: what the feed said when the API was last asked (its ETag, every tag seen then, each entry's
    // <updated>) and when that was. Written only after a good API answer, so a 304 never hides a tag the API missed.
    const QString stateFile = base + ".feed.json";
    QByteArray raw, cached;
    readFile(stateFile, raw);
    const QJsonObject st = QJsonDocument::fromJson(raw).object();
    const bool haveCache = !st.isEmpty() && readFile(base + ".json", cached) && QJsonDocument::fromJson(cached).isArray();
    const QByteArray oldEtag = st["etag"].toString().toUtf8();

    // The feed is on github.com, not the API: never the token.
    Headers h{{"Accept", "application/atom+xml"}};
    if (haveCache && !oldEtag.isEmpty()) h << qMakePair(QByteArrayLiteral("If-None-Match"), oldEtag);
    const HttpResponse f = http::get(QUrl(m_web + "/" + repo.slug() + "/releases.atom"), h, {}, {}, 15000);
    QList<FeedEntry> entries;
    const bool feedSame = f.status == 304 && haveCache && !oldEtag.isEmpty();
    const bool feedOk = feedSame || (f.status == 200 && parseFeed(f.body, entries));

    // feedSaysSame: nothing new or edited since the last API answer. fresh: that answer can be trusted for assets.
    bool feedSaysSame = false, fresh = false;
    QList<Release> rels;
    if (haveCache && feedOk) {
        rels = parseReleases(cached);
        feedSaysSame = true;
        if (!feedSame) {
            QSet<QString> seen;
            for (const auto& v : st["seen"].toArray()) seen.insert(v.toString());
            const QJsonObject updated = st["updated"].toObject();
            for (const auto& e : entries) {
                if (!seen.contains(e.tag)) { feedSaysSame = false; break; }
                if (updated.contains(e.tag) && updated[e.tag].toString() != e.updated) { feedSaysSame = false; break; }
            }
        }
        const QDateTime apiAt = QDateTime::fromString(st["apiAt"].toString(), Qt::ISODate);
        const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
        fresh = apiAt.isValid() && apiAt <= nowUtc.addSecs(300) && apiAt.secsTo(nowUtc) < 24 * 3600;
        // A release that was new at the last API answer may still have been getting its downloads: ask again.
        if (fresh && !rels.isEmpty() && rels.first().date.isValid()) {
            const qint64 age = rels.first().date.secsTo(apiAt);
            if (age < 3600 || (rels.first().assets.isEmpty() && age < 7 * 24 * 3600)) fresh = false;
        }
        if (feedSaysSame && fresh) {
            // Same tags, same times: this feed means the same; keep its ETag so the next one can be a 304.
            if (!feedSame && f.headers.contains("etag")) {
                QJsonObject ns = st;
                ns["etag"] = QString::fromUtf8(f.headers.value("etag"));
                atomicWrite(stateFile, QJsonDocument(ns).toJson(QJsonDocument::Compact), 0600);
            }
            out = rels;
            if (usedApi) *usedApi = false;
            return true;
        }
    }

    if (!releases(repo, out, err)) {
        // Only the extra guards wanted the API, and it can't answer (rate limit, offline): the feed says nothing
        // is new, so the cached answer stands. The state stays as it was, so the next check asks again.
        if (feedSaysSame) {
            out = rels;
            if (usedApi) *usedApi = false;
            if (err) *err = {};
            return true;
        }
        return false;
    }
    QSet<QString> seen;
    for (const auto& r : out) seen.insert(r.tag);
    QJsonObject ns, updated;
    if (feedSame) {
        for (const auto& v : st["seen"].toArray()) seen.insert(v.toString());
        updated = st["updated"].toObject();
        ns["etag"] = st["etag"];
    } else if (feedOk) {
        for (const auto& e : entries) { seen.insert(e.tag); updated[e.tag] = e.updated; }
        if (f.headers.contains("etag")) ns["etag"] = QString::fromUtf8(f.headers.value("etag"));
    }   // feed failed: no ETag kept, the next check reads it in full
    QJsonArray seenArr;
    for (const auto& t : seen) seenArr.append(t);
    ns["seen"] = seenArr;
    ns["updated"] = updated;
    ns["apiAt"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    atomicWrite(stateFile, QJsonDocument(ns).toJson(QJsonDocument::Compact), 0600);
    return true;
}

bool GitHub::repoInfo(const RepoRef& repo, QJsonObject& out, FetchError* err) {
    QByteArray body;
    if (!getJson("/repos/" + repo.slug(), body, err)) return false;
    out = QJsonDocument::fromJson(body).object();
    return !out.isEmpty();
}

bool GitHub::search(const QString& query, QList<QJsonObject>& out, FetchError* err, int perPage, const QString& sort) {
    QUrlQuery q;
    q.addQueryItem("q", QString::fromLatin1(QUrl::toPercentEncoding(query)));
    q.addQueryItem("per_page", QString::number(perPage));
    if (!sort.isEmpty()) q.addQueryItem("sort", sort);
    QByteArray body;
    if (!getJson("/search/repositories?" + q.toString(QUrl::FullyEncoded), body, err)) return false;
    for (const auto& v : QJsonDocument::fromJson(body).object()["items"].toArray()) out << v.toObject();
    return true;
}

} // namespace ftp
