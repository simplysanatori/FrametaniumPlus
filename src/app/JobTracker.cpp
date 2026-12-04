#include "JobTracker.h"

namespace ftp {

namespace {
bool isSkip(bool ok, const QString& msg) { return ok && msg.startsWith(QLatin1String("skipped: ")); }
} // namespace

JobTracker::JobTracker(ICore* core, QObject* parent) : QObject(parent), m_core(core) {
    connect(core, &ICore::jobProgress, this, &JobTracker::onProgress);
    connect(core, &ICore::appFinished, this, &JobTracker::onAppFinished);
    connect(core, &ICore::jobFinished, this, &JobTracker::onJobFinished);
    connect(core, &ICore::needsConfirm, this, &JobTracker::onNeedsConfirm);
}

QString JobTracker::nameOf(const QString& id) const {
    for (const auto& a : m_core->apps()) if (a.id == id) return a.name;
    return id;
}

QString JobTracker::track(JobId job, const QString& kind, const QString& appId) {
    JobInfo info; info.kind = kind; info.appId = appId; info.currentApp = appId;
    m_jobs.insert(job, info);
    if (!appId.isEmpty() && !m_progress.contains(appId)) {
        m_progress.insert(appId, Progress{job, 0, tr("Waiting")});
        emit appProgressChanged(appId);
    }
    return jobIdString(job);
}

QString JobTracker::checkAll() {
    if (m_checkJob) return jobIdString(m_checkJob);
    m_checkJob = m_core->checkAll();
    m_checkPercent = 0;
    emit globalChanged();
    return track(m_checkJob, "checkAll", {});
}

QString JobTracker::updateAll() {
    if (m_updateAllJob) return jobIdString(m_updateAllJob);
    m_updateAllTotal = 0;
    const auto apps = m_core->apps();
    QStringList ids;
    for (const auto& a : apps) if (hasUpdate(a, m_core->state(a.id)) && !busy(a.id)) ids << a.id;
    if (ids.isEmpty()) { emit message(tr("No updates"), false); return {}; }
    m_updateAllTotal = ids.size();
    m_updateAllJob = m_core->updateAll();
    m_updateAllPercent = 0;
    for (const auto& id : ids) { m_progress.insert(id, Progress{m_updateAllJob, 0, tr("Waiting")}); emit appProgressChanged(id); }
    emit globalChanged();
    return track(m_updateAllJob, "updateAll", {});
}

QString JobTracker::check(const QString& id) { return track(m_core->check(id), "check", id); }
QString JobTracker::install(const QString& id, const QString& tag) { return track(m_core->install(id, tag), "install", id); }
QString JobTracker::rollback(const QString& id) { return track(m_core->rollback(id), "rollback", id); }
QString JobTracker::remove(const QString& id, bool uninstall, bool deleteData) { return track(m_core->removeApp(id, uninstall, deleteData), "remove", id); }

QVariantMap JobTracker::uninstallPlan(const QString& id) const {
    const UninstallPlan p = m_core->uninstallPlan(id);
    return {{"blocked", p.blocked}, {"script", p.script}, {"files", p.files}, {"dataPaths", p.dataPaths}, {"steamEntry", p.steamEntry}};
}
QString JobTracker::addToSteam(const QString& id) { return track(m_core->addToSteam(id), "steam", id); }
QString JobTracker::removeFromSteam(const QString& id) { return track(m_core->removeFromSteam(id), "steam", id); }
QString JobTracker::applyArt(const QString& id, const ArtCandidate& art) { return track(m_core->applyArt(id, art), "art", id); }

void JobTracker::cancelApp(const QString& id) {
    if (m_progress.contains(id)) {
        m_cancelled << m_progress[id].job;
        m_core->cancel(m_progress[id].job);
    }
}

void JobTracker::onProgress(JobId job, const QString& appId, const QString& step, int percent) {
    percent = qBound(0, percent, 100);
    auto it = m_jobs.find(job);
    if (!appId.isEmpty()) {
        if (it != m_jobs.end()) it->currentApp = appId;
        m_progress.insert(appId, Progress{job, percent, step});
        emit appProgressChanged(appId);
    }
    if (job == m_checkJob) {
        // checkAll reports per app; overall = apps done + this app's share.
        const int n = qMax(1, int(m_core->apps().size()));
        const int done = it != m_jobs.end() ? it->finished() : 0;
        m_checkPercent = appId.isEmpty() ? percent : qMin(100, (done * 100 + percent) / n);
        emit globalChanged();
    } else if (job == m_updateAllJob) {
        // The fresh check is the job's own 0-10 (no appId); then each install's 0-100 share of the other 90.
        const int n = qMax(1, m_updateAllTotal);
        const int done = it != m_jobs.end() ? it->finished() : 0;
        m_updateAllPercent = appId.isEmpty() ? percent : qMin(100, 10 + (done * 100 + percent) * 90 / (100 * n));
        emit globalChanged();
    }
}

void JobTracker::onAppFinished(JobId job, const QString& appId, bool ok, const QString& msg) {
    auto it = m_jobs.find(job);
    if (it != m_jobs.end()) (isSkip(ok, msg) ? it->appsSkipped : ok ? it->appsDone : it->appsFailed)++;
    if (m_progress.value(appId).job == job) {
        m_progress.remove(appId);
        emit appProgressChanged(appId);
    }
    emit appDone(appId, ok, msg);
}

void JobTracker::onJobFinished(JobId job, bool ok, const QString& msg) {
    const JobInfo info = m_jobs.take(job);
    const bool cancelled = m_cancelled.remove(job);
    // Drop progress rows and questions that belong to this job.
    QStringList cleared;
    for (auto it = m_progress.begin(); it != m_progress.end();) {
        if (it->job == job) { cleared << it.key(); it = m_progress.erase(it); } else ++it;
    }
    for (const auto& id : cleared) emit appProgressChanged(id);
    const auto before = m_asks.size();
    m_asks.removeIf([job](const Ask& a) { return a.job == job; });
    if (m_asks.size() != before) emit confirmChanged();

    if (job == m_checkJob) {
        m_checkJob = 0;
        emit globalChanged();
        // Failures show as the Error chip on the row; no message.
    } else if (job == m_updateAllJob) {
        m_updateAllJob = 0;
        emit globalChanged();
        if (info.appsFailed) emit message(tr("Updated %1, %2 failed").arg(info.appsDone).arg(info.appsFailed), true);
        else if (info.appsSkipped) emit message(tr("Updated %1, skipped %2").arg(info.appsDone).arg(info.appsSkipped), false);
        else emit message(info.appsDone == 1 ? tr("Updated 1 app") : tr("Updated %1 apps").arg(info.appsDone), false);
    } else if (isSkip(ok, msg)) {
        // The user said no (or there was nothing to do): no message.
    } else if (!ok && !cancelled) {
        const QString name = info.appId.isEmpty() ? QString() : nameOf(info.appId);
        emit message(name.isEmpty() ? msg : QString("%1: %2").arg(name, msg), true);
    } else if (ok && info.kind == "install") {
        const auto s = m_core->state(info.appId);
        emit message(tr("%1 %2 installed").arg(nameOf(info.appId), s.installedVersion), false);
    } else if (ok && info.kind == "rollback") {
        emit message(tr("%1 rolled back to %2").arg(nameOf(info.appId), m_core->state(info.appId).installedVersion), false);
    }
    emit jobDone(jobIdString(job), ok, msg);
}

void JobTracker::onNeedsConfirm(JobId job, ConfirmKind kind, const QVariantMap& details) {
    const QString appId = details.value("appId", m_jobs.value(job).currentApp).toString();
    m_asks << Ask{job, kind, details, appId};
    emit confirmChanged();
}

QVariantMap JobTracker::pendingConfirm() const {
    if (m_asks.isEmpty()) return {};
    const Ask& a = m_asks.first();
    QVariantMap m = a.details;
    m["job"] = jobIdString(a.job);
    m["kind"] = confirmKindToString(a.kind);
    m["appId"] = a.details.value("appId", a.appId).toString();
    m["appName"] = a.details.value("name", nameOf(m["appId"].toString()));
    // Make sure "choices" is a plain string list for QML.
    if (m.contains("choices")) m["choices"] = m["choices"].toStringList();
    return m;
}

void JobTracker::answer(const QString& ans) {
    if (m_asks.isEmpty()) return;
    const Ask a = m_asks.takeFirst();
    emit confirmChanged();
    // In a multi-app job "no" skips one app; elsewhere it cancels the job.
    if ((ans.isEmpty() || ans == QLatin1String("no")) && a.job != m_updateAllJob && a.job != m_checkJob) m_cancelled << a.job;
    m_core->confirm(a.job, ans.isEmpty() ? QStringLiteral("no") : ans);
}

} // namespace ftp
