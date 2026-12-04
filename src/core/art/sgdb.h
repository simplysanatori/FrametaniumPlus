// SteamGridDB: search a game by name, list art by kind. nsfw and humor off, PNG/JPEG only (Steam takes those).
// The key only goes to the API base; art files are fetched without it.
#pragma once
#include "../types.h"

namespace ftp {

class SteamGridDb {
public:
    explicit SteamGridDb(QString key, QString apiBase = {});   // FTPLUS_SGDB_API or the real API
    // The best match for the name. With sureOnly, only a result whose words are all in the name and cover at
    // least half of its own words (not "vr", "steam", "frame"...): "Chromium" for chromium-webxr-steam-frame,
    // never "Chromium Man Clicker".
    bool searchGame(const QString& name, int& gameId, QString* error, bool sureOnly = false);
    static bool sureMatch(const QString& appName, const QString& resultName);
    bool art(int gameId, ArtKind kind, QList<ArtCandidate>& out, QString* error);
    static QString pathFor(int gameId, ArtKind kind);          // the request path with its filters
    static QList<ArtCandidate> parseArt(const QByteArray& json, ArtKind kind);

private:
    bool get(const QString& path, QByteArray& body, QString* error);
    QString m_key, m_api;
};

} // namespace ftp
