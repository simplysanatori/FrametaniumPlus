// Discover: our catalog (catalog/apps.json, built in) and the awesome-steam-frame list.
#pragma once
#include "../types.h"
#include <QHash>

namespace ftp::catalog {

struct OwnEntry {
    CatalogEntry entry;
    bool trustedInstaller = false;   // our own apps: their installers run without the review
    QStringList aliases;             // old owner/name slugs (renamed repos)
};

QList<OwnEntry> parseOwn(const QByteArray& json);
QList<OwnEntry> builtIn();                          // the copy built into the binary
bool trustedByCatalog(const QString& slug);         // built-in entries only (old slugs too)
// Repos Discover never shows (superseded builds), lowercase slug -> public reason.
QHash<QString, QString> parseHidden(const QByteArray& json);
QHash<QString, QString> hiddenByCatalog();
// The built-in entry for a repo, by its slug or an old one.
std::optional<OwnEntry> builtInFor(const QString& slug);
// "- [Name](https://github.com/o/r) - text" lines under ##/### headings. Non-GitHub links use a
// [Source](github link) in the text when there is one; others are skipped. Hardware and guides are skipped.
QList<CatalogEntry> parseAwesome(const QByteArray& markdown);
// A repo found by searching GitHub, with what its releases said. The app ships a list (catalog/github.json) and adds to
// it in <cache>/discover.json; the newer answer counts.
struct FoundRepo {
    QString slug;
    QString description;
    int stars = 0;
    QDateTime pushed, checked;   // checked: not valid = its releases weren't looked at yet
    bool installable = false;
    bool gone = false;           // archived or a fork
};
inline constexpr const char* kGithubSection = "More on GitHub";
QHash<QString, FoundRepo> parseFound(const QByteArray& json);                     // by lowercase slug
QByteArray foundJson(const QHash<QString, FoundRepo>& repos, const QDateTime& searched);
QHash<QString, FoundRepo> foundRepos(const QString& cacheDir);
QString defaultAwesomeUrl();                        // FTPLUS_AWESOME_URL or the raw README on GitHub

} // namespace ftp::catalog
