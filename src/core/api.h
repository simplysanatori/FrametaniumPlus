// The seam between the core (lane A) and the UI (lane B).
// Rules: everything that changes state, asks the user or can be cancelled is a job (JobId + signals).
// Read-only queries return QFuture<Result<T>>. All signals arrive on the GUI thread.
// Job signals are queued: none fires before the call that starts the job has returned its JobId.
// Skipped is not failed: an app the user said no to (trust, close it first, pick a download/program) or that had
// nothing to do comes back with ok = true and a message starting "skipped: " (e.g. "skipped: Foo is running").
// This holds for appFinished and for jobFinished of a one-app job. A cancelled job is ok = false, "cancelled".
// Changes to this file: lane A proposes, the overseer merges into both lanes.
#pragma once
#include "types.h"
#include <QFuture>
#include <QObject>

namespace ftp {

class ICore : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    ~ICore() override = default;
    // Stop: cancel every job and wait for the workers. The app calls it on aboutToQuit, while Qt is still whole
    // (worker threads stop getting timer events once the application object is being torn down).
    virtual void shutdown() {}

    // ---- apps (sync reads of the in-memory copy) ----
    virtual QList<AppConfig> apps() const = 0;
    virtual AppState state(const QString& id) const = 0;
    virtual UninstallPlan uninstallPlan(const QString& id) const = 0;   // what Uninstall would do
    virtual QList<JobId> runningJobs() const = 0;

    // ---- read-only queries ----
    // Add App preview: source, name, author, latest release and the asset that would be picked.
    // Also records in Discover's checks whether the repo has a Frame download.
    virtual QFuture<Result<ResolvedApp>> resolveUrl(const QString& url, const AppOptions& options) = 0;
    virtual QFuture<Result<QList<Release>>> releases(const QString& id) = 0;
    virtual QFuture<Result<QList<CatalogEntry>>> catalog(bool refresh) = 0;
    // Looks on GitHub for more Steam Frame apps (at most every 12 hours unless forced), a few at a time, and answers
    // with the whole list again.
    virtual QFuture<Result<QList<CatalogEntry>>> discoverMore(bool force) = 0;
    virtual QFuture<Result<QList<ArtCandidate>>> searchArt(const QString& id, ArtKind kind) = 0;
    virtual QFuture<Result<QList<AppConfig>>> searchGithub(const QString& query) = 0;  // owner/name autocomplete

    // ---- config changes (sync, small) ----
    virtual void addApp(const AppConfig& config) = 0;           // also adopts an existing install if found
    virtual void updateApp(const AppConfig& config) = 0;
    virtual void markUpdated(const QString& id) = 0;
    virtual Settings settings() const = 0;
    virtual void setSettings(const Settings& s) = 0;
    virtual void setGithubToken(const QString& token) = 0;      // empty clears
    virtual void setSteamGridDbKey(const QString& key) = 0;
    virtual QByteArray exportJson() const = 0;
    virtual ImportReport importJson(const QByteArray& data) = 0;   // ours, frame-updates apps.json/installed.json, Obtainium's export
    // Frame Updates, Frametanium, or an Obtainium export in ~/Downloads or ~/Documents, when they have apps we don't.
    virtual QList<OtherManager> otherManagers() const = 0;
    virtual ImportReport importFromManager(const QString& key) = 0;

    // ---- jobs ----
    virtual JobId checkAll() = 0;
    virtual JobId check(const QString& id) = 0;
    virtual JobId install(const QString& id, const QString& tag = {}) = 0;   // empty tag = latest
    virtual JobId updateAll() = 0;                                           // skips dev builds and track-only
    virtual JobId rollback(const QString& id) = 0;
    // uninstall = false only stops tracking it; deleteData also deletes the plan's data folders.
    virtual JobId removeApp(const QString& id, bool uninstall, bool deleteData = false) = 0;
    virtual JobId addToSteam(const QString& id) = 0;
    virtual JobId removeFromSteam(const QString& id) = 0;
    virtual JobId applyArt(const QString& id, const ArtCandidate& art) = 0;
    virtual void cancel(JobId job) = 0;
    // Answer a needsConfirm. answer: "yes"/"no", or the picked asset/program name.
    virtual void confirm(JobId job, const QString& answer) = 0;

signals:
    void appsChanged();
    void stateChanged(const QString& id);
    void settingsChanged();
    // One per step. percent is 0-100 (always set; the UI shows it next to the bar). With an appId it is that app's
    // own progress (also inside updateAll/checkAll); without one it is the whole job's (updateAll's check phase: 0-10).
    void jobProgress(ftp::JobId job, const QString& appId, const QString& step, int percent);
    // Per app inside a multi-app job: checkAll (every app) and updateAll (every app it installs, and "skipped: "
    // for an app that had an update before the fresh check and has none after it).
    void appFinished(ftp::JobId job, const QString& appId, bool ok, const QString& message);
    // Once per job.
    void jobFinished(ftp::JobId job, bool ok, const QString& message);
    // details always has appId. TrustInstaller {repo, scriptPath, firstLines}; PickAsset {choices (QStringList),
    // release}; PickProgram {choices (QStringList)}; CloseRunningApp {name, process} ("yes" = closed, look again).
    void needsConfirm(ftp::JobId job, ftp::ConfirmKind kind, const QVariantMap& details);
    void rateLimit(int remaining, const QDateTime& reset);
};

} // namespace ftp
