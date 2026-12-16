// Small helpers shared by the view models. QML never sees ftp structs, only the strings/maps made here.
#pragma once
#include "../core/api.h"
#include <QVariantMap>

namespace ftp {
class JobTracker;

// The core and the job tracker, set once in main.cpp before QML loads (QML-created view models need them).
struct Services {
    static ICore* core;
    static JobTracker* jobs;
};

QString kindToString(InstallKind k);          // auto | installer | library | appimage | track
InstallKind kindFromString(const QString& s);
QString kindLabel(InstallKind k);              // user-facing
QString artKindToString(ArtKind k);
ArtKind artKindFromString(const QString& s);
QString confirmKindToString(ConfirmKind k);    // trust | asset | program | close

// The one "has update" rule: chip, count, Update All and the update-all window all use it.
bool hasUpdate(const AppConfig& c, const AppState& s);

QString iconFor(const QString& id);    // its icon in ~/.local/share/frametanium-plus/icons, as a file link; "" = none
QString newBuildText();                // the "version" of an update that kept its tag
QString relativeTime(const QDateTime& t);      // "just now", "5 min ago", "3 days ago"
QString shortDate(const QDateTime& t);         // "3 Dec 2026"
QString jobIdString(JobId id);                 // QML gets job ids as strings (no int overflow)
JobId jobIdFrom(const QString& s);

QVariantMap optionsToMap(const AppOptions& o);
AppOptions optionsFromMap(const QVariantMap& m, AppOptions base = {});
} // namespace ftp
