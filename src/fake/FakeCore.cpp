#include "FakeCore.h"
#include <QPromise>

namespace ftp {

template <typename T> static QFuture<Result<T>> ready(T v) {
    QPromise<Result<T>> p; p.start(); p.addResult(Result<T>{std::move(v), {}}); p.finish(); return p.future();
}

FakeCore::FakeCore(QObject* parent) : ICore(parent) {
    auto add = [this](QString id, QString name, QString author, QString inst, QString latest, InstallKind kind, bool dev = false) {
        AppConfig c; c.id = id; c.name = name; c.author = author; c.url = "https://github.com/" + author + "/" + name;
        c.options.kind = kind; m_apps << c;
        AppState s; s.installedVersion = inst; s.latestVersion = latest; s.kind = kind; s.devBuild = dev;
        s.updateAvailable = !inst.isEmpty() && inst != latest && !dev; s.lastCheck = QDateTime::currentDateTime();
        m_state[id] = s;
    };
    add("azahar", "AzaharVR", "simplysanatori", "1.5.2", "1.5.2", InstallKind::Installer);
    add("moonlight", "moonlight-xr-steam-frame", "simplysanatori", "1.3.4", "1.4.0", InstallKind::Installer);
    add("awakeningframe", "AwakeningFrame", "simplysanatori", "0.2.1-12-gabc1234", "0.2.1", InstallKind::Installer, true);
    add("bsmanager", "bs-manager", "DaVarga", "1.5.0-frame.10", "1.5.0-frame.10", InstallKind::AppImage);
    add("frameyap", "frame-yap", "baketnk", "", "0.3.0", InstallKind::Installer);
    m_state["frameyap"].lastError = "No arm64 Linux download in the latest release";
}

QFuture<Result<AppConfig>> FakeCore::resolveUrl(const QString& url, const AppOptions& options) {
    AppConfig c; c.url = url; c.options = options;
    const auto parts = QString(url).remove("https://github.com/").split('/');
    if (parts.size() < 2) { QPromise<Result<AppConfig>> p; p.start(); p.addResult(Result<AppConfig>{{}, "Not a GitHub repo link"}); p.finish(); return p.future(); }
    c.author = parts[0]; c.name = parts[1]; c.id = parts[1].toLower();
    return ready(c);
}

QFuture<Result<QList<Release>>> FakeCore::releases(const QString& id) {
    QList<Release> rs;
    for (int i = 0; i < 3; ++i) {
        Release r; r.tag = QString("v1.%1.0").arg(3 - i); r.title = r.tag; r.date = QDateTime::currentDateTime().addDays(-7 * i);
        r.notes = "## Changes\n- Fixed a thing in " + id + "\n- Faster start";
        r.assets << Asset{id + "-" + r.tag + "-linux-arm64.tar.gz", "https://example.invalid/a", 12345678, "abc"};
        rs << r;
    }
    return ready(rs);
}

QFuture<Result<QList<CatalogEntry>>> FakeCore::catalog(bool) {
    QList<CatalogEntry> es;
    auto e = [&](QString name, QString author, QString section, bool inst, QString desc) {
        CatalogEntry c; c.config.name = name; c.config.author = author; c.config.id = name.toLower();
        c.config.url = "https://github.com/" + author + "/" + name; c.section = section; c.installable = inst; c.checked = true;
        c.description = desc; c.origin = "awesome-steam-frame"; es << c;
    };
    e("framemate", "nailuj05", "Companion Apps", true, "Mirror the headset to your phone");
    e("frametop", "DeeJanuz", "Controls", true, "Multi-screen KDE Plasma desktop");
    e("frame-eyecal", "Shark1nat0r", "Calibration", false, "Eye tracking calibration");
    return ready(es);
}

QFuture<Result<QList<ArtCandidate>>> FakeCore::searchArt(const QString&, ArtKind kind) {
    QList<ArtCandidate> a;
    for (int i = 0; i < 6; ++i) a << ArtCandidate{kind, QString::number(i), {}, {}, "image/png", "someone"};
    return ready(a);
}

QFuture<Result<QList<AppConfig>>> FakeCore::searchGithub(const QString& q) {
    AppConfig c; c.author = "someone"; c.name = q; c.url = "https://github.com/someone/" + q; c.id = q.toLower();
    return ready(QList<AppConfig>{c});
}

void FakeCore::addApp(const AppConfig& c) { m_apps << c; m_state[c.id] = {}; emit appsChanged(); }
void FakeCore::updateApp(const AppConfig& c) {
    for (auto& a : m_apps) if (a.id == c.id) a = c;
    emit appsChanged();
}
void FakeCore::markUpdated(const QString& id) {
    auto& s = m_state[id]; s.installedVersion = s.latestVersion; s.updateAvailable = false; emit stateChanged(id);
}

JobId FakeCore::fakeJob(const QString& appId, const QString& step, std::function<void()> done) {
    const JobId job = m_next++;
    m_running << job;
    auto* t = new QTimer(this);
    auto pct = std::make_shared<int>(0);
    connect(t, &QTimer::timeout, this, [=, this] {
        *pct += 10;
        emit jobProgress(job, appId, step, *pct);
        if (*pct >= 100) {
            t->deleteLater(); done(); m_running.removeAll(job);
            emit appFinished(job, appId, true, {});
            emit jobFinished(job, true, {});
        }
    });
    t->start(150);
    return job;
}

JobId FakeCore::checkAll() {
    return fakeJob({}, "Checking for updates", [this] { for (auto& c : m_apps) { m_state[c.id].lastCheck = QDateTime::currentDateTime(); emit stateChanged(c.id); } });
}
JobId FakeCore::check(const QString& id) { return fakeJob(id, "Checking", [=, this] { emit stateChanged(id); }); }
JobId FakeCore::install(const QString& id, const QString& tag) {
    return fakeJob(id, "Installing", [=, this] {
        auto& s = m_state[id]; s.previousVersion = s.installedVersion;
        s.installedVersion = tag.isEmpty() ? (s.latestVersion.isEmpty() ? "1.0.0" : s.latestVersion) : tag;
        s.updateAvailable = false; s.devBuild = false; s.lastError.clear(); emit stateChanged(id);
    });
}
JobId FakeCore::updateAll() {
    for (auto& c : m_apps) if (m_state[c.id].updateAvailable) install(c.id);
    return fakeJob({}, "Updating", [] {});
}
JobId FakeCore::rollback(const QString& id) {
    return fakeJob(id, "Rolling back", [=, this] { auto& s = m_state[id]; std::swap(s.installedVersion, s.previousVersion); emit stateChanged(id); });
}
JobId FakeCore::removeApp(const QString& id, bool) {
    return fakeJob(id, "Removing", [=, this] { m_apps.removeIf([&](const AppConfig& c) { return c.id == id; }); m_state.remove(id); emit appsChanged(); });
}
JobId FakeCore::addToSteam(const QString& id) { return fakeJob(id, "Adding to Steam", [=, this] { m_state[id].steamAppId = 3079992794u; emit stateChanged(id); }); }
JobId FakeCore::removeFromSteam(const QString& id) { return fakeJob(id, "Removing from Steam", [=, this] { m_state[id].steamAppId.reset(); emit stateChanged(id); }); }
JobId FakeCore::applyArt(const QString& id, const ArtCandidate&) { return fakeJob(id, "Setting art", [] {}); }
void FakeCore::cancel(JobId) {}
void FakeCore::confirm(JobId, const QString&) {}

} // namespace ftp
