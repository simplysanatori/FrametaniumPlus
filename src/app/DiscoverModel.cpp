#include "DiscoverModel.h"
#include "JobTracker.h"
#include <QDir>
#include <QSettings>
#include <algorithm>

namespace ftp {

namespace {
QSettings prefs() { return QSettings(QDir::homePath() + "/.config/frametanium-plus/ui.ini", QSettings::IniFormat); }
QString keyOf(const CatalogEntry& e) { return e.config.url.toLower(); }
} // namespace

DiscoverModel::DiscoverModel(QObject* parent) : QAbstractListModel(parent) {
    const auto hidden = prefs().value("discover/hidden").toStringList();
    m_hidden = QSet<QString>(hidden.begin(), hidden.end());
    connect(Services::core, &ICore::appsChanged, this, &DiscoverModel::markAdded);
    refresh(false);
}

void DiscoverModel::refresh(bool force) {
    const int req = ++m_request;
    m_loading = true;
    m_error.clear();
    emit stateChanged();
    Services::core->catalog(force).then(this, [this, req](const Result<QList<CatalogEntry>>& r) {
        if (req != m_request) return;
        m_loading = false;
        if (!r.ok()) { m_error = r.error; emit stateChanged(); return; }
        m_all = *r.value;
        std::stable_sort(m_all.begin(), m_all.end(), [](const CatalogEntry& a, const CatalogEntry& b) {
            const int s = a.section.compare(b.section, Qt::CaseInsensitive);
            return s ? s < 0 : a.config.name.compare(b.config.name, Qt::CaseInsensitive) < 0;
        });
        // "New" = not seen on an earlier load. Everything shown now counts as seen next time.
        auto p = prefs();
        const auto seenList = p.value("discover/seen").toStringList();
        QSet<QString> seen(seenList.begin(), seenList.end());
        const bool firstLoad = seen.isEmpty();
        m_new.clear();
        for (const auto& e : m_all) {
            if (!firstLoad && !seen.contains(keyOf(e))) m_new << keyOf(e);
            seen << keyOf(e);
        }
        p.setValue("discover/seen", QStringList(seen.begin(), seen.end()));
        m_added.clear();
        markAdded();
        rebuild();
    });
}

void DiscoverModel::markAdded() {
    QSet<QString> urls;
    for (const auto& a : Services::core->apps()) urls << a.url.toLower();
    m_added.clear();
    for (const auto& e : m_all) if (e.added || urls.contains(keyOf(e))) m_added << keyOf(e);
    if (!m_rows.isEmpty()) emit dataChanged(index(0), index(int(m_rows.size()) - 1), {AddedRole});
}

void DiscoverModel::rebuild() {
    beginResetModel();
    m_rows.clear();
    for (int i = 0; i < m_all.size(); ++i)
        if (m_showHidden || !m_hidden.contains(keyOf(m_all[i]))) m_rows << i;
    endResetModel();
    emit stateChanged();
}

void DiscoverModel::setShowHidden(bool on) {
    if (on == m_showHidden) return;
    m_showHidden = on;
    rebuild();
}

int DiscoverModel::hiddenCount() const {
    int n = 0;
    for (const auto& e : m_all) n += m_hidden.contains(keyOf(e)) ? 1 : 0;
    return n;
}

QVariant DiscoverModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_rows.size()) return {};
    const CatalogEntry& e = m_all[m_rows[index.row()]];
    switch (role) {
    case NameRole: return e.config.name;
    case AuthorRole: return e.config.author;
    case DescriptionRole: return e.description;
    case SectionRole: return e.section.isEmpty() ? tr("Other") : e.section;
    case InstallableRole: return e.installable;
    case CheckedRole: return e.checked;
    case AddedRole: return m_added.contains(keyOf(e));
    case NewRole: return m_new.contains(keyOf(e));
    case HiddenRole: return m_hidden.contains(keyOf(e));
    case UrlRole: return e.config.url;
    case IdRole: return e.config.id;
    case ResolvingRole: return m_resolving.contains(keyOf(e));
    default: return {};
    }
}

QHash<int, QByteArray> DiscoverModel::roleNames() const {
    return {{NameRole, "name"}, {AuthorRole, "author"}, {DescriptionRole, "description"}, {SectionRole, "section"},
            {InstallableRole, "installable"}, {CheckedRole, "linkChecked"}, {AddedRole, "added"}, {NewRole, "isNew"},
            {HiddenRole, "hidden"}, {UrlRole, "url"}, {IdRole, "appId"}, {ResolvingRole, "resolving"}};
}

QString DiscoverModel::add(int row, bool install) {
    if (row < 0 || row >= m_rows.size()) return {};
    const CatalogEntry e = m_all[m_rows[row]];
    if (m_added.contains(keyOf(e))) {
        for (const auto& a : Services::core->apps()) if (a.url.toLower() == keyOf(e)) return a.id;
        return e.config.id;
    }
    if (e.checked) {
        return addChecked(e, install);
    }
    // Not checked yet: look it up first. Its answer is also recorded for the next Discover load.
    const QString key = keyOf(e);
    if (m_resolving.contains(key)) return {};
    m_resolving << key;
    rowChanged(key);
    AppOptions o = e.config.options;
    o.includePrereleases = Services::core->settings().prereleasesByDefault;
    Services::core->resolveUrl(e.config.url, o).then(this, [this, key, install](const Result<ResolvedApp>& r) {
        m_resolving.remove(key);
        const auto it = std::find_if(m_all.begin(), m_all.end(), [&](const CatalogEntry& x) { return keyOf(x) == key; });
        if (it == m_all.end()) return;
        if (!r.ok()) {
            if (r.error.endsWith(QLatin1String("is already in the list"))) m_added << key;
            else emit Services::jobs->message(QStringLiteral("%1: %2").arg(it->config.name, r.error), true);
            rowChanged(key);
            return;
        }
        it->checked = true;
        it->installable = r.value->installable;
        CatalogEntry e = *it;
        // Keep Discover's id and name; take what the lookup found about the download.
        e.config.options.kind = r.value->config.options.kind;
        e.config.options.trackOnly = r.value->config.options.trackOnly;
        addChecked(e, install);
        rowChanged(key);
    });
    rowChanged(key);
    return {};
}

QString DiscoverModel::addChecked(const CatalogEntry& e, bool install) {
    AppConfig c = e.config;
    const Settings s = Services::core->settings();
    if (e.origin != QLatin1String("catalog")) {   // our catalog sets its own options
        c.options.includePrereleases = s.prereleasesByDefault;
        c.options.addToSteam = s.addToSteamByDefault;
    }
    if (!e.installable) { c.options.trackOnly = true; c.options.kind = InstallKind::TrackOnly; }
    // addApp replaces an app with the same id: never take one that is in use.
    const auto apps = Services::core->apps();
    auto taken = [&](const QString& id) { return std::any_of(apps.begin(), apps.end(), [&](const AppConfig& a) { return a.id == id; }); };
    const QString base = c.id;
    for (int n = 2; taken(c.id); ++n) c.id = base + "-" + QString::number(n);
    Services::core->addApp(c);
    if (install && e.installable) Services::jobs->install(c.id);
    m_added << keyOf(e);
    return c.id;
}

void DiscoverModel::rowChanged(const QString& key) {
    for (int i = 0; i < m_rows.size(); ++i)
        if (keyOf(m_all[m_rows[i]]) == key) emit dataChanged(index(i), index(i));
}

void DiscoverModel::setHidden(int row, bool hidden) {
    if (row < 0 || row >= m_rows.size()) return;
    const QString k = keyOf(m_all[m_rows[row]]);
    if (hidden) m_hidden << k; else m_hidden.remove(k);
    prefs().setValue("discover/hidden", QStringList(m_hidden.begin(), m_hidden.end()));
    if (m_showHidden) { emit dataChanged(index(row), index(row), {HiddenRole}); emit stateChanged(); }
    else rebuild();
}

} // namespace ftp
