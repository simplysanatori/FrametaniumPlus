#include "DiscoverModel.h"
#include "JobTracker.h"
#include "../core/catalog/catalog.h"
#include "../core/sources/source.h"
#include <QDir>
#include <QSettings>
#include <algorithm>

namespace ftp {

namespace {
QSettings prefs() { return QSettings(QDir::homePath() + "/.config/frametanium-plus/ui.ini", QSettings::IniFormat); }
QString keyOf(const CatalogEntry& e) { return e.config.url.toLower(); }
QString sectionOf(const CatalogEntry& e) { return e.section.isEmpty() ? DiscoverModel::tr("Other") : e.section; }
// The Discover entries an app of ours stands for: its link, and the catalog's when the repo was renamed since.
QStringList keysFor(const AppConfig& a) {
    QStringList out{a.url.toLower()};
    const RepoRef r = sources::repoOf(a);
    if (r.kind == SourceKind::GitHub)
        if (const auto own = catalog::builtInFor(r.slug())) out << own->entry.config.url.toLower();
    return out;
}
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
    Services::core->catalog(force).then(this, [this, req, force](const Result<QList<CatalogEntry>>& r) {
        if (req != m_request) return;
        m_loading = false;
        if (!r.ok()) m_error = r.error;
        else apply(*r.value);
        emit stateChanged();
        Services::core->discoverMore(force).then(this, [this, req](const Result<QList<CatalogEntry>>& more) {
            if (req == m_request && more.ok()) apply(*more.value);
        });
    });
}

void DiscoverModel::apply(QList<CatalogEntry> all) {
    std::stable_sort(all.begin(), all.end(), [](const CatalogEntry& a, const CatalogEntry& b) {
        const bool ga = a.origin == QLatin1String("github"), gb = b.origin == QLatin1String("github");
        if (ga != gb) return gb;   // the ones only a search found come last, most stars first
        if (ga && a.stars != b.stars) return a.stars > b.stars;
        const int s = a.section.compare(b.section, Qt::CaseInsensitive);
        return s ? s < 0 : a.config.name.compare(b.config.name, Qt::CaseInsensitive) < 0;
    });
    const auto same = [](const CatalogEntry& a, const CatalogEntry& b) {
        return keyOf(a) == keyOf(b) && a.checked == b.checked && a.installable == b.installable && a.description == b.description &&
               a.config.name == b.config.name && a.section == b.section && a.stars == b.stars;
    };
    const bool changed = !std::equal(all.begin(), all.end(), m_all.begin(), m_all.end(), same);
    m_all = std::move(all);
    // "New" = not seen on an earlier start. Everything shown now counts as seen next time. The first load of a whole
    // kind (a first start, or the first version with GitHub finds) isn't news.
    auto p = prefs();
    const auto seenList = p.value("discover/seen").toStringList();
    QSet<QString> seen(seenList.begin(), seenList.end());
    const bool knewList = !seen.isEmpty(), knewGithub = p.value("discover/seenGithub").toBool();
    bool github = false;
    for (const auto& e : m_all) {
        const bool gh = e.origin == QLatin1String("github");
        github |= gh;
        if ((gh ? knewGithub : knewList) && !seen.contains(keyOf(e))) m_new << keyOf(e);
        seen << keyOf(e);
    }
    p.setValue("discover/seen", QStringList(seen.begin(), seen.end()));
    if (github) p.setValue("discover/seenGithub", true);
    markAdded();
    if (changed) rebuild();
}

QString DiscoverModel::appFor(const CatalogEntry& e) const {
    for (const auto& a : Services::core->apps()) if (keysFor(a).contains(keyOf(e))) return a.id;
    return {};
}

void DiscoverModel::markAdded() {
    QSet<QString> urls;
    for (const auto& a : Services::core->apps()) for (const QString& k : keysFor(a)) urls << k;
    m_added.clear();
    for (const auto& e : m_all) if (urls.contains(keyOf(e))) m_added << keyOf(e);
    if (!m_rows.isEmpty()) emit dataChanged(index(0), index(int(m_rows.size()) - 1), {AddedRole});
}

void DiscoverModel::rebuild() {
    beginResetModel();
    m_rows.clear();
    const QStringList words = m_filter.simplified().split(' ', Qt::SkipEmptyParts);
    for (int i = 0; i < m_all.size(); ++i) {
        const CatalogEntry& e = m_all[i];
        if (!m_showHidden && m_hidden.contains(keyOf(e))) continue;
        if (!m_category.isEmpty() && sectionOf(e) != m_category) continue;
        const QString text = e.config.name + ' ' + e.config.url + ' ' + e.description + ' ' + e.section;
        if (std::all_of(words.begin(), words.end(), [&](const QString& w) { return text.contains(w, Qt::CaseInsensitive); })) m_rows << i;
    }
    endResetModel();
    emit stateChanged();
}

void DiscoverModel::setFilterText(const QString& t) {
    if (t == m_filter) return;
    m_filter = t;
    rebuild();
}

void DiscoverModel::setCategory(const QString& c) {
    if (c == m_category) return;
    m_category = c;
    rebuild();
}

QStringList DiscoverModel::categories() const {
    QStringList out;
    for (const auto& e : m_all)   // sorted like the list
        if ((m_showHidden || !m_hidden.contains(keyOf(e))) && !out.contains(sectionOf(e))) out << sectionOf(e);
    return out;
}

QString DiscoverModel::urlAt(int row) const { return row >= 0 && row < m_rows.size() ? m_all[m_rows[row]].config.url : QString(); }

int DiscoverModel::indexOf(const QString& url) const {
    if (!url.isEmpty())
        for (int i = 0; i < m_rows.size(); ++i) if (m_all[m_rows[i]].config.url == url) return i;
    return -1;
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
    case SectionRole: return sectionOf(e);
    case StarsRole: return e.stars;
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
            {HiddenRole, "hidden"}, {UrlRole, "url"}, {IdRole, "appId"}, {ResolvingRole, "resolving"}, {StarsRole, "stars"}};
}

QString DiscoverModel::add(int row, bool install) {
    if (row < 0 || row >= m_rows.size()) return {};
    const CatalogEntry e = m_all[m_rows[row]];
    if (m_added.contains(keyOf(e))) {
        const QString id = appFor(e);
        return id.isEmpty() ? e.config.id : id;
    }
    // Our catalog's entries are ready. Anything else is looked up first, also when its download is known: that says
    // whether it only has pre-releases and what kind of file it is.
    if (e.origin == QLatin1String("catalog")) {
        return addChecked(e, install);
    }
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
        e.config.options.includePrereleases = r.value->config.options.includePrereleases;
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
        c.options.includePrereleases |= s.prereleasesByDefault;
        c.options.addToSteam = s.addToSteamByDefault;
    }
    // addApp replaces an app with the same id: never take one that is in use.
    const auto apps = Services::core->apps();
    auto taken = [&](const QString& id) { return std::any_of(apps.begin(), apps.end(), [&](const AppConfig& a) { return a.id == id; }); };
    const QString base = c.id;
    for (int n = 2; taken(c.id); ++n) c.id = base + "-" + QString::number(n);
    Services::core->addApp(c);
    if (install && e.installable) Services::jobs->install(c.id);
    else if (install)
        emit Services::jobs->message(tr("%1 is added, but has no download for the Frame. Install on its page lets you pick a file.").arg(c.name), false);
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
