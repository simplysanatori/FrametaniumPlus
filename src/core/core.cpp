#include "core.h"
#include "http.h"
#include "steam/cefsteam.h"
#include <QCoreApplication>
#include <QPromise>
#include <QThread>

namespace ftp {

Core::Core(QObject* parent, const Paths& paths) : ICore(parent), m_engine(std::make_unique<Engine>(paths)) {
    m_installPool.setMaxThreadCount(1);
    m_checkPool.setMaxThreadCount(1);
    m_persistPool.setMaxThreadCount(1);
    m_queryPool.setMaxThreadCount(4);
    m_steam = std::make_unique<CefSteam>();
    m_engine->setSteam(m_steam.get());
    m_engine->trackSelf(QCoreApplication::applicationDirPath());
    reload();
}

Core::~Core() { shutdown(); }

void Core::shutdown() {
    m_closing = true;
    for (const auto& j : m_jobs) { j->cancelled = true; j->cv.wakeAll(); }
    waitForIdle();
}

void Core::waitForIdle() {
    m_persistPool.waitForDone();
    m_checkPool.waitForDone();
    m_installPool.waitForDone();
    m_queryPool.waitForDone();
}

void Core::post(std::function<void()> f) {
    QMetaObject::invokeMethod(this, std::move(f), Qt::QueuedConnection);
}

void Core::reload() {
    if (m_pendingWrites > 0) { m_reloadWanted = true; return; }
    m_apps = m_engine->store().apps();
    m_states = m_engine->store().states();
    m_settings = m_engine->store().settings();
}

void Core::reloadState(const QString& id) {
    m_states.insert(id, m_engine->store().state(id));
    emit stateChanged(id);
}

void Core::persist(std::function<void(Store&)> write) {
    m_pendingWrites++;
    Engine* e = m_engine.get();
    m_persistPool.start([this, e, write] {
        write(e->store());
        post([this] {
            if (--m_pendingWrites == 0 && m_reloadWanted) {
                m_reloadWanted = false;
                reload();
                emit appsChanged();
            }
        });
    });
}

template <typename T> QFuture<Result<T>> Core::query(std::function<Result<T>()> f) {
    auto promise = std::make_shared<QPromise<Result<T>>>();
    QFuture<Result<T>> fut = promise->future();
    promise->start();
    m_queryPool.start([promise, f] {
        promise->addResult(f());
        promise->finish();
    });
    return fut;
}

// ---- queries ----

QFuture<Result<ResolvedApp>> Core::resolveUrl(const QString& url, const AppOptions& options) {
    Engine* e = m_engine.get();
    return query<ResolvedApp>([e, url, options] { return e->resolve(url, options); });
}

QFuture<Result<QList<Release>>> Core::releases(const QString& id) {
    Engine* e = m_engine.get();
    return query<QList<Release>>([e, id] { return e->releases(id); });
}

QFuture<Result<QList<CatalogEntry>>> Core::catalog(bool refresh) {
    Engine* e = m_engine.get();
    return query<QList<CatalogEntry>>([e, refresh] { return e->catalog(refresh); });
}

QFuture<Result<QList<CatalogEntry>>> Core::discoverMore(bool force) {
    Engine* e = m_engine.get();
    return query<QList<CatalogEntry>>([this, e, force] {
        // Checks and installs go first: it waits while one runs.
        e->discoverMore(force, [this] {
            while (m_jobsWaiting.load() > 0 && !m_closing.load()) QThread::msleep(100);
            return m_closing.load();
        });
        return e->catalog(false);
    });
}

QFuture<Result<QList<ArtCandidate>>> Core::searchArt(const QString& id, ArtKind kind) {
    Engine* e = m_engine.get();
    return query<QList<ArtCandidate>>([e, id, kind] { return e->searchArt(id, kind); });
}

QFuture<Result<QList<AppConfig>>> Core::searchGithub(const QString& q) {
    Engine* e = m_engine.get();
    return query<QList<AppConfig>>([e, q] { return e->searchGithub(q); });
}

// ---- config ----

void Core::addApp(const AppConfig& in) {
    AppConfig c = in;
    if (c.id.isEmpty()) c.id = m_engine->store().uniqueId(c.name.isEmpty() ? sources::parse(c.url).name : c.name);
    if (c.name.isEmpty()) c.name = c.id;
    bool replaced = false;
    for (auto& a : m_apps) if (a.id == c.id) { a = c; replaced = true; }
    if (!replaced) m_apps << c;
    persist([c](Store& s) { s.putApp(c); });
    emit appsChanged();
    check(c.id);   // adopts an existing install
}

void Core::updateApp(const AppConfig& c) {
    for (auto& a : m_apps) if (a.id == c.id) a = c;
    persist([c](Store& s) { s.putApp(c); });
    emit appsChanged();
}

void Core::markUpdated(const QString& id) {
    AppState& st = m_states[id];
    if (!st.latestVersion.isEmpty()) st.installedVersion = st.latestVersion;
    st.updateAvailable = false;
    const QString v = st.installedVersion;
    persist([id, v](Store& s) {
        s.updateState(id, [&](AppState& x) { if (!v.isEmpty()) x.installedVersion = v; x.updateAvailable = false; x.devBuild = false; });
    });
    emit stateChanged(id);
}

void Core::setSettings(const Settings& s) {
    const bool tok = m_settings.hasGithubToken, key = m_settings.hasSteamGridDbKey;
    m_settings = s;
    m_settings.hasGithubToken = tok;
    m_settings.hasSteamGridDbKey = key;
    persist([s](Store& st) { st.putSettings(s); });
    emit settingsChanged();
}

void Core::setGithubToken(const QString& token) {
    m_settings.hasGithubToken = !token.trimmed().isEmpty();
    persist([token](Store& s) { s.setGithubToken(token); });
    emit settingsChanged();
}

void Core::setSteamGridDbKey(const QString& key) {
    m_settings.hasSteamGridDbKey = !key.trimmed().isEmpty() || !m_engine->store().steamGridDbKey().isEmpty();
    persist([key](Store& s) { s.setSteamGridDbKey(key); });
    emit settingsChanged();
}

QByteArray Core::exportJson() const {
    m_persistPool.waitForDone();
    return m_engine->exportJson();
}

QList<OtherManager> Core::otherManagers() const {
    m_persistPool.waitForDone();
    return m_engine->otherManagers();
}

ImportReport Core::importFromManager(const QString& key) {
    m_persistPool.waitForDone();
    const ImportReport r = m_engine->importFromManager(key);
    reload();
    emit appsChanged();
    for (auto it = m_states.begin(); it != m_states.end(); ++it) emit stateChanged(it.key());
    return r;
}

ImportReport Core::importJson(const QByteArray& data) {
    m_persistPool.waitForDone();
    const ImportReport r = m_engine->importJson(data);
    reload();
    emit appsChanged();
    for (auto it = m_states.begin(); it != m_states.end(); ++it) emit stateChanged(it.key());
    return r;
}

// ---- jobs ----

JobContext Core::contextFor(const std::shared_ptr<Job>& job) {
    JobContext c;
    const JobId id = job->id;
    c.progress = [this, id](const QString& appId, const QString& step, int pc) {
        post([this, id, appId, step, pc] { emit jobProgress(id, appId, step, pc); });
    };
    c.cancelled = [job] { return job->cancelled.load(); };
    c.rateLimit = [this](int remaining, const QDateTime& reset) { post([this, remaining, reset] { emit rateLimit(remaining, reset); }); };
    c.confirm = [this, job](ConfirmKind kind, const QVariantMap& details) -> QString {
        {
            QMutexLocker l(&job->m);
            job->answer.reset();
        }
        const JobId id = job->id;
        post([this, id, kind, details] { emit needsConfirm(id, kind, details); });
        QMutexLocker l(&job->m);
        while (!job->answer && !job->cancelled) job->cv.wait(&job->m, 200);
        if (job->cancelled || !job->answer) return QStringLiteral("no");
        return *job->answer;
    };
    return c;
}

JobId Core::startJob(QThreadPool& pool, const QString& appId, Work work) {
    auto job = std::make_shared<Job>();
    job->id = m_next++;
    job->appId = appId;
    m_jobs.insert(job->id, job);
    const JobContext ctx = contextFor(job);
    QThreadPool* writes = &m_persistPool;
    m_jobsWaiting++;
    pool.start([this, job, ctx, work, writes] {
        writes->waitForDone();   // config written by addApp & co. is on disk first
        Outcome o;
        const http::ThreadCancel stopRequests(ctx.cancelled);
        try {
            o = work(job, ctx);
        } catch (const std::exception& e) {
            o = Outcome::bad(QString::fromLocal8Bit(e.what()));
        }
        m_jobsWaiting--;
        post([this, job, o] {
            m_jobs.remove(job->id);
            if (job->id == m_checkAllJob) m_checkAllJob = 0;
            reload();
            emit appsChanged();
            if (!job->appId.isEmpty()) emit stateChanged(job->appId);
            emit jobFinished(job->id, o.reportOk(), o.reportMessage());
        });
    });
    return job->id;
}

JobId Core::checkAll() {
    if (m_checkAllJob) return m_checkAllJob;
    m_checkAllJob = startJob(m_checkPool, {}, [this](const std::shared_ptr<Job>& job, const JobContext& ctx) {
        const QList<AppConfig> apps = m_engine->store().apps();
        int ok = 0, updates = 0, failed = 0;
        bool limited = false;
        for (int i = 0; i < apps.size(); ++i) {
            const QString id = apps[i].id;
            if (ctx.stop()) return Outcome{false, QStringLiteral("cancelled"), false, true};
            // After a rate limit the rest still run: the feed answers for apps with nothing new, and the API
            // isn't asked again until GitHub's reset (GitHub blocks it), so those fail at once.
            ctx.step(id, QStringLiteral("Checking"), 10);   // this app's own progress; the UI adds up the apps
            const Outcome o = m_engine->check(id, ctx);
            limited |= o.rateLimited;
            o.ok ? ok++ : failed++;
            const AppState st = m_engine->store().state(id);
            if (st.updateAvailable && !st.devBuild) updates++;
            post([this, j = job->id, id, o] { reloadState(id); emit appFinished(j, id, o.ok, o.message); });
        }
        if (!apps.isEmpty()) ctx.step({}, QStringLiteral("Done"), 100);
        QString msg = updates == 1 ? QStringLiteral("1 update") : QStringLiteral("%1 updates").arg(updates);
        if (failed) msg += QStringLiteral(", %1 could not be checked").arg(failed);
        if (limited) msg += QStringLiteral(" (GitHub's rate limit)");
        Outcome out = Outcome::good(msg);
        out.ok = failed == 0;
        return out;
    });
    return m_checkAllJob;
}

JobId Core::check(const QString& id) {
    if (m_checkAllJob) return m_checkAllJob;   // single-flight: the full check covers it
    return startJob(m_checkPool, id, [this, id](const std::shared_ptr<Job>&, const JobContext& ctx) {
        ctx.step(id, QStringLiteral("Checking"), 10);
        const Outcome o = m_engine->check(id, ctx);
        ctx.step(id, QStringLiteral("Done"), 100);
        return o;
    });
}

JobId Core::install(const QString& id, const QString& tag) {
    return startJob(m_installPool, id, [this, id, tag](const std::shared_ptr<Job>&, const JobContext& ctx) {
        return m_engine->install(id, tag, ctx);
    });
}

JobId Core::updateAll() {
    return startJob(m_installPool, {}, [this](const std::shared_ptr<Job>& job, const JobContext& ctx) {
        // What the UI lists as updates (from the last check), then a fresh check, then everything with an update
        // that is not a dev build or track only. Progress: the check phase is the job's 0-10 (no appId); each
        // install reports its app's own 0-100.
        const QStringList listed = m_engine->updatable();
        const QList<AppConfig> apps = m_engine->store().apps();
        for (int i = 0; i < apps.size(); ++i) {
            if (ctx.stop()) return Outcome{false, QStringLiteral("cancelled"), false, true};
            ctx.step({}, QStringLiteral("Checking for updates"), i * 10 / qMax(1, apps.size()));
            m_engine->check(apps[i].id, ctx);   // a rate limit does not stop it: the feed still answers for the rest
            post([this, id = apps[i].id] { reloadState(id); });
        }
        ctx.step({}, QStringLiteral("Checking for updates"), 10);
        const QStringList ids = m_engine->updatable();
        // Listed before, no update now (someone updated it, or the release went away): finished, nothing to do.
        int skipped = 0;
        for (const auto& id : listed) {
            if (ids.contains(id)) continue;
            skipped++;
            post([this, j = job->id, id] { emit appFinished(j, id, true, QStringLiteral("skipped: no update after the check")); });
        }
        QStringList done, failed;
        for (int i = 0; i < ids.size(); ++i) {
            if (ctx.stop()) return Outcome{false, QStringLiteral("cancelled"), false, true};
            const QString id = ids[i];
            const Outcome o = m_engine->install(id, {}, ctx);
            if (o.cancelled && ctx.stop()) return Outcome{false, QStringLiteral("cancelled"), false, true};
            if (o.skipped) skipped++;
            else (o.ok ? done : failed) << id;
            post([this, j = job->id, id, o] { reloadState(id); emit appFinished(j, id, o.reportOk(), o.reportMessage()); });
        }
        ctx.step({}, QStringLiteral("Done"), 100);
        if (ids.isEmpty() && skipped == 0) return Outcome::good(QStringLiteral("everything is up to date"));
        QString msg = QStringLiteral("%1 updated").arg(done.size());
        if (skipped) msg += QStringLiteral(", %1 skipped").arg(skipped);
        if (!failed.isEmpty()) msg += QStringLiteral(", %1 failed").arg(failed.size());
        Outcome out = Outcome::good(msg);
        out.ok = failed.isEmpty();
        return out;
    });
}

JobId Core::rollback(const QString& id) {
    return startJob(m_installPool, id, [this, id](const std::shared_ptr<Job>&, const JobContext& ctx) { return m_engine->rollback(id, ctx); });
}

UninstallPlan Core::uninstallPlan(const QString& id) const { return m_engine->uninstallPlan(id); }

JobId Core::removeApp(const QString& id, bool uninstall, bool deleteData) {
    return startJob(m_installPool, id, [this, id, uninstall, deleteData](const std::shared_ptr<Job>&, const JobContext& ctx) {
        return m_engine->remove(id, uninstall, ctx, deleteData);
    });
}

JobId Core::addToSteam(const QString& id) {
    return startJob(m_installPool, id, [this, id](const std::shared_ptr<Job>&, const JobContext& ctx) { return m_engine->addToSteam(id, ctx); });
}

JobId Core::removeFromSteam(const QString& id) {
    return startJob(m_installPool, id, [this, id](const std::shared_ptr<Job>&, const JobContext& ctx) { return m_engine->removeFromSteam(id, ctx); });
}

JobId Core::applyArt(const QString& id, const ArtCandidate& art) {
    return startJob(m_installPool, id, [this, id, art](const std::shared_ptr<Job>&, const JobContext& ctx) { return m_engine->applyArt(id, art, ctx); });
}

void Core::cancel(JobId id) {
    if (auto j = m_jobs.value(id)) {
        j->cancelled = true;
        j->cv.wakeAll();
    }
}

void Core::confirm(JobId id, const QString& answer) {
    if (auto j = m_jobs.value(id)) {
        QMutexLocker l(&j->m);
        j->answer = answer;
        j->cv.wakeAll();
    }
}

} // namespace ftp
