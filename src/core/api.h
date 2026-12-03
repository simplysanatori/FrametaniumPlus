// The seam between the core (lane A) and the UI (lane B).
// Rules: everything that changes state, asks the user or can be cancelled is a job (JobId + signals).
// Read-only queries return QFuture<Result<T>>. All signals arrive on the GUI thread.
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

    // ---- apps (sync reads of the in-memory copy) ----
    virtual QList<AppConfig> apps() const = 0;
    virtual AppState state(const QString& id) const = 0;
    virtual QList<JobId> runningJobs() const = 0;

    // ---- read-only queries ----
    // Add App preview: source, name, author, latest release and the asset that would be picked.
    virtual QFuture<Result<AppConfig>> resolveUrl(const QString& url, const AppOptions& options) = 0;
    virtual QFuture<Result<QList<Release>>> releases(const QString& id) = 0;
    virtual QFuture<Result<QList<CatalogEntry>>> catalog(bool refresh) = 0;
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
    virtual ImportReport importJson(const QByteArray& data) = 0;   // our format and frame-updates apps.json/installed.json

    // ---- jobs ----
    virtual JobId checkAll() = 0;
    virtual JobId check(const QString& id) = 0;
    virtual JobId install(const QString& id, const QString& tag = {}) = 0;   // empty tag = latest
    virtual JobId updateAll() = 0;                                           // skips dev builds and track-only
    virtual JobId rollback(const QString& id) = 0;
    virtual JobId removeApp(const QString& id, bool runUninstaller) = 0;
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
    // One per step. percent is 0-100 (always set; the UI shows it next to the bar).
    void jobProgress(ftp::JobId job, const QString& appId, const QString& step, int percent);
    // Per app inside a multi-app job (updateAll, checkAll).
    void appFinished(ftp::JobId job, const QString& appId, bool ok, const QString& message);
    // Once per job.
    void jobFinished(ftp::JobId job, bool ok, const QString& message);
    // details: TrustInstaller {repo, scriptPath, firstLines}; PickAsset {choices}; PickProgram {choices};
    // CloseRunningApp {name, process}.
    void needsConfirm(ftp::JobId job, ftp::ConfirmKind kind, const QVariantMap& details);
    void rateLimit(int remaining, const QDateTime& reset);
};

} // namespace ftp
