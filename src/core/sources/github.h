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

// One entry of github.com/<owner>/<repo>/releases.atom: the tag and when the release (or tag) last changed.
struct FeedEntry { QString tag; QString updated; };

struct FetchError {
    QString message;
    bool rateLimited = false;
    bool notFound = false;
};

class GitHub {
public:
    // apiBase: FTPLUS_GITHUB_API or https://api.github.com; webBase: FTPLUS_GITHUB_WEB or https://github.com.
    // cacheDir empty = no ETag cache (and no feed shortcut).
    GitHub(QString token, QString cacheDir, QString apiBase = {}, QString webBase = {});

    static RepoRef parseRepo(const QString& urlOrSlug);   // https://github.com/o/r[/...], github.com/o/r, o/r
    static QList<Release> parseReleases(const QByteArray& json);
    static QString defaultApiBase();
    static QString defaultWebBase();
    static void clearRateLimitBlocks();   // tests
    // Parses a releases.atom feed. False when it is not one.
    static bool parseFeed(const QByteArray& xml, QList<FeedEntry>& out);

    // Always the API (installs, resolve, rollback: they need assets and digests now).
    bool releases(const RepoRef& repo, QList<Release>& out, FetchError* err = nullptr);
    // Checks: the releases.atom feed first (github.com, not rate-limited). When every tag in it was already seen at
    // the last API fetch and nothing in it changed, the cached API answer is reused without an API call.
    // usedApi (optional) tells which way it went.
    bool releasesFeedFirst(const RepoRef& repo, QList<Release>& out, FetchError* err = nullptr, bool* usedApi = nullptr);
    bool repoInfo(const RepoRef& repo, QJsonObject& out, FetchError* err = nullptr);
    bool search(const QString& query, QList<QJsonObject>& out, FetchError* err = nullptr);

    int rateRemaining() const { return m_remaining; }
    QDateTime rateReset() const { return m_reset; }
    // Called whenever a response carries the rate-limit headers.
    std::function<void(int remaining, const QDateTime& reset)> onRateLimit;

private:
    bool getJson(const QString& path, QByteArray& body, FetchError* err);
    QString cacheBase(const QString& url) const;   // <cacheDir>/<sha1 of url>; empty without a cache
    QString m_token, m_cacheDir, m_api, m_web;
    int m_remaining = -1;
    QDateTime m_reset;
};

} // namespace ftp
