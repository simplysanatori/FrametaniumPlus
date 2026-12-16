// The real ICore: the engine on worker threads. Installs run one at a time, checks are single-flight,
// queries run in parallel, small config writes go to disk in order on their own thread.
// Signals are emitted on the thread the Core lives in (the GUI thread).
#pragma once
#include "api.h"
#include "engine.h"
#include <QHash>
#include <QMutex>
#include <QThreadPool>
#include <QWaitCondition>
#include <atomic>
#include <memory>

namespace ftp {

class Core : public ICore {
    Q_OBJECT
public:
    explicit Core(QObject* parent = nullptr, const Paths& paths = Paths::fromEnvironment());
    ~Core() override;
    void shutdown() override;

    QList<AppConfig> apps() const override { return m_apps; }
    AppState state(const QString& id) const override { return m_states.value(id); }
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
    void setSettings(const Settings& s) override;
    void setGithubToken(const QString& token) override;
    void setSteamGridDbKey(const QString& key) override;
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

    Engine& engine() { return *m_engine; }
    // Blocks until every job and write is done (tests, CLI exit).
    void waitForIdle();

private:
    struct Job {
        JobId id = 0;
        QString appId;
        std::atomic<bool> cancelled{false};
        QMutex m;
        QWaitCondition cv;
        std::optional<QString> answer;
    };
    using Work = std::function<Outcome(const std::shared_ptr<Job>&, const JobContext&)>;
    JobId startJob(QThreadPool& pool, const QString& appId, Work work);
    JobContext contextFor(const std::shared_ptr<Job>& job);
    void persist(std::function<void(Store&)> write);
    void reload();
    void reloadState(const QString& id);
    template <typename T> QFuture<Result<T>> query(std::function<Result<T>()> f);
    void post(std::function<void()> f);

    std::unique_ptr<Engine> m_engine;
    std::unique_ptr<class SteamLibrary> m_steam;
    QThreadPool m_installPool, m_checkPool, m_queryPool;
    mutable QThreadPool m_persistPool;
    QList<AppConfig> m_apps;
    QHash<QString, AppState> m_states;
    Settings m_settings;
    QHash<JobId, std::shared_ptr<Job>> m_jobs;   // GUI thread only
    std::atomic<JobId> m_next{1};
    std::atomic<int> m_jobsWaiting{0};   // queued or running: looking for more apps makes way for them
    std::atomic<bool> m_closing{false};
    JobId m_checkAllJob = 0;
    int m_pendingWrites = 0;
    bool m_reloadWanted = false;
};

} // namespace ftp
