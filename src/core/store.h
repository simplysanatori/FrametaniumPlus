// Config (apps.json, settings.json, secrets) and state (state.json) on disk.
// Every write re-reads the file under StoreLock::Section and changes one entry, then writes atomically.
#pragma once
#include "paths.h"
#include "types.h"
#include <QHash>
#include <QJsonObject>
#include <functional>

namespace ftp {

class Store {
public:
    explicit Store(Paths paths) : m_paths(std::move(paths)) {}
    const Paths& paths() const { return m_paths; }

    // apps.json
    QList<AppConfig> apps() const;
    std::optional<AppConfig> app(const QString& id) const;
    bool putApp(const AppConfig& c);            // add or replace by id
    bool removeApp(const QString& id);
    QString uniqueId(const QString& wanted) const;   // wanted, wanted-2, ...

    // settings.json + secret files
    Settings settings() const;                 // has* flags filled from the files
    bool putSettings(const Settings& s);
    QString githubToken() const;               // FTPLUS_GITHUB_TOKEN env wins
    bool setGithubToken(const QString& token); // mode 600; empty removes
    QString steamGridDbKey() const;            // ours, else ~/.config/steamgriddb/api_key
    bool setSteamGridDbKey(const QString& key);

    // state.json
    QHash<QString, AppState> states() const;
    AppState state(const QString& id) const;
    bool updateState(const QString& id, const std::function<void(AppState&)>& change);
    bool removeState(const QString& id);
    // Private per-app extras that are not in the UI contract (AppImage mtime, ...).
    QJsonObject extra(const QString& id) const;
    bool updateExtra(const QString& id, const std::function<void(QJsonObject&)>& change);
    // Installer trust is per repo ("owner/name", lowercase).
    bool isTrusted(const QString& repo) const;
    bool setTrusted(const QString& repo, bool trusted);

private:
    QJsonObject readObject(const QString& path) const;
    bool writeObject(const QString& path, const QJsonObject& o, int mode = 0644) const;
    bool changeState(const std::function<void(QJsonObject&)>& change);
    Paths m_paths;
};

} // namespace ftp
