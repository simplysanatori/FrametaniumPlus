// Discover: the catalog grouped by section, with Installable / Link only, New, hide, Add / Add and install.
// Seen and hidden ids are UI state in ~/.config/frametanium-plus/ui.ini.
#pragma once
#include "Common.h"
#include <QAbstractListModel>
#include <QSet>
#include <QtQml/qqmlregistration.h>

namespace ftp {

class DiscoverModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(bool showHidden READ showHidden WRITE setShowHidden NOTIFY stateChanged)
    Q_PROPERTY(int hiddenCount READ hiddenCount NOTIFY stateChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY stateChanged)
    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY stateChanged)
    Q_PROPERTY(QString category READ category WRITE setCategory NOTIFY stateChanged)   // "" = all
    Q_PROPERTY(QStringList categories READ categories NOTIFY stateChanged)
public:
    enum Role { NameRole = Qt::UserRole + 1, AuthorRole, DescriptionRole, SectionRole, InstallableRole, CheckedRole,
                AddedRole, NewRole, HiddenRole, UrlRole, IdRole, ResolvingRole, StarsRole };
    explicit DiscoverModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool loading() const { return m_loading; }
    QString error() const { return m_error; }
    bool showHidden() const { return m_showHidden; }
    void setShowHidden(bool on);
    int hiddenCount() const;

    QString filterText() const { return m_filter; }
    void setFilterText(const QString& t);
    QString category() const { return m_category; }
    void setCategory(const QString& c);
    QStringList categories() const;
    Q_INVOKABLE QString urlAt(int row) const;
    Q_INVOKABLE int indexOf(const QString& url) const;

    // The list, then whatever GitHub has on top of it (quietly: the list is usable meanwhile).
    Q_INVOKABLE void refresh(bool force = false);
    // Returns the app id. An entry not checked yet is looked up first (resolveUrl): it is added once that answers
    // (track only when it has no Frame download) and "" comes back.
    Q_INVOKABLE QString add(int row, bool install);
    Q_INVOKABLE void setHidden(int row, bool hidden);

signals:
    void stateChanged();

private:
    void rebuild();
    void apply(QList<CatalogEntry> all);
    QString appFor(const CatalogEntry& e) const;   // the id it has in our apps, "" when it isn't there
    void markAdded();
    QString addChecked(const CatalogEntry& e, bool install);
    void rowChanged(const QString& key);
    QList<CatalogEntry> m_all;
    QList<int> m_rows;       // indexes into m_all
    QSet<QString> m_new, m_hidden, m_added, m_resolving;
    bool m_loading = false;
    bool m_showHidden = false;
    QString m_error, m_filter, m_category;
    int m_request = 0;
};

} // namespace ftp
