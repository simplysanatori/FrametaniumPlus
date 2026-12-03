// The Apps list: filtered and sorted rows, pinned first, with per-row progress from the job tracker.
// Live updates go through dataChanged; the model only resets when the visible rows change.
#pragma once
#include "Common.h"
#include <QAbstractListModel>

namespace ftp {

class AppsModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY filterChanged)
    Q_PROPERTY(QString sortKey READ sortKey WRITE setSortKey NOTIFY filterChanged)
    Q_PROPERTY(bool updatesOnly READ updatesOnly WRITE setUpdatesOnly NOTIFY filterChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY countChanged)
    Q_PROPERTY(int updateCount READ updateCount NOTIFY countChanged)
    Q_PROPERTY(QString lastChecked READ lastChecked NOTIFY countChanged)
public:
    enum Role {
        IdRole = Qt::UserRole + 1, NameRole, AuthorRole, LetterRole, IconRole, InstalledRole, LatestRole,
        InstalledVersionRole, LatestVersionRole, HasUpdateRole, DevBuildRole, ErrorRole, PinnedRole, CategoriesRole,
        BusyRole, PercentRole, StepRole, TrackOnlyRole, KindRole, NoteRole
    };
    AppsModel(ICore* core, JobTracker* jobs, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString filterText() const { return m_filter; }
    void setFilterText(const QString& t);
    QString sortKey() const { return m_sort; }
    void setSortKey(const QString& k);
    bool updatesOnly() const { return m_updatesOnly; }
    void setUpdatesOnly(bool on);
    int totalCount() const { return int(m_apps.size()); }
    int updateCount() const;
    QString lastChecked() const;

    Q_INVOKABLE int indexOf(const QString& id) const { return int(m_rows.indexOf(id)); }
    Q_INVOKABLE QString idAt(int row) const { return m_rows.value(row); }
    Q_INVOKABLE void togglePin(const QString& id);
    Q_INVOKABLE void markUpdated(const QString& id);
    Q_INVOKABLE QStringList allCategories() const;
    // Apps with an update right now: [{appId, name, from, to}] (the update-all window keeps this snapshot).
    Q_INVOKABLE QVariantList updates() const;
    // Called every 30 s so "5 min ago" moves on.
    Q_INVOKABLE void refreshTimes() { emit countChanged(); }

signals:
    void filterChanged();
    void countChanged();

private:
    void reload();          // re-read apps from the core
    void rebuild();         // recompute visible rows
    const AppConfig* config(const QString& id) const;

    ICore* m_core;
    JobTracker* m_jobs;
    QList<AppConfig> m_apps;
    QStringList m_rows;
    QString m_filter;
    QString m_sort = "name";
    bool m_updatesOnly = false;
};

} // namespace ftp
