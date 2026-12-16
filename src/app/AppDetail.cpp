#include "AppDetail.h"
#include "JobTracker.h"
#include "../core/install/kinds.h"
#include "../core/paths.h"
#include "../core/picker.h"
#include <QRegularExpression>

namespace ftp {

AppDetail::AppDetail(QObject* parent) : QObject(parent) {
    auto* core = Services::core;
    connect(core, &ICore::appsChanged, this, &AppDetail::refresh);
    connect(core, &ICore::stateChanged, this, [this](const QString& id) { if (id == m_id) refresh(); });
    connect(Services::jobs, &JobTracker::appProgressChanged, this, [this](const QString& id) {
        if (id == m_id) emit progressChanged();
    });
}

void AppDetail::setAppId(const QString& id) {
    if (id == m_id) return;
    m_id = id;
    m_releases.clear();
    m_releasesError.clear();
    emit appIdChanged();
    refresh();
    emit progressChanged();
    loadReleases();
}

void AppDetail::refresh() {
    const bool had = m_exists;
    m_exists = false;
    for (const auto& a : Services::core->apps()) if (a.id == m_id) { m_cfg = a; m_exists = true; }
    m_state = m_exists ? Services::core->state(m_id) : AppState{};
    emit changed();
    if (had && !m_exists) emit removed();
}

bool AppDetail::steamVisible() const {
    if (!installed() || trackOnly()) return false;
    // Installer apps make their own entry; if the core can't find it, the Steam controls stay hidden (PLAN §9).
    if (m_state.kind == InstallKind::Installer) return m_state.steamAppId.has_value();
    return true;
}

bool AppDetail::busy() const { return Services::jobs->busy(m_id); }
int AppDetail::percent() const { return Services::jobs->progress(m_id).percent; }
QString AppDetail::step() const { return Services::jobs->progress(m_id).step; }

void AppDetail::loadReleases() {
    if (m_id.isEmpty()) return;
    const int req = ++m_releasesRequest;
    m_releasesLoading = true;
    emit releasesChanged();
    Services::core->releases(m_id).then(this, [this, req](const Result<QList<Release>>& r) {
        if (req != m_releasesRequest) return;   // a newer request replaced this one
        m_releasesLoading = false;
        m_releases.clear();
        m_releasesError = r.error;
        static const QRegularExpression leadingV("^v(?=\\d)");
        const QString installedTag = QString(m_state.installedVersion).remove(leadingV);
        m_rels = r.ok() ? *r.value : QList<Release>{};
        if (r.ok()) {
            for (const auto& rel : *r.value) {
                QStringList assets;
                for (const auto& a : rel.assets) assets << a.name;
                const QString bare = QString(rel.tag).remove(leadingV);
                m_releases << QVariantMap{
                    {"tag", rel.tag}, {"title", rel.title.isEmpty() ? rel.tag : rel.title}, {"date", shortDate(rel.date)},
                    {"notes", rel.notes}, {"prerelease", rel.prerelease}, {"assets", assets},
                    {"isInstalled", !installedTag.isEmpty() && bare == installedTag},
                };
            }
        }
        emit releasesChanged();
        emit changed();
    });
}

bool AppDetail::noFrameDownload() const {
    if (m_rels.isEmpty()) return false;
    AppOptions o = m_cfg.options;
    o.trackOnly = false;
    return !picker::pick(m_rels, o).release;
}

QVariant AppDetail::latestRelease() const {
    if (m_rels.isEmpty()) return QVariant::fromValue(nullptr);
    picker::Pick p = picker::pick(m_rels, m_cfg.options);
    if (!p.release) p = picker::pick(m_rels, m_cfg.options, {}, false);
    const QString tag = p.release ? p.release->tag : m_rels.first().tag;
    for (const auto& r : m_releases) if (r.toMap()["tag"].toString() == tag) return r;
    return QVariant::fromValue(nullptr);
}

const Release* AppDetail::releaseFor(const QString& tag) const {
    if (!tag.isEmpty()) {
        for (const auto& r : m_rels) if (r.tag == tag) return &r;
        return nullptr;
    }
    const picker::Pick any = picker::pick(m_rels, m_cfg.options, {}, false);
    if (!any.release) return nullptr;
    for (const auto& r : m_rels) if (r.tag == any.release->tag) return &r;
    return nullptr;
}

QString AppDetail::downloadsTag(const QString& tag) const {
    const Release* r = releaseFor(tag);
    return r ? r->tag : QString();
}

QVariantList AppDetail::downloads(const QString& tag) const {
    const Release* r = releaseFor(tag);
    if (!r) return {};
    // What the default pick would take is Recommended (the keyboard's tarball, not its installer AppImage).
    const QList<Asset> best = picker::candidates(r->assets, {});
    QVariantList out;
    for (const auto& a : r->assets) {
        const picker::Fit f = picker::fit(a.name);
        if (f == picker::Fit::None) continue;
        out << QVariantMap{
            {"name", a.name},
            {"size", a.size > 0 ? QStringLiteral("%1 MB").arg(qMax<qint64>(1, a.size / 1048576)) : QString()},
            {"fit", f == picker::Fit::X86       ? "x86"
                    : f == picker::Fit::Windows ? "windows"
                    : f == picker::Fit::Android ? "android"
                                                : "frame"},
            {"recommended", best.size() == 1 && best.first().name == a.name},
        };
    }
    std::stable_sort(out.begin(), out.end(), [](const QVariant& x, const QVariant& y) {
        return x.toMap()["recommended"].toBool() && !y.toMap()["recommended"].toBool();
    });
    return out;
}

void AppDetail::installFile(const QString& tag, const QString& name) {
    if (!m_exists || name.isEmpty()) return;
    // Refused before anything is saved or downloaded.
    if (!picker::refusal(name).isEmpty()) {
        emit Services::jobs->message(tr("Windows installers can't be installed here. Pick a portable build."), true);
        return;
    }
    AppConfig c = m_cfg;
    c.options.assetRegex = picker::filterFor(name, tag);
    c.options.trackOnly = false;
    // The kind follows the file: an APK, a Windows build, an AppImage, or an archive (its install.sh, else a
    // library app). Another kind finds its program again.
    const picker::Fit f = picker::fit(name);
    c.options.kind = f == picker::Fit::Android    ? InstallKind::Android
                     : f == picker::Fit::Windows  ? InstallKind::Windows
                     : picker::isAppImage(name)   ? InstallKind::AppImage
                                                  : InstallKind::Auto;
    if (c.options.kind != m_cfg.options.kind) c.options.program.clear();
    c.options.note.clear();
    Services::core->updateApp(c);
    Services::jobs->install(m_id, tag == downloadsTag() ? QString() : tag);
}

bool AppDetail::leptonInstalled() const { return ftp::install::leptonInstalled(Paths::fromEnvironment().home); }

void AppDetail::install(const QString& tag) { Services::jobs->install(m_id, tag); }
void AppDetail::check() { Services::jobs->check(m_id); }
void AppDetail::rollback() { Services::jobs->rollback(m_id); }
void AppDetail::cancel() { Services::jobs->cancelApp(m_id); }
void AppDetail::addToSteam() { Services::jobs->addToSteam(m_id); }
void AppDetail::removeFromSteam() { Services::jobs->removeFromSteam(m_id); }
void AppDetail::markUpdated() { Services::core->markUpdated(m_id); }
void AppDetail::remove(bool runUninstaller) { Services::jobs->remove(m_id, runUninstaller); }

void AppDetail::setPinned(bool on) {
    if (!m_exists || m_cfg.pinned == on) return;
    AppConfig c = m_cfg; c.pinned = on;
    Services::core->updateApp(c);
}

void AppDetail::setCategories(const QStringList& cats) {
    if (!m_exists) return;
    AppConfig c = m_cfg;
    c.categories.clear();
    for (auto s : cats) if (!(s = s.trimmed()).isEmpty() && !c.categories.contains(s)) c.categories << s;
    Services::core->updateApp(c);
}

void AppDetail::setOption(const QString& key, const QVariant& value) {
    if (!m_exists) return;
    AppConfig c = m_cfg;
    c.options = optionsFromMap({{key, value}}, c.options);
    Services::core->updateApp(c);
}

} // namespace ftp
