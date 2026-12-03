// GitHub releases with an ETag cache, the rate limit and an optional token.
// The token only goes to the API base (api.github.com); downloads never get it.
#pragma once
#include "../types.h"
#include <QDateTime>
#include <QJsonObject>
#include <functional>

namespace ftp {

struct RepoRef {
    QString owner, name;
    QString slug() const { return owner + "/" + name; }
    QString url() const { return "https://github.com/" + slug(); }
    bool valid() const { return !owner.isEmpty() && !name.isEmpty(); }
};

struct FetchError {
    QString message;
    bool rateLimited = false;
    bool notFound = false;
};

class GitHub {
public:
    // apiBase: FTPLUS_GITHUB_API or https://api.github.com. cacheDir empty = no ETag cache.
    GitHub(QString token, QString cacheDir, QString apiBase = {});

    static RepoRef parseRepo(const QString& urlOrSlug);   // https://github.com/o/r[/...], github.com/o/r, o/r
    static QList<Release> parseReleases(const QByteArray& json);
    static QString defaultApiBase();

    bool releases(const RepoRef& repo, QList<Release>& out, FetchError* err = nullptr);
    bool repoInfo(const RepoRef& repo, QJsonObject& out, FetchError* err = nullptr);
    bool search(const QString& query, QList<QJsonObject>& out, FetchError* err = nullptr);

    int rateRemaining() const { return m_remaining; }
    QDateTime rateReset() const { return m_reset; }
    // Called whenever a response carries the rate-limit headers.
    std::function<void(int remaining, const QDateTime& reset)> onRateLimit;

private:
    bool getJson(const QString& path, QByteArray& body, FetchError* err);
    QString m_token, m_cacheDir, m_api;
    int m_remaining = -1;
    QDateTime m_reset;
};

} // namespace ftp
