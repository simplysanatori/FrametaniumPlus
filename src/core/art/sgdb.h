// SteamGridDB: search a game by name, list art by kind. nsfw and humor off, PNG/JPEG only (Steam takes those).
// The key only goes to the API base; art files are fetched without it.
#pragma once
#include "../types.h"

namespace ftp {

class SteamGridDb {
public:
    explicit SteamGridDb(QString key, QString apiBase = {});   // FTPLUS_SGDB_API or the real API
    bool searchGame(const QString& name, int& gameId, QString* error);
    bool art(int gameId, ArtKind kind, QList<ArtCandidate>& out, QString* error);
    static QString pathFor(int gameId, ArtKind kind);          // the request path with its filters
    static QList<ArtCandidate> parseArt(const QByteArray& json, ArtKind kind);

private:
    bool get(const QString& path, QByteArray& body, QString* error);
    QString m_key, m_api;
};

} // namespace ftp
