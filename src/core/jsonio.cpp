#include "jsonio.h"
#include <QJsonArray>

namespace ftp::json {

namespace {
QJsonArray arr(const QStringList& l) { return QJsonArray::fromStringList(l); }
QStringList strs(const QJsonValue& v) {
    QStringList out;
    for (const auto& x : v.toArray()) if (x.isString()) out << x.toString();
    return out;
}
QString date(const QDateTime& d) { return d.isValid() ? d.toUTC().toString(Qt::ISODate) : QString(); }
QDateTime dateFrom(const QJsonValue& v) { return QDateTime::fromString(v.toString(), Qt::ISODate); }
void putIf(QJsonObject& o, const char* k, const QString& v) { if (!v.isEmpty()) o[k] = v; }
}

QString kindName(InstallKind k) {
    switch (k) {
    case InstallKind::Installer: return "installer";
    case InstallKind::LibraryApp: return "library";
    case InstallKind::AppImage: return "appimage";
    case InstallKind::TrackOnly: return "track";
    case InstallKind::Android: return "android";
    case InstallKind::Windows: return "windows";
    case InstallKind::Auto: break;
    }
    return "auto";
}
InstallKind kindFrom(const QString& s) {
    if (s == "installer") return InstallKind::Installer;
    if (s == "library") return InstallKind::LibraryApp;
    if (s == "appimage") return InstallKind::AppImage;
    if (s == "track") return InstallKind::TrackOnly;
    if (s == "android") return InstallKind::Android;
    if (s == "windows") return InstallKind::Windows;
    return InstallKind::Auto;
}
QString artKindName(ArtKind k) {
    switch (k) {
    case ArtKind::Wide: return "wide";
    case ArtKind::Hero: return "hero";
    case ArtKind::Logo: return "logo";
    case ArtKind::Icon: return "icon";
    case ArtKind::Portrait: break;
    }
    return "portrait";
}
ArtKind artKindFrom(const QString& s) {
    if (s == "wide") return ArtKind::Wide;
    if (s == "hero") return ArtKind::Hero;
    if (s == "logo") return ArtKind::Logo;
    if (s == "icon") return ArtKind::Icon;
    return ArtKind::Portrait;
}

QJsonObject toJson(const AppOptions& o) {
    QJsonObject j;
    j["includePrereleases"] = o.includePrereleases;
    j["fallbackToOlderReleases"] = o.fallbackToOlderReleases;
    putIf(j, "assetRegex", o.assetRegex);
    putIf(j, "excludeTagsRegex", o.excludeTagsRegex);
    if (o.trackOnly) j["trackOnly"] = true;
    j["installAs"] = kindName(o.kind);
    putIf(j, "program", o.program);
    putIf(j, "installerPath", o.installerPath);
    if (!o.installerArgs.isEmpty()) j["installerArgs"] = QJsonArray::fromStringList(o.installerArgs);
    if (!o.uninstallerArgs.isEmpty()) j["uninstallerArgs"] = QJsonArray::fromStringList(o.uninstallerArgs);
    putIf(j, "installerFile", o.installerFile);
    if (!o.dataPaths.isEmpty()) j["dataPaths"] = arr(o.dataPaths);
    putIf(j, "appImagePath", o.appImagePath);
    putIf(j, "versionFile", o.versionFile);
    if (!o.processes.isEmpty()) j["processes"] = arr(o.processes);
    j["addToSteam"] = o.addToSteam;
    if (o.vrApp) j["vrApp"] = true;
    putIf(j, "note", o.note);
    return j;
}
AppOptions optionsFrom(const QJsonObject& j) {
    AppOptions o;
    o.includePrereleases = j["includePrereleases"].toBool(false);
    o.fallbackToOlderReleases = j["fallbackToOlderReleases"].toBool(true);
    o.assetRegex = j["assetRegex"].toString();
    o.excludeTagsRegex = j["excludeTagsRegex"].toString();
    o.trackOnly = j["trackOnly"].toBool(false);
    o.kind = kindFrom(j["installAs"].toString());
    o.program = j["program"].toString();
    o.installerPath = j["installerPath"].toString();
    for (const auto& v : j["installerArgs"].toArray()) o.installerArgs << v.toString();
    for (const auto& v : j["uninstallerArgs"].toArray()) o.uninstallerArgs << v.toString();
    o.installerFile = j["installerFile"].toString();
    o.dataPaths = strs(j["dataPaths"]);
    o.appImagePath = j["appImagePath"].toString();
    o.versionFile = j["versionFile"].toString();
    o.processes = strs(j["processes"]);
    o.addToSteam = j["addToSteam"].toBool(true);
    o.vrApp = j["vrApp"].toBool(false);
    o.note = j["note"].toString();
    return o;
}

QJsonObject toJson(const AppConfig& c) {
    QJsonObject j;
    j["id"] = c.id;
    j["name"] = c.name;
    putIf(j, "author", c.author);
    j["url"] = c.url;
    putIf(j, "source", c.source);
    if (!c.categories.isEmpty()) j["categories"] = arr(c.categories);
    if (c.pinned) j["pinned"] = true;
    j["options"] = toJson(c.options);
    return j;
}
AppConfig configFrom(const QJsonObject& j) {
    AppConfig c;
    c.id = j["id"].toString();
    c.name = j["name"].toString();
    c.author = j["author"].toString();
    c.url = j["url"].toString();
    c.source = j["source"].toString();
    c.categories = strs(j["categories"]);
    c.pinned = j["pinned"].toBool(false);
    c.options = optionsFrom(j["options"].toObject());
    return c;
}

QJsonObject toJson(const AppState& s) {
    QJsonObject j;
    putIf(j, "installedVersion", s.installedVersion);
    putIf(j, "installedAt", date(s.installedAt));
    if (s.devBuild) j["devBuild"] = true;
    putIf(j, "latestVersion", s.latestVersion);
    putIf(j, "latestDate", date(s.latestDate));
    if (s.updateAvailable) j["updateAvailable"] = true;
    putIf(j, "assetName", s.assetName);
    putIf(j, "assetSha256", s.assetSha256);
    if (s.verified) j["verified"] = true;
    j["kind"] = kindName(s.kind);
    putIf(j, "installPath", s.installPath);
    putIf(j, "previousVersion", s.previousVersion);
    if (s.steamAppId) j["steamAppId"] = double(*s.steamAppId);
    putIf(j, "lastCheck", date(s.lastCheck));
    putIf(j, "lastError", s.lastError);
    return j;
}
AppState stateFrom(const QJsonObject& j) {
    AppState s;
    s.installedVersion = j["installedVersion"].toString();
    s.installedAt = dateFrom(j["installedAt"]);
    s.devBuild = j["devBuild"].toBool(false);
    s.latestVersion = j["latestVersion"].toString();
    s.latestDate = dateFrom(j["latestDate"]);
    s.updateAvailable = j["updateAvailable"].toBool(false);
    s.assetName = j["assetName"].toString();
    s.assetSha256 = j["assetSha256"].toString();
    s.verified = j["verified"].toBool(false);
    s.kind = kindFrom(j["kind"].toString());
    s.installPath = j["installPath"].toString();
    s.previousVersion = j["previousVersion"].toString();
    if (j.contains("steamAppId")) {
        const double d = j["steamAppId"].toDouble(-1);
        if (d >= 0 && d <= 4294967295.0) s.steamAppId = SteamAppId(quint64(d));
    }
    s.lastCheck = dateFrom(j["lastCheck"]);
    s.lastError = j["lastError"].toString();
    return s;
}

QJsonObject toJson(const Settings& s) {
    QJsonObject j;
    j["checkOnStart"] = s.checkOnStart;
    j["prereleasesByDefault"] = s.prereleasesByDefault;
    j["addToSteamByDefault"] = s.addToSteamByDefault;
    j["fetchArtAutomatically"] = s.fetchArtAutomatically;
    j["keepPreviousVersion"] = s.keepPreviousVersion;
    j["theme"] = s.theme;
    j["background"] = s.background;
    j["textScale"] = s.textScale;
    return j;   // hasGithubToken / hasSteamGridDbKey come from the files, never stored here
}
Settings settingsFrom(const QJsonObject& j) {
    Settings s;
    s.checkOnStart = j["checkOnStart"].toBool(s.checkOnStart);
    s.prereleasesByDefault = j["prereleasesByDefault"].toBool(s.prereleasesByDefault);
    s.addToSteamByDefault = j["addToSteamByDefault"].toBool(s.addToSteamByDefault);
    s.fetchArtAutomatically = j["fetchArtAutomatically"].toBool(s.fetchArtAutomatically);
    s.keepPreviousVersion = j["keepPreviousVersion"].toBool(s.keepPreviousVersion);
    s.theme = j["theme"].toString(s.theme);
    s.background = j["background"].toString(s.background);
    s.textScale = j["textScale"].toDouble(s.textScale);
    return s;
}

QJsonObject toJson(const Release& r) {
    QJsonObject j;
    j["tag"] = r.tag;
    j["title"] = r.title;
    j["date"] = date(r.date);
    j["notes"] = r.notes;
    j["prerelease"] = r.prerelease;
    QJsonArray a;
    for (const auto& x : r.assets) a.append(QJsonObject{{"name", x.name}, {"url", x.url}, {"size", double(x.size)}, {"sha256", x.sha256}});
    j["assets"] = a;
    return j;
}
Release releaseFrom(const QJsonObject& j) {
    Release r;
    r.tag = j["tag"].toString();
    r.title = j["title"].toString();
    r.date = dateFrom(j["date"]);
    r.notes = j["notes"].toString();
    r.prerelease = j["prerelease"].toBool();
    for (const auto& v : j["assets"].toArray()) {
        const auto o = v.toObject();
        r.assets << Asset{o["name"].toString(), o["url"].toString(), qint64(o["size"].toDouble()), o["sha256"].toString()};
    }
    return r;
}

} // namespace ftp::json
