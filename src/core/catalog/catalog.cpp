#include "catalog.h"
#include "../jsonio.h"
#include "../sources/github.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace ftp::catalog {

QList<OwnEntry> parseOwn(const QByteArray& data) {
    QList<OwnEntry> out;
    for (const auto& v : QJsonDocument::fromJson(data).object()["apps"].toArray()) {
        const QJsonObject o = v.toObject();
        OwnEntry e;
        e.entry.config = json::configFrom(o);
        if (e.entry.config.id.isEmpty() || !GitHub::parseRepo(e.entry.config.url).valid()) continue;
        e.entry.description = o["description"].toString();
        e.entry.section = o["section"].toString();
        e.entry.origin = QStringLiteral("catalog");
        e.entry.installable = !e.entry.config.options.trackOnly;
        e.entry.checked = true;
        e.trustedInstaller = o["trustedInstaller"].toBool(false);
        for (const auto& a : o["aliases"].toArray()) e.aliases << a.toString();
        out << e;
    }
    return out;
}

QList<OwnEntry> builtIn() {
    QFile f(QStringLiteral(":/ftplus/catalog/apps.json"));
    if (!f.open(QIODevice::ReadOnly)) return {};
    return parseOwn(f.readAll());
}

std::optional<OwnEntry> builtInFor(const QString& slug) {
    static const QList<OwnEntry> own = builtIn();
    for (const auto& e : own) {
        if (GitHub::parseRepo(e.entry.config.url).slug().compare(slug, Qt::CaseInsensitive) == 0) return e;
        for (const auto& a : e.aliases) if (a.compare(slug, Qt::CaseInsensitive) == 0) return e;
    }
    return std::nullopt;
}

bool trustedByCatalog(const QString& slug) {
    const auto e = builtInFor(slug);
    return e && e->trustedInstaller;
}

QHash<QString, QString> parseHidden(const QByteArray& data) {
    QHash<QString, QString> out;
    for (const auto& v : QJsonDocument::fromJson(data).object()["hidden"].toArray()) {
        const RepoRef r = GitHub::parseRepo(v.toObject()["url"].toString());
        if (r.valid()) out.insert(r.slug().toLower(), v.toObject()["reason"].toString());
    }
    return out;
}

QHash<QString, QString> hiddenByCatalog() {
    QFile f(QStringLiteral(":/ftplus/catalog/apps.json"));
    return f.open(QIODevice::ReadOnly) ? parseHidden(f.readAll()) : QHash<QString, QString>{};
}

QHash<QString, FoundRepo> parseFound(const QByteArray& data) {
    QHash<QString, FoundRepo> out;
    for (const auto& v : QJsonDocument::fromJson(data).object()["repos"].toArray()) {
        const QJsonObject o = v.toObject();
        FoundRepo f;
        f.slug = o["repo"].toString();
        if (!GitHub::parseRepo(f.slug).valid()) continue;
        f.description = o["description"].toString();
        f.stars = o["stars"].toInt();
        f.pushed = QDateTime::fromString(o["pushed"].toString(), Qt::ISODate);
        f.checked = QDateTime::fromString(o["checked"].toString(), Qt::ISODate);
        f.installable = o["installable"].toBool();
        f.gone = o["gone"].toBool();
        out.insert(f.slug.toLower(), f);
    }
    return out;
}

QByteArray foundJson(const QHash<QString, FoundRepo>& repos, const QDateTime& searched) {
    QStringList keys = repos.keys();
    keys.sort();
    QJsonArray list;
    for (const QString& k : keys) {
        const FoundRepo& f = repos[k];
        QJsonObject o{{"repo", f.slug}, {"stars", f.stars}};
        if (f.installable) o["installable"] = true;
        if (f.gone) o["gone"] = true;
        if (!f.description.isEmpty()) o["description"] = f.description;
        if (f.pushed.isValid()) o["pushed"] = f.pushed.toUTC().toString(Qt::ISODate);
        if (f.checked.isValid()) o["checked"] = f.checked.toUTC().toString(Qt::ISODate);
        list.append(o);
    }
    QJsonObject root{{"version", 1}, {"repos", list}};
    if (searched.isValid()) root["searched"] = searched.toUTC().toString(Qt::ISODate);
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

QHash<QString, FoundRepo> foundRepos(const QString& cacheDir) {
    QHash<QString, FoundRepo> out;
    // FTPLUS_NO_SEED: tests, and making the list itself.
    QFile seed(QStringLiteral(":/ftplus/catalog/github.json"));
    if (!qEnvironmentVariableIsSet("FTPLUS_NO_SEED") && seed.open(QIODevice::ReadOnly)) out = parseFound(seed.readAll());
    QFile own(cacheDir + "/discover.json");
    if (!own.open(QIODevice::ReadOnly)) return out;
    const auto mine = parseFound(own.readAll());
    for (auto it = mine.cbegin(); it != mine.cend(); ++it) {
        const auto had = out.constFind(it.key());
        if (had == out.constEnd()) { out.insert(it.key(), *it); continue; }
        FoundRepo f = *it;
        if (!f.checked.isValid() || had->checked > f.checked) { f.checked = had->checked; f.installable = had->installable; }
        out.insert(it.key(), f);
    }
    return out;
}

QString defaultAwesomeUrl() {
    const QString env = qEnvironmentVariable("FTPLUS_AWESOME_URL");
    return env.isEmpty() ? QStringLiteral("https://raw.githubusercontent.com/kosantosbik/awesome-steam-frame/main/README.md") : env;
}

QList<CatalogEntry> parseAwesome(const QByteArray& markdown) {
    static const QRegularExpression heading("^(#{2,4})\\s+(.+?)\\s*$");
    static const QRegularExpression item("^\\s*[-*]\\s+\\[([^\\]]+)\\]\\(([^)\\s]+)\\)\\s*(?:[-:–—]\\s*)?(.*)$");
    static const QRegularExpression source("\\[[^\\]]*\\]\\((https?://(?:www\\.)?github\\.com/[^)\\s]+)\\)");
    static const QRegularExpression links("\\[([^\\]]*)\\]\\([^)]*\\)");
    // Not apps: hardware, guides, the contents list.
    static const QStringList skipTop{"table of contents", "accessories", "guides & scripts", "guides", "contributing", "license"};
    QList<CatalogEntry> out;
    QString top, section;
    QSet<QString> seen;
    for (const QString& raw : QString::fromUtf8(markdown).split('\n')) {
        const QString line = raw.trimmed().isEmpty() ? QString() : raw;
        if (auto m = heading.match(line); m.hasMatch()) {
            if (m.captured(1).size() == 2) top = m.captured(2).toLower();
            section = m.captured(2);
            continue;
        }
        if (top.isEmpty() || skipTop.contains(top)) continue;
        const auto m = item.match(line);
        if (!m.hasMatch()) continue;
        QString url = m.captured(2);
        QString text = m.captured(3);
        RepoRef repo = url.contains("github.com/") ? GitHub::parseRepo(url) : RepoRef{};
        if (url.contains("/blob/") || url.contains("/tree/")) repo = {};
        if (!repo.valid()) {
            const auto s = source.match(text);
            if (s.hasMatch()) repo = GitHub::parseRepo(s.captured(1));
        }
        if (!repo.valid() || seen.contains(repo.slug().toLower())) continue;
        seen.insert(repo.slug().toLower());
        text.replace(links, "\\1");
        CatalogEntry e;
        e.config.name = m.captured(1).trimmed();
        e.config.author = repo.owner;
        e.config.url = repo.url();
        e.config.id = repo.name.toLower();
        e.config.categories = {section};
        e.description = text.trimmed();
        e.section = section;
        e.origin = QStringLiteral("awesome-steam-frame");
        out << e;
    }
    return out;
}

} // namespace ftp::catalog
