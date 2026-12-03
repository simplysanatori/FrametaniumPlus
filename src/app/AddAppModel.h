// Add App: the URL field (debounced GitHub search for plain words, preview for a link or owner/name),
// the options, and Add / Add and install.
#pragma once
#include "Common.h"
#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

namespace ftp {

class AddAppModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString url READ url WRITE setUrl NOTIFY urlChanged)
    Q_PROPERTY(QVariantList suggestions READ suggestions NOTIFY suggestionsChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY suggestionsChanged)
    Q_PROPERTY(bool resolving READ resolving NOTIFY previewChanged)
    Q_PROPERTY(bool previewOk READ previewOk NOTIFY previewChanged)
    Q_PROPERTY(QString previewName READ previewName NOTIFY previewChanged)
    Q_PROPERTY(QString previewAuthor READ previewAuthor NOTIFY previewChanged)
    Q_PROPERTY(QString previewUrl READ previewUrl NOTIFY previewChanged)
    Q_PROPERTY(QString previewId READ previewId NOTIFY previewChanged)
    Q_PROPERTY(QString previewVersion READ previewVersion NOTIFY previewChanged)   // latest release (empty = none)
    Q_PROPERTY(QString previewAsset READ previewAsset NOTIFY previewChanged)       // the download it would pick
    Q_PROPERTY(bool previewInstallable READ previewInstallable NOTIFY previewChanged)
    Q_PROPERTY(bool alreadyAdded READ alreadyAdded NOTIFY previewChanged)
    Q_PROPERTY(QString error READ error NOTIFY previewChanged)
    Q_PROPERTY(QVariantMap options READ options NOTIFY optionsChanged)
public:
    explicit AddAppModel(QObject* parent = nullptr);

    QString url() const { return m_url; }
    void setUrl(const QString& u);
    QVariantList suggestions() const { return m_suggestions; }
    bool searching() const { return m_searching; }
    bool resolving() const { return m_resolving; }
    bool previewOk() const { return m_preview.has_value(); }
    QString previewName() const { return m_preview ? m_preview->config.name : QString(); }
    QString previewAuthor() const { return m_preview ? m_preview->config.author : QString(); }
    QString previewUrl() const { return m_preview ? m_preview->config.url : QString(); }
    QString previewId() const { return m_preview ? m_preview->config.id : QString(); }
    QString previewVersion() const { return m_preview ? m_preview->latestVersion : QString(); }
    QString previewAsset() const { return m_preview ? m_preview->assetName : QString(); }
    bool previewInstallable() const { return m_preview && m_preview->installable; }
    bool alreadyAdded() const;
    QString error() const { return m_error; }
    QVariantMap options() const { return optionsToMap(m_options); }

    Q_INVOKABLE void setOption(const QString& key, const QVariant& value);
    Q_INVOKABLE void pickSuggestion(int index);
    Q_INVOKABLE void resolveNow();   // Enter in the field: preview whatever is typed
    // Returns the new app id (empty if nothing to add).
    Q_INVOKABLE QString add(bool install);
    Q_INVOKABLE void clear();

signals:
    void urlChanged();
    void suggestionsChanged();
    void previewChanged();
    void optionsChanged();

private:
    void lookUp();
    void resolve(const QString& text);
    void resetOptions();
    QString m_url;
    QTimer m_debounce;
    QTimer m_reresolve;            // an option that changes the pick changed: look it up again
    QVariantList m_suggestions;
    bool m_searching = false;
    bool m_resolving = false;
    std::optional<ResolvedApp> m_preview;
    AppOptions m_previewOptions;   // what m_preview was looked up with
    QString m_error;
    AppOptions m_options;
    int m_request = 0;
};

} // namespace ftp
