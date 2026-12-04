// Starts jobs on the core and follows their signals: per-app progress, the check/update-all state,
// the queue of needsConfirm questions and short messages for the snackbar.
#pragma once
#include "Common.h"
#include <QHash>
#include <QObject>
#include <QSet>
#include <QVariantMap>

namespace ftp {

class JobTracker : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool checking READ checking NOTIFY globalChanged)
    Q_PROPERTY(int checkPercent READ checkPercent NOTIFY globalChanged)
    Q_PROPERTY(bool updatingAll READ updatingAll NOTIFY globalChanged)
    Q_PROPERTY(int updateAllPercent READ updateAllPercent NOTIFY globalChanged)
    Q_PROPERTY(QVariantMap pendingConfirm READ pendingConfirm NOTIFY confirmChanged)
public:
    explicit JobTracker(ICore* core, QObject* parent = nullptr);

    bool checking() const { return m_checkJob != 0; }
    int checkPercent() const { return m_checkPercent; }
    bool updatingAll() const { return m_updateAllJob != 0; }
    int updateAllPercent() const { return m_updateAllPercent; }
    QVariantMap pendingConfirm() const;

    struct Progress { JobId job = 0; int percent = 0; QString step; };
    bool busy(const QString& appId) const { return m_progress.contains(appId); }
    Progress progress(const QString& appId) const { return m_progress.value(appId); }

    Q_INVOKABLE QString checkAll();
    Q_INVOKABLE QString updateAll();
    Q_INVOKABLE QString check(const QString& id);
    Q_INVOKABLE QString install(const QString& id, const QString& tag = {});
    Q_INVOKABLE QString rollback(const QString& id);
    Q_INVOKABLE QString remove(const QString& id, bool uninstall, bool deleteData = false);
    // What Uninstall would do: blocked (why not), script, files, dataPaths, steamEntry.
    Q_INVOKABLE QVariantMap uninstallPlan(const QString& id) const;
    Q_INVOKABLE QString addToSteam(const QString& id);
    Q_INVOKABLE QString removeFromSteam(const QString& id);
    QString applyArt(const QString& id, const ArtCandidate& art);
    Q_INVOKABLE void cancelApp(const QString& id);
    Q_INVOKABLE bool isBusy(const QString& id) const { return busy(id); }
    Q_INVOKABLE int percentOf(const QString& id) const { return m_progress.value(id).percent; }
    Q_INVOKABLE QString stepOf(const QString& id) const { return m_progress.value(id).step; }
    // Answer the question at the head of the queue. "yes"/"no" or the picked choice; "no" also means cancel.
    Q_INVOKABLE void answer(const QString& answer);

signals:
    void globalChanged();
    void confirmChanged();
    void appProgressChanged(const QString& appId);
    // Per app (also inside update all / check all). A skip (api.h: ok and "skipped: ...") comes as ok = true.
    void appDone(const QString& appId, bool ok, const QString& message);
    void jobDone(const QString& job, bool ok, const QString& message);
    void message(const QString& text, bool error);

private:
    QString track(JobId job, const QString& kind, const QString& appId);
    QString nameOf(const QString& id) const;
    void onProgress(JobId job, const QString& appId, const QString& step, int percent);
    void onAppFinished(JobId job, const QString& appId, bool ok, const QString& msg);
    void onJobFinished(JobId job, bool ok, const QString& msg);
    void onNeedsConfirm(JobId job, ConfirmKind kind, const QVariantMap& details);

    ICore* m_core;
    struct JobInfo { QString kind; QString appId; QString currentApp; int appsDone = 0; int appsFailed = 0; int appsSkipped = 0;
                     int finished() const { return appsDone + appsFailed + appsSkipped; } };
    QHash<JobId, JobInfo> m_jobs;
    QHash<QString, Progress> m_progress;
    QSet<JobId> m_cancelled;   // the user said no / cancelled: no error message for these
    struct Ask { JobId job; ConfirmKind kind; QVariantMap details; QString appId; };
    QList<Ask> m_asks;
    JobId m_checkJob = 0, m_updateAllJob = 0;
    int m_checkPercent = 0, m_updateAllPercent = 0, m_updateAllTotal = 0;
};

} // namespace ftp
