// Where an app's releases live: GitHub, GitLab or Forgejo/Gitea (Codeberg, Eden). Links in, Release/Asset out.
// GitLab and Forgejo are public repos only: no token ever goes to them.
#pragma once
#include "../types.h"

namespace ftp {

enum class SourceKind { GitHub, GitLab, Forgejo, Unknown };

struct RepoRef {
    QString owner, name;                       // GitLab: owner is the group path (group/sub)
    QString host = QStringLiteral("github.com");
    SourceKind kind = SourceKind::GitHub;
    QString slug() const { return owner + "/" + name; }
    QString url() const { return "https://" + host + "/" + slug(); }
    bool valid() const { return !owner.isEmpty() && !name.isEmpty(); }
    // Who it is for trust, Discover and "already added": the plain slug on GitHub, host/slug elsewhere.
    QString key() const { return kind == SourceKind::GitHub ? slug() : host + "/" + slug(); }
    QString site() const { return kind == SourceKind::GitHub ? QStringLiteral("GitHub") : host; }   // for messages
};

struct FetchError {
    QString message;
    bool rateLimited = false;
    bool notFound = false;
};

namespace sources {

QString kindName(SourceKind k);              // github | gitlab | forgejo; "" for Unknown
SourceKind kindFrom(const QString& name);    // Unknown for anything else
// https://host/owner/name[/...], host/owner/name, owner/name (GitHub). GitLab paths end at "/-/".
// Hosts it doesn't know come back Unknown with the whole path; withKind trims it once the kind is known.
RepoRef parse(const QString& link);
RepoRef withKind(RepoRef r, SourceKind k);   // an Unknown host only: Forgejo keeps the first two path parts, GitLab all
RepoRef repoOf(const AppConfig& app);        // the link, with the kind stored in the config when there is one
// https://<host>, or what FTPLUS_HOST_BASE maps it to: "host=http://127.0.0.1:1234,*=http://127.0.0.1:1".
QString baseUrl(const QString& host);

QList<Release> parseForgejo(const QByteArray& json);
QList<Release> parseGitLab(const QByteArray& json);
// GitLab or Forgejo releases, newest first (not GitHub: that is GitHub::releases).
bool releases(const RepoRef& repo, QList<Release>& out, FetchError* err = nullptr);
// An unknown host: Forgejo/Gitea when /api/v1/version answers, else GitLab when its project API does. Read-only.
SourceKind detect(const RepoRef& repo, FetchError* err = nullptr);

} // namespace sources
} // namespace ftp
