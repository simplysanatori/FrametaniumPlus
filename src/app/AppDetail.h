// One app for the App page: config + state + releases, and the actions on it.
#pragma once
#include "Common.h"
#include <QObject>
#include <QtQml/qqmlregistration.h>

namespace ftp {

class AppDetail : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString appId READ appId WRITE setAppId NOTIFY appIdChanged)
    Q_PROPERTY(bool exists READ exists NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString author READ author NOTIFY changed)
    Q_PROPERTY(QString url READ url NOTIFY changed)
    Q_PROPERTY(QString letter READ letter NOTIFY changed)
    Q_PROPERTY(bool installed READ installed NOTIFY changed)
    Q_PROPERTY(QString installedVersion READ installedVersion NOTIFY changed)
    Q_PROPERTY(QString installedDate READ installedDate NOTIFY changed)
    Q_PROPERTY(QString latestVersion READ latestVersion NOTIFY changed)
    Q_PROPERTY(QString latestDate READ latestDate NOTIFY changed)
    Q_PROPERTY(QString lastCheck READ lastCheck NOTIFY changed)
    Q_PROPERTY(bool hasUpdate READ hasUpdate NOTIFY changed)
    Q_PROPERTY(bool devBuild READ devBuild NOTIFY changed)
    Q_PROPERTY(bool trackOnly READ trackOnly NOTIFY changed)
    Q_PROPERTY(bool verified READ verified NOTIFY changed)
    Q_PROPERTY(QString kind READ kind NOTIFY changed)
    Q_PROPERTY(QString kindLabel READ kindLabel NOTIFY changed)
    Q_PROPERTY(QString installPath READ installPath NOTIFY changed)
    Q_PROPERTY(QString previousVersion READ previousVersion NOTIFY changed)
    Q_PROPERTY(bool steamVisible READ steamVisible NOTIFY changed)
    Q_PROPERTY(bool inSteam READ inSteam NOTIFY changed)
    Q_PROPERTY(QString steamAppId READ steamAppId NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString note READ note NOTIFY changed)
    Q_PROPERTY(bool pinned READ pinned NOTIFY changed)
    Q_PROPERTY(QStringList categories READ categories NOTIFY changed)
    Q_PROPERTY(QVariantMap options READ options NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY progressChanged)
    Q_PROPERTY(int percent READ percent NOTIFY progressChanged)
    Q_PROPERTY(QString step READ step NOTIFY progressChanged)
    Q_PROPERTY(QVariantList releases READ releases NOTIFY releasesChanged)
    Q_PROPERTY(bool releasesLoading READ releasesLoading NOTIFY releasesChanged)
    Q_PROPERTY(QString releasesError READ releasesError NOTIFY releasesChanged)
    // The default pick finds no Frame download (or it is track only): Install offers the release's files.
    Q_PROPERTY(bool needsPick READ needsPick NOTIFY changed)
    Q_PROPERTY(bool noFrameDownload READ noFrameDownload NOTIFY changed)
    Q_PROPERTY(QString icon READ icon NOTIFY changed)
    Q_PROPERTY(QVariant latestRelease READ latestRelease NOTIFY changed)   // what Install takes (null = none yet)
public:
    explicit AppDetail(QObject* parent = nullptr);

    QString appId() const { return m_id; }
    void setAppId(const QString& id);
    bool exists() const { return m_exists; }
    QString name() const { return m_cfg.name; }
    QString author() const { return m_cfg.author; }
    QString url() const { return m_cfg.url; }
    QString letter() const { return m_cfg.name.left(1).toUpper(); }
    bool installed() const { return !m_state.installedVersion.isEmpty(); }
    QString installedVersion() const { return m_state.installedVersion; }
    QString installedDate() const { return shortDate(m_state.installedAt); }
    QString latestVersion() const { return m_state.latestVersion; }
    QString latestDate() const { return shortDate(m_state.latestDate); }
    QString lastCheck() const { return relativeTime(m_state.lastCheck); }
    bool hasUpdate() const { return ftp::hasUpdate(m_cfg, m_state); }
    bool devBuild() const { return m_state.devBuild; }
    bool trackOnly() const { return m_cfg.options.trackOnly; }
    bool verified() const { return m_state.verified; }
    QString kind() const { return kindToString(m_cfg.options.trackOnly ? InstallKind::TrackOnly : m_state.kind); }
    QString kindLabel() const { return ftp::kindLabel(m_cfg.options.trackOnly ? InstallKind::TrackOnly : m_state.kind); }
    QString installPath() const { return m_state.installPath; }
    QString previousVersion() const { return m_state.previousVersion; }
    bool steamVisible() const;
    bool inSteam() const { return m_state.steamAppId.has_value(); }
    QString steamAppId() const { return m_state.steamAppId ? QString::number(*m_state.steamAppId) : QString(); }
    QString error() const { return m_state.lastError; }
    QString note() const { return m_cfg.options.note; }
    bool pinned() const { return m_cfg.pinned; }
    QStringList categories() const { return m_cfg.categories; }
    QVariantMap options() const { return optionsToMap(m_cfg.options); }
    bool busy() const;
    int percent() const;
    QString step() const;
    QVariantList releases() const { return m_releases; }
    bool releasesLoading() const { return m_releasesLoading; }
    QString releasesError() const { return m_releasesError; }
    bool needsPick() const { return trackOnly() || noFrameDownload(); }
    bool noFrameDownload() const;
    QString icon() const { return iconFor(m_id); }
    QVariant latestRelease() const;

    Q_INVOKABLE void loadReleases();
    Q_INVOKABLE void install(const QString& tag = {});
    // The files of a release (empty tag = the newest that counts): name, size, fit (frame, x86, windows, android),
    // recommended.
    Q_INVOKABLE QVariantList downloads(const QString& tag = {}) const;
    Q_INVOKABLE bool leptonInstalled() const;   // APKs run through it
    Q_INVOKABLE QString downloadsTag(const QString& tag = {}) const;
    // Installs that file and keeps picking the same kind of file from now on (its download filter).
    Q_INVOKABLE void installFile(const QString& tag, const QString& name);
    Q_INVOKABLE void check();
    Q_INVOKABLE void rollback();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void addToSteam();
    Q_INVOKABLE void removeFromSteam();
    Q_INVOKABLE void markUpdated();
    Q_INVOKABLE void remove(bool runUninstaller);
    Q_INVOKABLE void setPinned(bool on);
    Q_INVOKABLE void setCategories(const QStringList& cats);
    Q_INVOKABLE void setOption(const QString& key, const QVariant& value);

signals:
    void appIdChanged();
    void changed();
    void progressChanged();
    void releasesChanged();
    void removed();

private:
    void refresh();
    QString m_id;
    bool m_exists = false;
    AppConfig m_cfg;
    AppState m_state;
    QVariantList m_releases;
    QList<Release> m_rels;
    const Release* releaseFor(const QString& tag) const;
    bool m_releasesLoading = false;
    QString m_releasesError;
    int m_releasesRequest = 0;
};

} // namespace ftp
