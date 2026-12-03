// In-memory stand-in for the real core so the UI can be built and tested first. Lane B owns it.
#pragma once
#include "../core/api.h"
#include <QHash>
#include <QTimer>

namespace ftp {

class FakeCore : public ICore {
    Q_OBJECT
public:
    explicit FakeCore(QObject* parent = nullptr);

    QList<AppConfig> apps() const override { return m_apps; }
    AppState state(const QString& id) const override { return m_state.value(id); }
    QList<JobId> runningJobs() const override { return m_running; }

    QFuture<Result<AppConfig>> resolveUrl(const QString& url, const AppOptions& options) override;
    QFuture<Result<QList<Release>>> releases(const QString& id) override;
    QFuture<Result<QList<CatalogEntry>>> catalog(bool refresh) override;
    QFuture<Result<QList<ArtCandidate>>> searchArt(const QString& id, ArtKind kind) override;
    QFuture<Result<QList<AppConfig>>> searchGithub(const QString& query) override;

    void addApp(const AppConfig& config) override;
    void updateApp(const AppConfig& config) override;
    void markUpdated(const QString& id) override;
    Settings settings() const override { return m_settings; }
    void setSettings(const Settings& s) override { m_settings = s; emit settingsChanged(); }
    void setGithubToken(const QString& t) override { m_settings.hasGithubToken = !t.isEmpty(); emit settingsChanged(); }
    void setSteamGridDbKey(const QString& k) override { m_settings.hasSteamGridDbKey = !k.isEmpty(); emit settingsChanged(); }
    QByteArray exportJson() const override { return "{\"apps\":[]}"; }
    ImportReport importJson(const QByteArray&) override { return {}; }

    JobId checkAll() override;
    JobId check(const QString& id) override;
    JobId install(const QString& id, const QString& tag = {}) override;
    JobId updateAll() override;
    JobId rollback(const QString& id) override;
    JobId removeApp(const QString& id, bool runUninstaller) override;
    JobId addToSteam(const QString& id) override;
    JobId removeFromSteam(const QString& id) override;
    JobId applyArt(const QString& id, const ArtCandidate& art) override;
    void cancel(JobId job) override;
    void confirm(JobId job, const QString& answer) override;

private:
    // Runs `steps` progress ticks for one app, then calls done.
    JobId fakeJob(const QString& appId, const QString& step, std::function<void()> done);
    QList<AppConfig> m_apps;
    QHash<QString, AppState> m_state;
    QList<JobId> m_running;
    Settings m_settings;
    JobId m_next = 1;
};

} // namespace ftp
