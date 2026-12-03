#include "AppsModel.h"
#include "JobTracker.h"
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>

namespace ftp {

namespace {
// Icons are kept by the core in ~/.local/share/frametanium-plus/icons/<id>.png (PLAN §9).
QString iconFor(const QString& id) {
    const QString path = QDir::homePath() + "/.local/share/frametanium-plus/icons/" + id + ".png";
    return QFileInfo::exists(path) ? QUrl::fromLocalFile(path).toString() : QString();
}

// "v1.2.0" shows as "1.2.0".
QString displayVersion(const QString& v) { return v.startsWith('v') && v.size() > 1 && v[1].isDigit() ? v.mid(1) : v; }
} // namespace

AppsModel::AppsModel(ICore* core, JobTracker* jobs, QObject* parent) : QAbstractListModel(parent), m_core(core), m_jobs(jobs) {
    connect(core, &ICore::appsChanged, this, &AppsModel::reload);
    connect(core, &ICore::stateChanged, this, [this](const QString&) { rebuild(); });
    connect(jobs, &JobTracker::appProgressChanged, this, [this](const QString& id) {
        const int row = int(m_rows.indexOf(id));
        if (row >= 0) emit dataChanged(index(row), index(row), {BusyRole, PercentRole, StepRole});
    });
    reload();
}

const AppConfig* AppsModel::config(const QString& id) const {
    for (const auto& a : m_apps) if (a.id == id) return &a;
    return nullptr;
}

void AppsModel::reload() {
    m_apps = m_core->apps();
    rebuild();
}

void AppsModel::rebuild() {
    QList<const AppConfig*> list;
    const QString f = m_filter.trimmed();
    for (const auto& a : m_apps) {
        if (!f.isEmpty() && !a.name.contains(f, Qt::CaseInsensitive) && !a.author.contains(f, Qt::CaseInsensitive)
            && !a.categories.join(' ').contains(f, Qt::CaseInsensitive))
            continue;
        if (m_updatesOnly && !hasUpdate(a, m_core->state(a.id))) continue;
        list << &a;
    }
    QHash<QString, AppState> states;
    for (const auto* a : list) states.insert(a->id, m_core->state(a->id));
    std::stable_sort(list.begin(), list.end(), [&](const AppConfig* x, const AppConfig* y) {
        if (x->pinned != y->pinned) return x->pinned;
        if (m_sort == "author") {
            const int c = x->author.compare(y->author, Qt::CaseInsensitive);
            if (c) return c < 0;
        } else if (m_sort == "updates") {
            const bool ux = hasUpdate(*x, states[x->id]), uy = hasUpdate(*y, states[y->id]);
            if (ux != uy) return ux;
        } else if (m_sort == "date") {
            const auto dx = states[x->id].latestDate, dy = states[y->id].latestDate;
            if (dx != dy) return dx > dy;
        }
        return x->name.compare(y->name, Qt::CaseInsensitive) < 0;
    });
    QStringList rows;
    for (const auto* a : list) rows << a->id;
    if (rows == m_rows) {
        if (!m_rows.isEmpty()) emit dataChanged(index(0), index(int(m_rows.size()) - 1));
    } else {
        beginResetModel();
        m_rows = rows;
        endResetModel();
    }
    emit countChanged();
}

QVariant AppsModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_rows.size()) return {};
    const QString id = m_rows[index.row()];
    const AppConfig* c = config(id);
    if (!c) return {};
    switch (role) {
    case IdRole: return id;
    case NameRole: return c->name;
    case AuthorRole: return c->author;
    case LetterRole: return c->name.isEmpty() ? QString("?") : c->name.left(1).toUpper();
    case IconRole: return iconFor(id);
    case PinnedRole: return c->pinned;
    case CategoriesRole: return c->categories;
    case TrackOnlyRole: return c->options.trackOnly;
    case NoteRole: return c->options.note;
    case BusyRole: return m_jobs->busy(id);
    case PercentRole: return m_jobs->progress(id).percent;
    case StepRole: return m_jobs->progress(id).step;
    default: break;
    }
    const AppState s = m_core->state(id);
    switch (role) {
    case InstalledRole: return !s.installedVersion.isEmpty();
    case InstalledVersionRole: return displayVersion(s.installedVersion);
    case LatestVersionRole: return displayVersion(s.latestVersion);
    case HasUpdateRole: return hasUpdate(*c, s);
    case DevBuildRole: return s.devBuild;
    case ErrorRole: return s.lastError;
    case KindRole: return kindToString(c->options.trackOnly ? InstallKind::TrackOnly : s.kind);
    case LatestRole: return s.latestVersion;
    default: return {};
    }
}

QHash<int, QByteArray> AppsModel::roleNames() const {
    return {
        {IdRole, "appId"}, {NameRole, "name"}, {AuthorRole, "author"}, {LetterRole, "letter"}, {IconRole, "iconUrl"},
        {InstalledRole, "installed"}, {LatestRole, "latest"}, {InstalledVersionRole, "installedVersion"},
        {LatestVersionRole, "latestVersion"}, {HasUpdateRole, "hasUpdate"}, {DevBuildRole, "devBuild"},
        {ErrorRole, "error"}, {NoteRole, "note"}, {PinnedRole, "pinned"}, {CategoriesRole, "categories"}, {BusyRole, "busy"},
        {PercentRole, "percent"}, {StepRole, "step"}, {TrackOnlyRole, "trackOnly"}, {KindRole, "kind"},
    };
}

void AppsModel::setFilterText(const QString& t) {
    if (t == m_filter) return;
    m_filter = t; emit filterChanged(); rebuild();
}
void AppsModel::setSortKey(const QString& k) {
    if (k == m_sort) return;
    m_sort = k; emit filterChanged(); rebuild();
}
void AppsModel::setUpdatesOnly(bool on) {
    if (on == m_updatesOnly) return;
    m_updatesOnly = on; emit filterChanged(); rebuild();
}

int AppsModel::updateCount() const {
    int n = 0;
    for (const auto& a : m_apps) n += hasUpdate(a, m_core->state(a.id)) ? 1 : 0;
    return n;
}

QString AppsModel::lastChecked() const {
    QDateTime last;
    for (const auto& a : m_apps) {
        const auto t = m_core->state(a.id).lastCheck;
        if (t.isValid() && (!last.isValid() || t > last)) last = t;
    }
    return relativeTime(last);
}

void AppsModel::togglePin(const QString& id) {
    if (const AppConfig* c = config(id)) {
        AppConfig copy = *c; copy.pinned = !copy.pinned;
        m_core->updateApp(copy);
    }
}

void AppsModel::markUpdated(const QString& id) { m_core->markUpdated(id); }

QStringList AppsModel::allCategories() const {
    QStringList out;
    for (const auto& a : m_apps) for (const auto& c : a.categories) if (!out.contains(c)) out << c;
    out.sort(Qt::CaseInsensitive);
    return out;
}

} // namespace ftp

namespace ftp {
QVariantList AppsModel::updates() const {
    QVariantList out;
    for (const auto& a : m_apps) {
        const auto s = m_core->state(a.id);
        if (!hasUpdate(a, s)) continue;
        out << QVariantMap{{"appId", a.id}, {"name", a.name}, {"from", displayVersion(s.installedVersion)},
                           {"to", displayVersion(s.latestVersion)}};
    }
    return out;
}
} // namespace ftp
