// SteamLibrary through Steam's CEF port. Every script starts with /*op*/ and takes one JSON object `a`
// (strings are never pasted into the JavaScript any other way).
#pragma once
#include "steam.h"
#include <QJsonObject>

namespace ftp {

class CefSteam : public SteamLibrary {
public:
    explicit CefSteam(int port = -1, int settleMs = 500);   // -1 = STEAM_CEF_PORT or 8080

    bool ensureShortcut(const QString& name, const QString& exe, const QString& startDir, bool vr, SteamAppId& appid,
                        QString* error, std::optional<SteamAppId> known = {}) override;
    std::optional<SteamAppId> findShortcut(const QString& exe, const QString& name, QString* error,
                                           std::optional<SteamAppId> known = {}) override;
    bool removeShortcut(SteamAppId appid, QString* error) override;
    bool setArtwork(SteamAppId appid, ArtKind kind, const QByteArray& data, const QString& mime, QString* error) override;
    bool setIcon(SteamAppId appid, const QString& iconPath, QString* error) override;
    std::optional<QList<CompatTool>> compatTools(SteamAppId appid, QString* error) override;
    bool setCompatTool(SteamAppId appid, const QString& tool, const QString& launchOptions, QString* error) override;

    // The scripts (unit-tested).
    static QString script(const char* op, const QJsonObject& args);
    static int artKindNumber(ArtKind k);   // 0 portrait, 1 hero, 2 logo, 3 wide; -1 icon

private:
    QJsonValue run(const char* op, const QJsonObject& args, QString* error, bool* ok);
    int m_port, m_settleMs;
};

} // namespace ftp
