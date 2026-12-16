// In-memory stand-in for the real core so the UI can be built and tested first. Lane B owns it.
// Scenario (see the constructor): an up-to-date installer app with a Steam entry, an update that asks to close
// the running app, a dev build, a slow AppImage update (FTPLUS_FAKE_FAIL=1 makes it fail), an app whose install fails, a library app that asks for
// the asset and the program, an untrusted installer and a track-only app.
#pragma once
#include "../core/api.h"
#include <QHash>
#include <QSet>
#include <QTimer>
#include <functional>

namespace ftp {

class FakeCore : public ICore {
    Q_OBJECT
public:
    explicit FakeCore(QObject* parent = nullptr);

    QList<AppConfig> apps() const override { return m_apps; }
    AppState state(const QString& id) const override { return m_state.value(id); }
    QList<JobId> runningJobs() const override { return m_jobs.keys(); }

    QFuture<Result<ResolvedApp>> resolveUrl(const QString& url, const AppOptions& options) override;
    QFuture<Result<QList<Release>>> releases(const QString& id) override;
    QFuture<Result<QList<CatalogEntry>>> catalog(bool refresh) override;
    QFuture<Result<QList<CatalogEntry>>> discoverMore(bool force) override;
    QFuture<Result<QList<ArtCandidate>>> searchArt(const QString& id, ArtKind kind) override;
    QFuture<Result<QList<AppConfig>>> searchGithub(const QString& query) override;

    void addApp(const AppConfig& config) override;
    void updateApp(const AppConfig& config) override;
    void markUpdated(const QString& id) override;
    Settings settings() const override { return m_settings; }
    void setSettings(const Settings& s) override { m_settings = s; emit settingsChanged(); }
    void setGithubToken(const QString& t) override { m_settings.hasGithubToken = !t.isEmpty(); emit settingsChanged(); }
    void setSteamGridDbKey(const QString& k) override { m_settings.hasSteamGridDbKey = !k.isEmpty(); emit settingsChanged(); }
    QByteArray exportJson() const override;
    ImportReport importJson(const QByteArray& data) override;
    QList<OtherManager> otherManagers() const override;
    ImportReport importFromManager(const QString& key) override;

    JobId checkAll() override;
    JobId check(const QString& id) override;
    JobId install(const QString& id, const QString& tag = {}) override;
    JobId updateAll() override;
    JobId rollback(const QString& id) override;
    JobId removeApp(const QString& id, bool uninstall, bool deleteData = false) override;
    UninstallPlan uninstallPlan(const QString& id) const override;
    JobId addToSteam(const QString& id) override;
    JobId removeFromSteam(const QString& id) override;
    JobId applyArt(const QString& id, const ArtCandidate& art) override;
    void cancel(JobId job) override;
    void confirm(JobId job, const QString& answer) override;

private:
    // A fake job is a list of stages run one after another on a timer.
    struct Stage {
        QString appId;
        QString step;                     // progress step text
        int ticks = 0;                    // progress ticks (0 = no progress, e.g. a confirm or an action)
        int tickMs = 120;
        std::function<bool(QString& error)> action;   // run when the stage is reached; false = job fails
        std::optional<ConfirmKind> confirm;
        QVariantMap details;
        std::function<void(const QString& answer)> onAnswer;
        bool appDone = false;             // emit appFinished(appId) after this stage
    };
    struct Job {
        QList<Stage> stages;
        int index = 0;
        int tick = 0;
        bool waiting = false;
        QTimer* timer = nullptr;
        int failures = 0;
        bool multi = false;               // more than one app (checkAll, updateAll)
    };
    void skipApp(Job& j, JobId id, const QString& appId, const QString& error);
    JobId startJob(QList<Stage> stages);
    void advance(JobId id);
    void finishJob(JobId id, bool ok, const QString& message);
    QList<Stage> installStages(const QString& id, const QString& tag);
    bool hasUpdate(const QString& id) const;
    QString nameOf(const QString& id) const;

    QList<AppConfig> m_apps;
    QList<AppConfig> m_parked;            // FTPLUS_FAKE_EMPTY: what an import brings back
    QList<OtherManager> m_others;
    QHash<QString, AppState> m_state;
    QHash<JobId, Job> m_jobs;
    QSet<QString> m_trusted;
    QSet<QString> m_running;              // apps that are "running" (asks to close them before updating)
    Settings m_settings;
    JobId m_next = 1;
};

} // namespace ftp
