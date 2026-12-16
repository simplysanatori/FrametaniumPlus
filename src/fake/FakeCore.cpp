#include "FakeCore.h"
#include <QBuffer>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPromise>
#include <QRegularExpression>
#include <memory>

namespace ftp {

namespace {
// Fake delay before an answer, so loading states can be seen. FTPLUS_FAKE_FAST=1 skips the delays.
int delayMs(int ms) { return qEnvironmentVariableIsSet("FTPLUS_FAKE_FAST") ? 0 : ms; }

template <typename T> QFuture<Result<T>> later(QObject* ctx, int ms, std::function<Result<T>()> make) {
    auto p = std::make_shared<QPromise<Result<T>>>();
    p->start();
    QTimer::singleShot(delayMs(ms), ctx, [p, make] { p->addResult(make()); p->finish(); });
    return p->future();
}
// The repos the fake GitHub knows about (search and preview).
const QStringList& repoPool() {
    static const QStringList pool{"simplysanatori/AzaharVR", "simplysanatori/BaijiVR", "simplysanatori/AwakeningFrame",
                                  "nailuj05/framemate", "DeeJanuz/frametop", "savage-wind/SavageWind",
                                  "ivan-hc/FramePlayerX", "baketnk/frame-yap", "DaVarga/bs-manager",
                                  "Shark1nat0r/frame-eyecal", "simplysanatori/KartFrame", "simplysanatori/moonlight-xr-steam-frame"};
    return pool;
}
template <typename T> Result<T> ok(T v) { return Result<T>{std::move(v), {}}; }
template <typename T> Result<T> fail(QString e) { return Result<T>{std::nullopt, std::move(e)}; }

QString kindName(InstallKind k) {
    switch (k) {
    case InstallKind::Installer: return "installer";
    case InstallKind::LibraryApp: return "library";
    case InstallKind::AppImage: return "appimage";
    case InstallKind::TrackOnly: return "track";
    case InstallKind::Android: return "android";
    case InstallKind::Windows: return "windows";
    default: return "auto";
    }
}
InstallKind kindFrom(const QString& s) {
    if (s == "installer") return InstallKind::Installer;
    if (s == "library") return InstallKind::LibraryApp;
    if (s == "appimage") return InstallKind::AppImage;
    if (s == "track") return InstallKind::TrackOnly;
    if (s == "android") return InstallKind::Android;
    if (s == "windows") return InstallKind::Windows;
    return InstallKind::Auto;
}

QString pngDataUrl(int w, int h, QColor c, const QString& label) {
    QImage img(w, h, QImage::Format_ARGB32);
    img.fill(c);
    QPainter p(&img);
    p.setPen(Qt::white);
    QFont f; f.setPixelSize(qMax(10, qMin(w, h) / 5)); p.setFont(f);
    p.drawText(img.rect(), Qt::AlignCenter, label);
    p.end();
    QByteArray bytes; QBuffer buf(&bytes); buf.open(QIODevice::WriteOnly); img.save(&buf, "PNG");
    return "data:image/png;base64," + QString::fromLatin1(bytes.toBase64());
}
} // namespace

FakeCore::FakeCore(QObject* parent) : ICore(parent) {
    const auto now = QDateTime::currentDateTime();
    auto add = [&](QString id, QString name, QString author, QString inst, QString latest, InstallKind kind) -> AppState& {
        AppConfig c; c.id = id; c.name = name; c.author = author; c.url = "https://github.com/" + author + "/" + name;
        c.options.kind = kind; m_apps << c;
        AppState s; s.installedVersion = inst; s.latestVersion = latest; s.kind = kind;
        s.updateAvailable = !inst.isEmpty() && inst != latest; s.lastCheck = now.addSecs(-42 * 60);
        s.latestDate = now.addDays(-3); s.installedAt = inst.isEmpty() ? QDateTime() : now.addDays(-20);
        s.verified = !inst.isEmpty();
        if (!inst.isEmpty()) s.installPath = QString("~/Applications/%1").arg(id);
        m_state[id] = s;
        return m_state[id];
    };
    auto cfg = [&](const QString& id) -> AppConfig& { for (auto& a : m_apps) if (a.id == id) return a; return m_apps.first(); };

    add("azahar", "AzaharVR", "simplysanatori", "1.5.2", "1.5.2", InstallKind::Installer).steamAppId = 3079992794u;
    cfg("azahar").pinned = true; cfg("azahar").categories = {"Emulators"};
    m_trusted << "azahar";

    auto& ml = add("moonlight", "moonlight-xr-steam-frame", "simplysanatori", "1.3.4", "1.4.0", InstallKind::Installer);
    ml.previousVersion = "1.3.3";
    cfg("moonlight").categories = {"Streaming"};
    cfg("moonlight").options.processes = {"moonlight-xr"};
    m_trusted << "moonlight";
    m_running << "moonlight";

    auto& af = add("awakeningframe", "AwakeningFrame", "simplysanatori", "0.2.1-12-gabc1234", "0.2.1", InstallKind::Installer);
    af.devBuild = true; af.updateAvailable = false;
    cfg("awakeningframe").categories = {"Emulators"};
    m_trusted << "awakeningframe";

    auto& bs = add("bsmanager", "bs-manager", "DaVarga", "1.5.0-frame.9", "1.5.0-frame.10", InstallKind::AppImage);
    bs.steamAppId = 2268937225u; bs.previousVersion = "1.5.0-frame.8"; bs.verified = false;
    cfg("bsmanager").categories = {"Games", "Mods"};

    auto& fy = add("frameyap", "frame-yap", "baketnk", "", "0.3.0", InstallKind::Installer);
    fy.lastError = "No arm64 Linux download in v0.3.0";

    add("savagewind", "SavageWind", "savage-wind", "", "0.4.2", InstallKind::LibraryApp);
    cfg("savagewind").categories = {"Games"};

    add("framemate", "framemate", "nailuj05", "", "0.5.0", InstallKind::Installer);

    auto& fpx = add("frameplayerx", "FramePlayerX", "ivan-hc", "0.22.0", "0.22.0", InstallKind::TrackOnly);
    fpx.verified = false;
    cfg("frameplayerx").options.trackOnly = true;
    cfg("frameplayerx").options.note = "Updates itself";
    cfg("frameplayerx").categories = {"Media"};

    // FTPLUS_FAKE_EMPTY: a first start, with Frametanium and an Obtainium export to bring over.
    if (qEnvironmentVariableIsSet("FTPLUS_FAKE_EMPTY")) {
        m_parked = m_apps;
        m_apps.clear();
        m_others = {{"frametanium", "Frametanium", 7, {}}, {"obtainium", "Obtainium", 3, "/home/you/Downloads/obtainium-export-2026-12-01.json"}};
        const QString only = qEnvironmentVariable("FTPLUS_FAKE_EMPTY");   // or just one: FTPLUS_FAKE_EMPTY=obtainium
        if (only != "1") m_others.removeIf([&](const OtherManager& m) { return m.key != only; });
    }
}

QList<OtherManager> FakeCore::otherManagers() const { return m_others; }

ImportReport FakeCore::importFromManager(const QString& key) {
    ImportReport r;
    m_others.removeIf([&](const OtherManager& m) { return m.key == key; });
    for (const auto& c : std::as_const(m_parked)) { m_apps << c; r.added++; }
    m_parked.clear();
    emit appsChanged();
    return r;
}

QString FakeCore::nameOf(const QString& id) const {
    for (const auto& a : m_apps) if (a.id == id) return a.name;
    return id;
}

bool FakeCore::hasUpdate(const QString& id) const {
    const auto s = m_state.value(id);
    bool track = false;
    for (const auto& a : m_apps) if (a.id == id) track = a.options.trackOnly;
    return s.updateAvailable && !s.devBuild && !track;
}

// ---- queries ----

QFuture<Result<ResolvedApp>> FakeCore::resolveUrl(const QString& url, const AppOptions& options) {
    return later<ResolvedApp>(this, 600, [url, options]() -> Result<ResolvedApp> {
        static const QRegularExpression re(R"(^(?:https?://)?(?:www\.)?(?:github\.com/)?([\w.-]+)/([\w.-]+?)(?:\.git)?/?$)");
        const auto m = re.match(url.trimmed());
        if (!m.hasMatch()) return fail<ResolvedApp>("Not a GitHub link");
        QString found;
        for (const auto& p : repoPool()) if (p.compare(m.captured(1) + "/" + m.captured(2), Qt::CaseInsensitive) == 0) found = p;
        if (found.isEmpty()) return fail<ResolvedApp>("Repo not found");
        AppConfig c; c.author = found.section('/', 0, 0); c.name = found.section('/', 1); c.id = c.name.toLower();
        c.url = "https://github.com/" + c.author + "/" + c.name; c.options = options;
        ResolvedApp r;
        r.installable = !found.endsWith("/frame-eyecal") && !found.endsWith("/frame-yap");
        r.latestVersion = r.installable ? "1.0.0" : "0.3.0";
        if (r.installable) r.assetName = c.name.toLower() + "-1.0.0-linux-arm64.tar.gz";
        else { c.options.trackOnly = true; c.options.kind = InstallKind::TrackOnly; }
        r.config = c;
        return ok(r);
    });
}

QFuture<Result<QList<Release>>> FakeCore::releases(const QString& id) {
    const auto latest = m_state.value(id).latestVersion;
    return later<QList<Release>>(this, 400, [id, latest]() -> Result<QList<Release>> {
        if (id == "frameyap") {
            Release r; r.tag = "v0.3.0"; r.title = "0.3.0"; r.date = QDateTime::currentDateTime().addDays(-3);
            r.notes = "No arm64 build this time."; r.assets << Asset{"frame-yap-0.3.0.apk", {}, 4200000, {}}
                << Asset{"frame-yap-0.3.0-x86_64.AppImage", {}, 61000000, {}} << Asset{"frame-yap-0.3.0-windows.zip", {}, 52000000, {}}
                << Asset{"SHA256SUMS", {}, 200, {}};
            return ok(QList<Release>{r});
        }
        QList<Release> rs;
        const QStringList tags{latest.isEmpty() ? "1.0.0" : latest, "1.3.4", "1.3.3", "1.2.0"};
        for (int i = 0; i < tags.size(); ++i) {
            Release r; r.tag = "v" + tags[i]; r.title = tags[i]; r.date = QDateTime::currentDateTime().addDays(-3 - 9 * i);
            r.prerelease = (i == 2);
            r.notes = QString("## What's new\n\n- Faster start on the Frame\n- Fixed the menu not opening after a resume\n"
                              "- Controller bindings for **%1**\n\n### Notes\n\nRun `install.sh` again after updating if "
                              "the Steam entry is missing. Details in [the wiki](https://github.com/example/wiki).").arg(id);
            r.assets << Asset{id + "-" + tags[i] + "-linux-arm64.tar.gz", "https://example.invalid/a", 48'000'000 + i * 1000, i == 0 ? "ab12" : QString()};
            r.assets << Asset{id + "-" + tags[i] + "-windows-x64.zip", "https://example.invalid/b", 51'000'000, {}};
            rs << r;
        }
        return ok(rs);
    });
}

QFuture<Result<QList<CatalogEntry>>> FakeCore::catalog(bool) {
    QSet<QString> added;
    for (const auto& a : m_apps) added << a.id;
    return later<QList<CatalogEntry>>(this, 500, [added]() -> Result<QList<CatalogEntry>> {
        QList<CatalogEntry> es;
        auto e = [&](QString name, QString author, QString section, bool inst, QString desc, QString origin = "awesome-steam-frame",
                     bool checked = true) {
            CatalogEntry c; c.config.name = name; c.config.author = author; c.config.id = name.toLower();
            c.config.url = "https://github.com/" + author + "/" + name; c.section = section; c.installable = inst && checked;
            c.checked = checked; c.description = desc; c.origin = origin; c.added = added.contains(c.config.id); es << c;
        };
        e("AzaharVR", "simplysanatori", "Emulators", true, "3DS emulator in VR", "catalog");
        e("AwakeningFrame", "simplysanatori", "Emulators", true, "Link's Awakening in 3D", "catalog");
        e("BaijiVR", "simplysanatori", "Emulators", true, "GameCube and Wii in VR", "catalog");
        e("framemate", "nailuj05", "Companion Apps", true, "Mirror the headset to your phone");
        e("frametop", "DeeJanuz", "Desktop", true, "Multi-screen KDE Plasma desktop", "awesome-steam-frame", false);   // not checked yet
        e("frame-eyecal", "Shark1nat0r", "Calibration", false, "Eye tracking calibration");
        e("framecorder", "someone", "Tools", true, "Record the headset view");
        e("FrameYap", "baketnk", "Tools", false, "Voice chat overlay");
        return ok(es);
    });
}

QFuture<Result<QList<CatalogEntry>>> FakeCore::discoverMore(bool) {
    auto base = catalog(false);
    return later<QList<CatalogEntry>>(this, 2500, [base]() -> Result<QList<CatalogEntry>> {
        QList<CatalogEntry> es = base.isFinished() && base.result().ok() ? *base.result().value : QList<CatalogEntry>{};
        int stars = 120;
        for (const QString n : {"frame-perf-overlay", "frame-mic-tuner", "steam-frame-notify"}) {
            CatalogEntry c; c.config.name = c.config.id = n; c.config.author = "someone"; c.config.url = "https://github.com/someone/" + n;
            c.section = "More on GitHub"; c.origin = "github"; c.installable = c.checked = true; c.stars = stars; stars -= 45;
            c.description = "Found on GitHub"; es << c;
        }
        return ok(es);
    });
}

QFuture<Result<QList<ArtCandidate>>> FakeCore::searchArt(const QString& id, ArtKind kind) {
    return later<QList<ArtCandidate>>(this, 500, [id, kind]() -> Result<QList<ArtCandidate>> {
        if (id == "frameyap") return fail<QList<ArtCandidate>>("SteamGridDB found nothing for this name");
        QSize sz;
        switch (kind) {
        case ArtKind::Portrait: sz = {120, 180}; break;
        case ArtKind::Wide: sz = {230, 107}; break;
        case ArtKind::Hero: sz = {240, 78}; break;
        case ArtKind::Logo: sz = {200, 80}; break;
        case ArtKind::Icon: sz = {96, 96}; break;
        }
        static const QColor colors[] = {QColor("#3949ab"), QColor("#00897b"), QColor("#8e24aa"), QColor("#f4511e"),
                                        QColor("#6d4c41"), QColor("#546e7a"), QColor("#c0ca33"), QColor("#d81b60")};
        QList<ArtCandidate> a;
        for (int i = 0; i < 8; ++i) {
            const auto url = pngDataUrl(sz.width(), sz.height(), colors[i], QString("%1 #%2").arg(id).arg(i + 1));
            a << ArtCandidate{kind, QString::number(i), url, url, "image/png", QString("artist%1").arg(i + 1)};
        }
        return ok(a);
    });
}

QFuture<Result<QList<AppConfig>>> FakeCore::searchGithub(const QString& q) {
    return later<QList<AppConfig>>(this, 350, [q]() -> Result<QList<AppConfig>> {
        QList<AppConfig> out;
        for (const auto& p : repoPool()) {
            if (!p.contains(q, Qt::CaseInsensitive)) continue;
            AppConfig c; const auto parts = p.split('/'); c.author = parts[0]; c.name = parts[1];
            c.url = "https://github.com/" + p; c.id = c.name.toLower(); out << c;
        }
        return ok(out);
    });
}

// ---- config ----

void FakeCore::addApp(const AppConfig& c) {
    for (const auto& a : m_apps) if (a.id == c.id) { updateApp(c); return; }
    m_apps << c;
    AppState s; s.latestVersion = "1.0.0"; s.latestDate = QDateTime::currentDateTime().addDays(-1);
    s.lastCheck = QDateTime::currentDateTime(); s.kind = c.options.trackOnly ? InstallKind::TrackOnly : c.options.kind;
    m_state[c.id] = s;
    emit appsChanged();
}
void FakeCore::updateApp(const AppConfig& c) {
    for (auto& a : m_apps) if (a.id == c.id) a = c;
    emit appsChanged();
}
void FakeCore::markUpdated(const QString& id) {
    auto& s = m_state[id]; s.installedVersion = s.latestVersion; s.updateAvailable = false; emit stateChanged(id);
}

QByteArray FakeCore::exportJson() const {
    QJsonArray arr;
    for (const auto& a : m_apps) {
        QJsonObject o{{"id", a.id}, {"name", a.name}, {"author", a.author}, {"url", a.url},
                      {"categories", QJsonArray::fromStringList(a.categories)}, {"pinned", a.pinned},
                      {"kind", kindName(a.options.kind)}, {"trackOnly", a.options.trackOnly}};
        arr << o;
    }
    return QJsonDocument(QJsonObject{{"apps", arr}}).toJson();
}

ImportReport FakeCore::importJson(const QByteArray& data) {
    ImportReport r;
    QJsonParseError err;
    const auto doc = QJsonDocument::fromJson(data, &err);
    if (err.error != QJsonParseError::NoError) { r.messages << "Not a JSON file: " + err.errorString(); return r; }
    QJsonArray arr = doc.isArray() ? doc.array() : doc.object().value("apps").toArray();
    for (const auto& v : arr) {
        const auto o = v.toObject();
        QString url = o.value("url").toString();
        if (url.isEmpty() && o.contains("repo")) url = "https://github.com/" + o.value("repo").toString();
        if (!url.contains("github.com")) { r.skipped++; r.messages << QString("%1: not a GitHub app").arg(o.value("name").toString()); continue; }
        AppConfig c; c.url = url; const auto parts = QString(url).remove("https://github.com/").split('/');
        c.author = parts.value(0); c.name = o.value("name").toString(parts.value(1)); c.id = o.value("id").toString(c.name.toLower());
        c.options.kind = kindFrom(o.value("kind").toString());
        bool exists = false;
        for (const auto& a : m_apps) exists |= a.id == c.id;
        if (exists) { r.updated++; updateApp(c); } else { r.added++; addApp(c); }
    }
    return r;
}

// ---- jobs ----

JobId FakeCore::startJob(QList<Stage> stages) {
    const JobId id = m_next++;
    Job j; j.stages = std::move(stages);
    QSet<QString> appIds;
    for (const auto& s : j.stages) appIds << s.appId;
    j.multi = appIds.size() > 1;
    j.timer = new QTimer(this);
    connect(j.timer, &QTimer::timeout, this, [this, id] { advance(id); });
    m_jobs.insert(id, j);
    QTimer::singleShot(0, this, [this, id] { advance(id); });
    return id;
}

void FakeCore::advance(JobId id) {
    auto it = m_jobs.find(id);
    if (it == m_jobs.end() || it->waiting) return;
    Job& j = *it;
    if (j.index >= j.stages.size()) {
        finishJob(id, j.failures == 0, j.failures ? QString("%1 failed").arg(j.failures) : QString());
        return;
    }
    Stage& s = j.stages[j.index];
    if (j.tick == 0 && s.action) {
        QString error;
        if (!s.action(error)) {
            if (!j.multi) { emit appFinished(id, s.appId, false, error); finishJob(id, false, error); return; }
            skipApp(j, id, s.appId, error);
            return;
        }
    }
    if (s.confirm && j.tick == 0) {
        j.waiting = true;
        j.timer->stop();
        QVariantMap d = s.details;
        d.insert("appId", s.appId);
        emit needsConfirm(id, *s.confirm, d);
        return;
    }
    if (s.ticks > 0 && j.tick < s.ticks) {
        j.tick++;
        emit jobProgress(id, s.appId, s.step, j.tick * 100 / s.ticks);
        j.timer->start(delayMs(s.tickMs));
        return;
    }
    if (s.appDone) emit appFinished(id, s.appId, true, {});
    j.index++;
    j.tick = 0;
    j.timer->start(0);
}

// Multi-app job: this app failed or was skipped; carry on with the next one.
void FakeCore::skipApp(Job& j, JobId id, const QString& appId, const QString& error) {
    const bool skipped = error.startsWith("skipped: ");   // api.h: a skip is ok
    if (!skipped) j.failures++;
    emit appFinished(id, appId, skipped, error);
    while (j.index < j.stages.size() && j.stages[j.index].appId == appId) j.index++;
    j.tick = 0;
    j.waiting = false;
    j.timer->start(0);
}

void FakeCore::finishJob(JobId id, bool ok, const QString& message) {
    auto j = m_jobs.take(id);
    if (j.timer) j.timer->deleteLater();
    emit jobFinished(id, ok, message);
}

QList<FakeCore::Stage> FakeCore::installStages(const QString& id, const QString& tag) {
    QList<Stage> st;
    const auto state = m_state.value(id);
    const bool slow = id == "bsmanager";
    auto step = [&](QString text, int ticks) { Stage s; s.appId = id; s.step = text; s.ticks = ticks; s.tickMs = slow ? 300 : 90; st << s; };

    if (m_running.contains(id)) {
        Stage s; s.appId = id; s.confirm = ConfirmKind::CloseRunningApp;
        s.details = {{"name", nameOf(id)}, {"process", "moonlight-xr"}};
        s.onAnswer = [this, id](const QString& a) { if (a == "yes") m_running.remove(id); };
        st << s;
    }
    {
        Stage s; s.appId = id;
        s.action = [this, id](QString& e) {
            if (id == "frameyap") { e = "No arm64 Linux download in v0.3.0"; m_state[id].lastError = e; emit stateChanged(id); return false; }
            return true;
        };
        st << s;
    }
    if (id == "bsmanager" && qEnvironmentVariableIsSet("FTPLUS_FAKE_FAIL")) {
        // FTPLUS_FAKE_FAIL=1: the slow download fails its digest check halfway.
        step("Downloading 142 MB", 12);
        Stage f; f.appId = id;
        f.action = [this, id](QString& e) { e = "The download doesn't match its sha256"; m_state[id].lastError = e; emit stateChanged(id); return false; };
        st << f;
    }
    if (id == "savagewind") {
        Stage a; a.appId = id; a.confirm = ConfirmKind::PickAsset;
        a.details = {{"choices", QStringList{"SavageWind-0.4.2-aarch64.AppImage", "SavageWind-0.4.2-linux-arm64.tar.gz"}}};
        st << a;
    }
    step(slow ? "Downloading 142 MB" : "Downloading", slow ? 30 : 10);
    step("Checking the download", 3);
    if (state.kind == InstallKind::Installer && !m_trusted.contains(id)) {
        Stage t; t.appId = id; t.confirm = ConfirmKind::TrustInstaller;
        t.details = {{"repo", "nailuj05/framemate"}, {"scriptPath", "framemate-0.5.0/install.sh"},
                     {"firstLines", "#!/usr/bin/env bash\nset -euo pipefail\nHERE=\"$(cd \"$(dirname \"$0\")\" && pwd)\"\n"
                                    "flatpak install --user -y \"$HERE/dev.framemate.Agent.flatpak\"\n"
                                    "mkdir -p \"$HOME/.local/share/applications\"\ncp \"$HERE/framemate.desktop\" \"$HOME/.local/share/applications/\""}};
        t.onAnswer = [this, id](const QString& a) { if (a == "yes") m_trusted << id; };
        st << t;
    }
    if (id == "savagewind") {
        Stage p; p.appId = id; p.confirm = ConfirmKind::PickProgram;
        p.details = {{"choices", QStringList{"bin/savagewind", "bin/savagewind-launcher.sh"}}};
        st << p;
    }
    step("Installing", slow ? 8 : 6);
    {
        Stage done; done.appId = id; done.appDone = true;
        done.action = [this, id, tag](QString&) {
            auto& s = m_state[id];
            if (!s.installedVersion.isEmpty()) s.previousVersion = s.installedVersion;
            s.installedVersion = tag.isEmpty() ? s.latestVersion : QString(tag).remove(QRegularExpression("^v"));
            s.installedAt = QDateTime::currentDateTime();
            s.updateAvailable = false; s.devBuild = false; s.lastError.clear(); s.verified = id != "bsmanager";
            s.installPath = "~/Applications/" + id;
            emit stateChanged(id);
            return true;
        };
        st << done;
    }
    if (id == "savagewind") step("Adding to Steam", 4);
    return st;
}

JobId FakeCore::checkAll() {
    QList<Stage> st;
    for (const auto& c : m_apps) {
        Stage s; s.appId = c.id; s.step = "Checking"; s.ticks = 2; s.tickMs = 80; s.appDone = true;
        const auto id = c.id;
        s.action = [this, id](QString& e) {
            auto& st = m_state[id];
            st.lastCheck = QDateTime::currentDateTime();
            if (id == "frameyap") { e = "No arm64 Linux download in v0.3.0"; st.lastError = e; emit stateChanged(id); return false; }
            emit stateChanged(id);
            return true;
        };
        st << s;
    }
    return startJob(st);
}

JobId FakeCore::check(const QString& id) {
    Stage s; s.appId = id; s.step = "Checking"; s.ticks = 4;
    s.action = [this, id](QString&) { m_state[id].lastCheck = QDateTime::currentDateTime(); emit stateChanged(id); return true; };
    return startJob({s});
}

JobId FakeCore::install(const QString& id, const QString& tag) { return startJob(installStages(id, tag)); }

JobId FakeCore::updateAll() {
    QList<Stage> st;
    for (const auto& c : m_apps) if (hasUpdate(c.id)) st << installStages(c.id, {});
    return startJob(st);
}

JobId FakeCore::rollback(const QString& id) {
    Stage s; s.appId = id; s.step = "Rolling back"; s.ticks = 8;
    Stage d; d.appId = id;
    d.action = [this, id](QString& e) {
        auto& st = m_state[id];
        if (st.previousVersion.isEmpty()) { e = "No previous version"; return false; }
        std::swap(st.installedVersion, st.previousVersion);
        st.updateAvailable = st.installedVersion != st.latestVersion; emit stateChanged(id); return true;
    };
    return startJob({s, d});
}

UninstallPlan FakeCore::uninstallPlan(const QString& id) const {
    UninstallPlan p;
    const AppState st = m_state.value(id);
    if (st.installedVersion.isEmpty()) { p.blocked = "it isn't installed"; return p; }
    if (st.kind == InstallKind::Installer) p.script = "/home/you/Games/" + id + "/app/uninstall.sh";
    else p.files << "/home/you/Applications/" + id;
    p.dataPaths << "/home/you/.local/share/" + id;
    p.steamEntry = st.steamAppId.has_value();
    return p;
}

JobId FakeCore::removeApp(const QString& id, bool, bool) {
    Stage s; s.appId = id; s.step = "Removing"; s.ticks = 5;
    Stage d; d.appId = id;
    d.action = [this, id](QString&) {
        m_apps.removeIf([&](const AppConfig& c) { return c.id == id; }); m_state.remove(id); emit appsChanged(); return true;
    };
    return startJob({s, d});
}

JobId FakeCore::addToSteam(const QString& id) {
    Stage s; s.appId = id; s.step = "Adding to Steam"; s.ticks = 6;
    Stage d; d.appId = id; d.action = [this, id](QString&) { m_state[id].steamAppId = 3079992794u; emit stateChanged(id); return true; };
    return startJob({s, d});
}
JobId FakeCore::removeFromSteam(const QString& id) {
    Stage s; s.appId = id; s.step = "Removing from Steam"; s.ticks = 4;
    Stage d; d.appId = id; d.action = [this, id](QString&) { m_state[id].steamAppId.reset(); emit stateChanged(id); return true; };
    return startJob({s, d});
}
JobId FakeCore::applyArt(const QString& id, const ArtCandidate&) {
    Stage s; s.appId = id; s.step = "Setting art"; s.ticks = 4;
    return startJob({s});
}

void FakeCore::cancel(JobId job) {
    // Queued like every job signal (api.h): never inside the call.
    if (m_jobs.contains(job)) QTimer::singleShot(0, this, [this, job] { if (m_jobs.contains(job)) finishJob(job, false, "Cancelled"); });
}

void FakeCore::confirm(JobId job, const QString& answer) {
    auto it = m_jobs.find(job);
    if (it == m_jobs.end() || !it->waiting) return;
    Stage& s = it->stages[it->index];
    if (s.onAnswer) s.onAnswer(answer);
    if (answer == "no" || answer.isEmpty()) {
        it->waiting = false;
        const QString app = s.appId;
        const bool multi = it->multi;
        QTimer::singleShot(0, this, [this, job, app, multi] {
            auto j = m_jobs.find(job);
            if (j == m_jobs.end()) return;
            if (multi) skipApp(*j, job, app, "skipped: you said no");
            else { emit appFinished(job, app, true, "skipped: you said no"); finishJob(job, true, "skipped: you said no"); }
        });
        return;
    }
    it->waiting = false;
    it->index++;
    it->tick = 0;
    it->timer->start(0);
}

} // namespace ftp
