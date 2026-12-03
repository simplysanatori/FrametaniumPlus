// Settings for QML. Every write goes straight to the core. Keys are write-only: only "is set" comes back.
#pragma once
#include "Common.h"
#include <QObject>

namespace ftp {

class SettingsModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool checkOnStart READ checkOnStart WRITE setCheckOnStart NOTIFY changed)
    Q_PROPERTY(bool prereleasesByDefault READ prereleasesByDefault WRITE setPrereleasesByDefault NOTIFY changed)
    Q_PROPERTY(bool addToSteamByDefault READ addToSteamByDefault WRITE setAddToSteamByDefault NOTIFY changed)
    Q_PROPERTY(bool fetchArtAutomatically READ fetchArtAutomatically WRITE setFetchArtAutomatically NOTIFY changed)
    Q_PROPERTY(bool keepPreviousVersion READ keepPreviousVersion WRITE setKeepPreviousVersion NOTIFY changed)
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY changed)
    Q_PROPERTY(QString background READ background WRITE setBackground NOTIFY changed)
    Q_PROPERTY(double textScale READ textScale WRITE setTextScale NOTIFY changed)
    Q_PROPERTY(bool hasGithubToken READ hasGithubToken NOTIFY changed)
    Q_PROPERTY(bool hasSteamGridDbKey READ hasSteamGridDbKey NOTIFY changed)
public:
    explicit SettingsModel(ICore* core, QObject* parent = nullptr);

    bool checkOnStart() const { return m_s.checkOnStart; }
    bool prereleasesByDefault() const { return m_s.prereleasesByDefault; }
    bool addToSteamByDefault() const { return m_s.addToSteamByDefault; }
    bool fetchArtAutomatically() const { return m_s.fetchArtAutomatically; }
    bool keepPreviousVersion() const { return m_s.keepPreviousVersion; }
    QString theme() const { return m_s.theme; }
    QString background() const { return m_s.background; }
    double textScale() const { return m_s.textScale > 0 ? m_s.textScale : 1.0; }
    bool hasGithubToken() const { return m_s.hasGithubToken; }
    bool hasSteamGridDbKey() const { return m_s.hasSteamGridDbKey; }

    void setCheckOnStart(bool v) { Settings s = m_s; s.checkOnStart = v; apply(s); }
    void setPrereleasesByDefault(bool v) { Settings s = m_s; s.prereleasesByDefault = v; apply(s); }
    void setAddToSteamByDefault(bool v) { Settings s = m_s; s.addToSteamByDefault = v; apply(s); }
    void setFetchArtAutomatically(bool v) { Settings s = m_s; s.fetchArtAutomatically = v; apply(s); }
    void setKeepPreviousVersion(bool v) { Settings s = m_s; s.keepPreviousVersion = v; apply(s); }
    void setTheme(const QString& v) { Settings s = m_s; s.theme = v; apply(s); }
    void setBackground(const QString& v);
    void setTextScale(double v) { Settings s = m_s; s.textScale = v; apply(s); }

    Q_INVOKABLE void setGithubToken(const QString& token) { m_core->setGithubToken(token.trimmed()); }
    Q_INVOKABLE void setSteamGridDbKey(const QString& key) { m_core->setSteamGridDbKey(key.trimmed()); }

signals:
    void changed();
    void message(const QString& text, bool error);

private:
    void apply(const Settings& s);
    ICore* m_core;
    Settings m_s;
};

} // namespace ftp
