// Art picker: SteamGridDB candidates for one kind (Portrait/Wide/Hero/Logo/Icon), apply one.
#pragma once
#include "Common.h"
#include <QObject>
#include <QtQml/qqmlregistration.h>

namespace ftp {

class ArtModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString appId READ appId WRITE setAppId NOTIFY changed)
    Q_PROPERTY(QString kind READ kind WRITE setKind NOTIFY changed)
    Q_PROPERTY(QVariantList candidates READ candidates NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString appliedId READ appliedId NOTIFY changed)
public:
    explicit ArtModel(QObject* parent = nullptr) : QObject(parent) {}
    QString appId() const { return m_appId; }
    void setAppId(const QString& id) { if (id != m_appId) { m_appId = id; load(); } }
    QString kind() const { return artKindToString(m_kind); }
    void setKind(const QString& k) { if (artKindFromString(k) != m_kind || m_list.isEmpty()) { m_kind = artKindFromString(k); load(); } }
    QVariantList candidates() const;
    bool loading() const { return m_loading; }
    QString error() const { return m_error; }
    QString appliedId() const { return m_applied.value(artKindToString(m_kind)); }
    Q_INVOKABLE void apply(int index);
    Q_INVOKABLE void reload() { load(); }
signals:
    void changed();
private:
    void load();
    QString m_appId;
    ArtKind m_kind = ArtKind::Portrait;
    QList<ArtCandidate> m_list;
    QHash<QString, QString> m_applied;   // kind -> candidate id applied this session
    bool m_loading = false;
    QString m_error;
    int m_request = 0;
};

} // namespace ftp
