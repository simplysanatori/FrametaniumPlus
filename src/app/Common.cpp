#include "Common.h"
#include <QUrl>
#include <QFileInfo>
#include <QDir>
#include <QCoreApplication>
#include <QLocale>

namespace ftp {

ICore* Services::core = nullptr;
JobTracker* Services::jobs = nullptr;

QString kindToString(InstallKind k) {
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

InstallKind kindFromString(const QString& s) {
    if (s == "installer") return InstallKind::Installer;
    if (s == "library") return InstallKind::LibraryApp;
    if (s == "appimage") return InstallKind::AppImage;
    if (s == "track") return InstallKind::TrackOnly;
    if (s == "android") return InstallKind::Android;
    if (s == "windows") return InstallKind::Windows;
    return InstallKind::Auto;
}

QString kindLabel(InstallKind k) {
    switch (k) {
    case InstallKind::Installer: return QCoreApplication::translate("ftp", "Its installer");
    case InstallKind::LibraryApp: return QCoreApplication::translate("ftp", "Library app");
    case InstallKind::AppImage: return QCoreApplication::translate("ftp", "AppImage");
    case InstallKind::TrackOnly: return QCoreApplication::translate("ftp", "Track only");
    case InstallKind::Android: return QCoreApplication::translate("ftp", "Android app (Lepton)");
    case InstallKind::Windows: return QCoreApplication::translate("ftp", "Windows (Proton)");
    case InstallKind::Auto: break;
    }
    return QCoreApplication::translate("ftp", "Auto");
}

QString artKindToString(ArtKind k) {
    switch (k) {
    case ArtKind::Portrait: return "portrait";
    case ArtKind::Wide: return "wide";
    case ArtKind::Hero: return "hero";
    case ArtKind::Logo: return "logo";
    case ArtKind::Icon: return "icon";
    }
    return "portrait";
}

ArtKind artKindFromString(const QString& s) {
    if (s == "wide") return ArtKind::Wide;
    if (s == "hero") return ArtKind::Hero;
    if (s == "logo") return ArtKind::Logo;
    if (s == "icon") return ArtKind::Icon;
    return ArtKind::Portrait;
}

QString confirmKindToString(ConfirmKind k) {
    switch (k) {
    case ConfirmKind::TrustInstaller: return "trust";
    case ConfirmKind::PickAsset: return "asset";
    case ConfirmKind::PickProgram: return "program";
    case ConfirmKind::CloseRunningApp: return "close";
    }
    return "trust";
}

bool hasUpdate(const AppConfig& c, const AppState& s) {
    return s.updateAvailable && !s.devBuild && !c.options.trackOnly && !s.installedVersion.isEmpty();
}

QString iconFor(const QString& id) {
    const QString path = QDir::homePath() + "/.local/share/frametanium-plus/icons/" + id + ".png";
    return QFileInfo::exists(path) ? QUrl::fromLocalFile(path).toString() : QString();
}

QString newBuildText() { return QCoreApplication::translate("ftp", "a new build"); }

QString relativeTime(const QDateTime& t) {
    if (!t.isValid()) return QCoreApplication::translate("ftp", "never");
    const qint64 secs = t.secsTo(QDateTime::currentDateTime());
    if (secs < 60) return QCoreApplication::translate("ftp", "just now");
    if (secs < 3600) return QCoreApplication::translate("ftp", "%1 min ago").arg(secs / 60);
    if (secs < 7200) return QCoreApplication::translate("ftp", "1 hour ago");
    if (secs < 86400) return QCoreApplication::translate("ftp", "%1 hours ago").arg(secs / 3600);
    if (secs < 172800) return QCoreApplication::translate("ftp", "yesterday");
    return QCoreApplication::translate("ftp", "%1 days ago").arg(secs / 86400);
}

QString shortDate(const QDateTime& t) {
    if (!t.isValid()) return {};
    return QLocale().toString(t.date(), "d MMM yyyy");
}

QString jobIdString(JobId id) { return QString::number(id); }
JobId jobIdFrom(const QString& s) { return s.toULongLong(); }

QVariantMap optionsToMap(const AppOptions& o) {
    return {
        {"includePrereleases", o.includePrereleases},
        {"fallbackToOlderReleases", o.fallbackToOlderReleases},
        {"assetRegex", o.assetRegex},
        {"excludeTagsRegex", o.excludeTagsRegex},
        {"trackOnly", o.trackOnly},
        {"kind", kindToString(o.kind)},
        {"program", o.program},
        {"processes", o.processes.join(", ")},
        {"addToSteam", o.addToSteam},
        {"vrApp", o.vrApp},
        {"note", o.note},
    };
}

AppOptions optionsFromMap(const QVariantMap& m, AppOptions o) {
    if (m.contains("includePrereleases")) o.includePrereleases = m["includePrereleases"].toBool();
    if (m.contains("fallbackToOlderReleases")) o.fallbackToOlderReleases = m["fallbackToOlderReleases"].toBool();
    if (m.contains("assetRegex")) o.assetRegex = m["assetRegex"].toString().trimmed();
    if (m.contains("excludeTagsRegex")) o.excludeTagsRegex = m["excludeTagsRegex"].toString().trimmed();
    if (m.contains("trackOnly")) o.trackOnly = m["trackOnly"].toBool();
    if (m.contains("kind")) o.kind = kindFromString(m["kind"].toString());
    if (m.contains("program")) o.program = m["program"].toString().trimmed();
    if (m.contains("processes")) {
        o.processes.clear();
        for (auto p : m["processes"].toString().split(',', Qt::SkipEmptyParts)) if (!(p = p.trimmed()).isEmpty()) o.processes << p;
    }
    if (m.contains("addToSteam")) o.addToSteam = m["addToSteam"].toBool();
    if (m.contains("vrApp")) o.vrApp = m["vrApp"].toBool();
    return o;
}

} // namespace ftp
