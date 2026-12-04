#include "source.h"
#include "../http.h"
#include "github.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrl>

namespace ftp::sources {

namespace {
// Hosts known without asking. Others are probed once, when the app is added, and the kind is kept in its config.
SourceKind knownHost(const QString& host) {
    if (host == "github.com") return SourceKind::GitHub;
    if (host == "gitlab.com") return SourceKind::GitLab;
    if (host == "codeberg.org" || host == "git.eden-emu.dev") return SourceKind::Forgejo;
    return SourceKind::Unknown;
}

QDateTime isoDate(const QString& s) {
    QDateTime d = QDateTime::fromString(s, Qt::ISODateWithMs);
    return d.isValid() ? d : QDateTime::fromString(s, Qt::ISODate);
}

HttpResponse getJson(const QString& url) {
    // No Authorization header, ever: public repos only.
    return http::get(QUrl(url), {{"Accept", "application/json"}});
}

QString gitlabPath(const RepoRef& r) { return QString::fromLatin1(QUrl::toPercentEncoding(r.slug())); }

QString releasesUrl(const RepoRef& r) {
    const QString base = baseUrl(r.host);
    if (r.kind == SourceKind::GitLab) return base + "/api/v4/projects/" + gitlabPath(r) + "/releases?per_page=20";
    return base + "/api/v1/repos/" + r.slug() + "/releases?limit=20";
}
} // namespace

QString kindName(SourceKind k) {
    switch (k) {
    case SourceKind::GitHub: return QStringLiteral("github");
    case SourceKind::GitLab: return QStringLiteral("gitlab");
    case SourceKind::Forgejo: return QStringLiteral("forgejo");
    case SourceKind::Unknown: break;
    }
    return {};
}

SourceKind kindFrom(const QString& n) {
    if (n == "github") return SourceKind::GitHub;
    if (n == "gitlab") return SourceKind::GitLab;
    if (n == "forgejo") return SourceKind::Forgejo;
    return SourceKind::Unknown;
}

RepoRef parse(const QString& link) {
    QString s = link.trimmed();
    static const QRegularExpression hostRe(R"(^(?:(https?)://)?((?:www\.)?[A-Za-z0-9-]+(?:\.[A-Za-z0-9-]+)+(?::\d+)?)(/.*)?$)",
                                           QRegularExpression::CaseInsensitiveOption);
    const auto m = hostRe.match(s);
    // owner/name or anything without a host: GitHub, as before.
    if (!m.hasMatch()) return GitHub::parseRepo(s);
    QString host = m.captured(2).toLower();
    if (host.startsWith("www.")) host = host.mid(4);
    if (host == "github.com") return GitHub::parseRepo(s);
    QString path = m.captured(3);
    path = path.section('?', 0, 0).section('#', 0, 0);
    QStringList parts;
    for (const QString& p : path.split('/', Qt::SkipEmptyParts)) {
        if (p == "-") break;   // GitLab: /group/project/-/releases
        parts << p;
    }
    if (parts.size() < 2) return {};
    if (parts.last().endsWith(".git")) parts.last().chop(4);
    static const QRegularExpression ok("^[A-Za-z0-9_.-]+$");
    for (const QString& p : parts)
        if (!ok.match(p).hasMatch() || p == "." || p == "..") return {};
    RepoRef r;
    r.host = host;
    r.name = parts.takeLast();
    r.owner = parts.join('/');
    r.kind = SourceKind::Unknown;
    return withKind(r, knownHost(host));
}

RepoRef withKind(RepoRef r, SourceKind k) {
    // Only a host not known yet takes a kind, and never GitHub's (that is github.com alone).
    if (r.kind != SourceKind::Unknown || (k != SourceKind::GitLab && k != SourceKind::Forgejo)) return r;
    r.kind = k;
    if (k == SourceKind::Forgejo) {
        // codeberg.org/o/r/releases/tag/v1 -> o/r
        const QStringList parts = r.slug().split('/');
        r.owner = parts[0];
        r.name = parts[1];
        if (r.name.endsWith(".git")) r.name.chop(4);
    }
    return r;
}

RepoRef repoOf(const AppConfig& app) {
    RepoRef r = parse(app.url);
    const SourceKind k = kindFrom(app.source);
    return r.kind == SourceKind::Unknown && k != SourceKind::Unknown ? withKind(r, k) : r;
}

QString baseUrl(const QString& host) {
    const QString map = qEnvironmentVariable("FTPLUS_HOST_BASE");
    QString any;
    for (const QString& e : map.split(',', Qt::SkipEmptyParts)) {
        const QString h = e.section('=', 0, 0).trimmed(), b = e.section('=', 1).trimmed();
        if (h.compare(host, Qt::CaseInsensitive) == 0) return b;
        if (h == "*") any = b;
    }
    return any.isEmpty() ? "https://" + host : any;
}

QList<Release> parseForgejo(const QByteArray& json) {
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
        r.date = isoDate(d);
        r.notes = o["body"].toString();
        r.prerelease = o["prerelease"].toBool();
        for (const auto& av : o["assets"].toArray()) {
            const QJsonObject a = av.toObject();
            r.assets << Asset{a["name"].toString(), a["browser_download_url"].toString(), qint64(a["size"].toDouble()), {}};
        }
        out << r;
    }
    return out;
}

QList<Release> parseGitLab(const QByteArray& json) {
    static const QRegularExpression hasExt("\\.[A-Za-z0-9]{1,5}$");
    static const QRegularExpression notFile("[\\s/]");
    QList<Release> out;
    for (const auto& v : QJsonDocument::fromJson(json).array()) {
        const QJsonObject o = v.toObject();
        if (o["upcoming_release"].toBool()) continue;   // not out yet (released_at is in the future)
        Release r;
        r.tag = o["tag_name"].toString();
        r.title = o["name"].toString();
        if (r.title.isEmpty()) r.title = r.tag;
        QString d = o["released_at"].toString();
        if (d.isEmpty()) d = o["created_at"].toString();
        r.date = isoDate(d);
        r.notes = o["description"].toString();
        // assets.links only; assets.sources are the source archives.
        for (const auto& lv : o["assets"].toObject()["links"].toArray()) {
            const QJsonObject l = lv.toObject();
            Asset x;
            x.url = l["direct_asset_url"].toString();
            if (x.url.isEmpty()) x.url = l["url"].toString();
            // A link's name is free text; the picker and installers want a file name.
            x.name = l["name"].toString();
            const QString file = QUrl(x.url).fileName();
            if ((x.name.contains(notFile) || !x.name.contains(hasExt)) && file.contains(hasExt)) x.name = file;
            if (x.name.isEmpty() || x.url.isEmpty()) continue;
            r.assets << x;
        }
        out << r;
    }
    return out;
}

bool releases(const RepoRef& repo, QList<Release>& out, FetchError* err) {
    auto fail = [&](const QString& m) { if (err) err->message = m; return false; };
    if (repo.kind != SourceKind::GitLab && repo.kind != SourceKind::Forgejo)
        return fail(QStringLiteral("%1 is not a GitHub, GitLab or Forgejo site").arg(repo.host));
    const HttpResponse r = getJson(releasesUrl(repo));
    if (r.status == 0) return fail(r.error);
    if (r.status == 404) {
        if (err) err->notFound = true;
        return fail(QStringLiteral("not found on %1").arg(repo.host));
    }
    // Not flagged rateLimited: that one is GitHub's (Update All and checks say so). The message names the host.
    if (r.status == 429 || (r.status == 403 && r.headers.contains("retry-after")))
        return fail(QStringLiteral("%1's rate limit is reached; try again later").arg(repo.host));
    if (!r.ok()) return fail(QStringLiteral("%1 answered HTTP %2").arg(repo.host).arg(r.status));
    if (!QJsonDocument::fromJson(r.body).isArray()) return fail(QStringLiteral("%1 sent something unexpected").arg(repo.host));
    out = repo.kind == SourceKind::GitLab ? parseGitLab(r.body) : parseForgejo(r.body);
    return true;
}

SourceKind detect(const RepoRef& repo, FetchError* err) {
    const QString base = baseUrl(repo.host);
    // Forgejo and Gitea: {"version": "..."}. (gitlab.com sends this path to its sign-in page.)
    const HttpResponse v = getJson(base + "/api/v1/version");
    if (v.status == 200 && QJsonDocument::fromJson(v.body).object()["version"].isString()) return SourceKind::Forgejo;
    // GitLab: the project's releases, or its "404 Project Not Found".
    RepoRef g = repo;
    g.kind = SourceKind::GitLab;
    const HttpResponse p = getJson(base + "/api/v4/projects/" + gitlabPath(g) + "/releases?per_page=1");
    const QJsonDocument pd = QJsonDocument::fromJson(p.body);
    if (p.status == 200 && pd.isArray()) return SourceKind::GitLab;
    if (p.status == 404 && pd.object()["message"].toString().startsWith("404")) return SourceKind::GitLab;
    if (err) err->message = v.status == 0 && p.status == 0 ? v.error : QStringLiteral("%1 is not a GitHub, GitLab or Forgejo site").arg(repo.host);
    return SourceKind::Unknown;
}

} // namespace ftp::sources
