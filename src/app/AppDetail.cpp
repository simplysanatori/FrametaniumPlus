#include "AppDetail.h"
#include "JobTracker.h"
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
    });
}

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
