// The synchronous core: check, install, roll back, remove, adopt, import. No threads here;
// Core runs these on worker threads and turns the callbacks into signals.
#pragma once
#include "paths.h"
#include "sources/github.h"
#include "sources/source.h"
#include "store.h"
#include "types.h"
#include <functional>

namespace ftp {

class SteamLibrary;

struct JobContext {
    std::function<void(const QString& appId, const QString& step, int percent)> progress;
    // Blocks until answered. Missing = "no".
    std::function<QString(ConfirmKind, const QVariantMap&)> confirm;
    std::function<bool()> cancelled;
    std::function<void(int remaining, const QDateTime& reset)> rateLimit;

    void step(const QString& id, const QString& s, int pc) const { if (progress) progress(id, s, qBound(0, pc, 100)); }
    // details get the appId (the UI needs it inside multi-app jobs).
    QString ask(const QString& appId, ConfirmKind k, QVariantMap d) const {
        d.insert(QStringLiteral("appId"), appId);
        return confirm ? confirm(k, d) : QStringLiteral("no");
    }
    bool stop() const { return cancelled && cancelled(); }
};

struct Outcome {
    bool ok = false;
    QString message;
    bool rateLimited = false;
    bool cancelled = false;
    bool skipped = false;      // the user said no to a question, or nothing to do: not an error (api.h "skipped: ")
    static Outcome good(const QString& m = {}) { return {true, m}; }
    static Outcome bad(const QString& m) { return {false, m}; }
    static Outcome skip(const QString& m) { Outcome o{false, m}; o.skipped = true; return o; }
    // What the signals carry: skipped counts as ok, with "skipped: " in front of the message.
    bool reportOk() const { return ok || skipped; }
    QString reportMessage() const { return skipped ? QStringLiteral("skipped: ") + message : message; }
};

class Engine {
public:
    explicit Engine(Paths paths);
    Store& store() { return m_store; }
    const Paths& paths() const { return m_store.paths(); }
    GitHub github() const;
    // Steam is optional (tests leave it unset; Core sets the CEF one).
    void setSteam(SteamLibrary* steam) { m_steam = steam; }
    SteamLibrary* steam() const { return m_steam; }

    // ---- queries ----
    Result<ResolvedApp> resolve(const QString& url, const AppOptions& options);
    Result<QList<Release>> releases(const QString& id);
    Result<QList<AppConfig>> searchGithub(const QString& query);
    Result<QList<CatalogEntry>> catalog(bool refresh);
    // Searches GitHub for Steam Frame repos and looks at the releases of the ones not known yet. Without a token it
    // asks for a few per run and leaves most of the hourly limit to update checks. stop: something else wants GitHub.
    void discoverMore(bool force, const std::function<bool()>& stop = {});
    Result<QList<ArtCandidate>> searchArt(const QString& id, ArtKind kind, bool sureOnly = false);

    // ---- jobs ----
    Outcome check(const QString& id, const JobContext& ctx);
    Outcome install(const QString& id, const QString& tag, const JobContext& ctx);
    Outcome rollback(const QString& id, const JobContext& ctx);
    // uninstall = false: only stops tracking it. deleteData also deletes the plan's data folders.
    Outcome remove(const QString& id, bool uninstall, const JobContext& ctx, bool deleteData = false);
    UninstallPlan uninstallPlan(const QString& id) const;
    QString keptUninstallerDir(const QString& id) const;
    void keepUninstaller(const QString& id, const QString& root);
    bool ownedPath(const QString& path) const;   // one Uninstall may delete
    Outcome addToSteam(const QString& id, const JobContext& ctx);
    Outcome removeFromSteam(const QString& id, const JobContext& ctx);
    // Downloads the art (png/jpeg only) and puts it on the app's Steam entry; icons go to icons/<id>.<ext>.
    Outcome applyArt(const QString& id, const ArtCandidate& art, const JobContext& ctx);
    Outcome applyArtData(const QString& id, ArtKind kind, const QByteArray& data);
    QStringList updatable() const;   // what Update All installs: update available, not a dev build, not track only

    // ---- adoption, import/export ----
    struct Installed { QString version; QString how; };
    Installed detectInstalled(const AppConfig& app, const AppState& st, const QList<Release>& releases);
    QByteArray exportJson() const;
    ImportReport importJson(const QByteArray& data);
    ImportReport importFrameUpdates(const QByteArray& appsJson, const QByteArray& installedJson = {});
    // The frame-updates files in their usual places (~/.config/frame-updates/apps.json, ~/.local/share/...).
    ImportReport importFrameUpdatesFromDisk();
    // Cogential's Frametanium: its built-in catalog, the user's catalog.json and installed.json.
    ImportReport importFrametanium(const QByteArray& builtinJson, const QByteArray& userJson, const QByteArray& installedJson);
    // Obtainium's Settings → Export file: GitHub, GitLab and Codeberg apps only.
    ImportReport importObtainium(const QByteArray& exportJson);
    QList<OtherManager> otherManagers() const;
    ImportReport importFromManager(const QString& key);

    // ---- helpers ----
    static bool isSelf(const AppConfig& app);   // Frametanium Plus in its own list
    // The installed copy keeps itself in the list, so it updates like any app. Not the Dev copy, not a build folder,
    // and not again once the user took it off.
    void trackSelf(const QString& programDir);
    QString appDir(const QString& id) const { return paths().applications + "/" + id; }
    QString programPath(const AppConfig& app, const AppState& st, const QString& assetName = {}) const;
    bool oneFile(const QString& id, const AppState& st) const;   // installed as one file (rollback swaps .old)
    // Steam keeps a Proton or Lepton app's own data (prefix, Android container) under compatdata/<appid>.
    QString compatDataDir(SteamAppId appid) const;
    QStringList watchPaths(const AppConfig& app, const AppState& st) const;
    void log(const QString& id, const QString& line) const;
    QString logFile(const QString& id) const;
    int installerTimeoutMs = 15 * 60 * 1000;

private:
    Outcome fail(const QString& id, const QString& msg, bool setError = true);
    Outcome installLocked(const AppConfig& app, const QString& tag, const JobContext& ctx);
    Outcome steamAfterInstall(const AppConfig& app, const JobContext& ctx);
    void autoArt(const AppConfig& app, const JobContext& ctx);   // top SteamGridDB result per kind, once
    void rememberInstallable(const QString& slug, bool installable);
    // Releases from wherever the repo lives (a host not known yet is asked first). check: GitHub reads its feed first.
    bool fetchReleases(RepoRef repo, QList<Release>& out, FetchError* err, bool check, const JobContext* ctx = nullptr);
    Store m_store;
    SteamLibrary* m_steam = nullptr;
};

QString globToRegex(const QString& glob);   // fnmatch -> anchored regex

} // namespace ftp
