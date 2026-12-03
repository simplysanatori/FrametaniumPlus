// JSON for the plain types (apps.json, state.json, settings.json, export).
#pragma once
#include "types.h"
#include <QJsonObject>

namespace ftp::json {

QString kindName(InstallKind k);           // auto | installer | library | appimage | track
InstallKind kindFrom(const QString& s);
QString artKindName(ArtKind k);
ArtKind artKindFrom(const QString& s);

QJsonObject toJson(const AppOptions& o);
AppOptions optionsFrom(const QJsonObject& j);
QJsonObject toJson(const AppConfig& c);
AppConfig configFrom(const QJsonObject& j);
QJsonObject toJson(const AppState& s);
AppState stateFrom(const QJsonObject& j);
QJsonObject toJson(const Settings& s);
Settings settingsFrom(const QJsonObject& j);
QJsonObject toJson(const Release& r);
Release releaseFrom(const QJsonObject& j);    // our own format (not GitHub's)

} // namespace ftp::json
