#include "engine.h"
#include "art/sgdb.h"
#include "catalog/catalog.h"
#include "fileutil.h"
#include "http.h"
#include "install/extract.h"
#include "install/kinds.h"
#include "install/procs.h"
#include "jsonio.h"
#include "picker.h"
#include "steam/steam.h"
#include "version.h"
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QMutex>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSet>
#include <QTemporaryDir>

namespace ftp {

namespace {
QString now() { return QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"); }

QString firstLine(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readLine(4096)).trimmed() : QString();
}

// The object a loose annotated tag points at (zlib object "tag <n>\0object <hash>\n..."); empty if not a tag.
QString peelLooseTag(const QString& gitDir, const QString& hash) {
    QFile f(gitDir + "/objects/" + hash.left(2) + "/" + hash.mid(2));
    if (hash.size() < 40 || !f.open(QIODevice::ReadOnly)) return {};
    QByteArray z = f.read(1 << 20);
    z.prepend(QByteArray::fromHex("00010000")); // qUncompress wants a size hint first
    const QByteArray o = qUncompress(z);
    if (!o.startsWith("tag ")) return {};
    const int at = o.indexOf(QByteArrayView("\0object ", 8));
    return at < 0 ? QString() : QString::fromLatin1(o.mid(at + 8, 40));
}

// A git checkout's version: the highest tag on HEAD (what `git describe --exact-match` would say).
QString readGitTag(const QString& dir) {
    const QString g = dir + "/.git";
    if (!QFileInfo(g).isDir()) return {};
    QHash<QString, QString> packed;          // ref -> hash
    QList<QPair<QString, QString>> tags;     // tag -> commit (or tag object, for loose ones)
    QFile pf(g + "/packed-refs");
    if (pf.open(QIODevice::ReadOnly)) {
        QString last;
        while (!pf.atEnd()) {
            const QString l = QString::fromUtf8(pf.readLine()).trimmed();
            if (l.isEmpty() || l.startsWith('#')) continue;
            if (l.startsWith('^')) { if (!last.isEmpty()) tags.append({last, l.mid(1)}); continue; }
            const QString ref = l.section(' ', 1);
            packed[ref] = l.section(' ', 0, 0);
            last = ref.startsWith("refs/tags/") ? ref.mid(10) : QString();
            if (!last.isEmpty()) tags.append({last, packed[ref]});
        }
    }
    const QString tagDir = g + "/refs/tags";
    QDirIterator it(tagDir, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString file = it.next(), hash = firstLine(file), name = file.mid(tagDir.size() + 1);
        tags.append({name, hash});
        const QString peeled = peelLooseTag(g, hash);
        if (!peeled.isEmpty()) tags.append({name, peeled});
    }
    const QString head = firstLine(g + "/HEAD");
    QString commit = head;
    if (head.startsWith("ref: ")) {
        commit = firstLine(g + "/" + head.mid(5));
        if (commit.isEmpty()) commit = packed.value(head.mid(5));
    }
    if (commit.size() < 40) return {};
    QString best;
    for (const auto& [name, hash] : tags)
        if (hash == commit && (best.isEmpty() || version::newer(name, best))) best = name;
    return best;
}

// versionFile may name a file (last word of its first line), a symlink (its target's name) or a git checkout.
QString versionFileDir(const QString& path) {
    const QFileInfo fi(path);
    return fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath();
}

QString readVersionFile(const QString& path) {
    const QFileInfo fi(path);
    if (fi.isDir() && !fi.isSymLink()) return readGitTag(path);
    if (fi.isSymLink()) return fi.symLinkTarget().isEmpty() ? QString() : QFileInfo(fi.symLinkTarget()).fileName();
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QStringList words = QString::fromUtf8(f.readLine(4096)).split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    return words.isEmpty() ? QString() : words.last();
}

int scaled(qint64 got, qint64 total, int from, int to) {
    if (total <= 0) return from;
    return from + int((to - from) * double(got) / double(total));
}
} // namespace

QString globToRegex(const QString& glob) {
    QString re = "^";
    for (QChar c : glob) {
        if (c == '*') re += ".*";
        else if (c == '?') re += ".";
        else re += QRegularExpression::escape(QString(c));
    }
    return re + "$";
}

Engine::Engine(Paths paths) : m_store(std::move(paths)) {}

bool Engine::isSelf(const AppConfig& app) {
    return sources::repoOf(app).key().compare("simplysanatori/FrametaniumPlus", Qt::CaseInsensitive) == 0;
}

namespace { const QString kSelfKey = QStringLiteral("_self"); }

void Engine::trackSelf(const QString& programDir) {
    const QString home = QDir(paths().home + "/.local/share/frametanium-plus/app").canonicalPath();
    if (home.isEmpty() || QDir(programDir).canonicalPath() != home || !QFileInfo::exists(home + "/VERSION")) return;
    for (const auto& a : m_store.apps()) if (isSelf(a)) return;
    if (m_store.extra(kSelfKey)["removed"].toBool()) return;
    const auto own = catalog::builtInFor(QStringLiteral("simplysanatori/FrametaniumPlus"));
    if (!own) return;
    AppConfig c = own->entry.config;
    c.id = m_store.uniqueId(c.id);
    m_store.putApp(c);
    m_store.updateState(c.id, [&](AppState& s) {
        s.installedVersion = version::normalize(firstLine(home + "/VERSION"));
        s.devBuild = version::isDevBuild(s.installedVersion);
        s.kind = InstallKind::Installer;
    });
}

GitHub Engine::github() const {
    return GitHub(m_store.githubToken(), paths().httpCacheDir());
}

bool Engine::fetchReleases(RepoRef repo, QList<Release>& out, FetchError* err, bool check, const JobContext* ctx) {
    if (repo.kind == SourceKind::Unknown) {
        const SourceKind k = sources::detect(repo, err);
        if (k == SourceKind::Unknown) return false;
        repo = sources::withKind(repo, k);
    }
    if (repo.kind != SourceKind::GitHub) return sources::releases(repo, out, err);   // never the GitHub token
    GitHub gh = github();
    if (ctx) gh.onRateLimit = ctx->rateLimit;
    return check ? gh.releasesFeedFirst(repo, out, err) : gh.releases(repo, out, err);
}

QString Engine::logFile(const QString& id) const { return paths().logsDir() + "/" + (id.isEmpty() ? "frametanium-plus" : id) + ".log"; }

void Engine::log(const QString& id, const QString& line) const {
    QDir().mkpath(paths().logsDir());
    QFile f(logFile(id));
    if (f.open(QIODevice::Append)) f.write((now() + " " + line + "\n").toUtf8());
}

Outcome Engine::fail(const QString& id, const QString& msg, bool setError) {
    log(id, "FAILED: " + msg);
    if (setError && !id.isEmpty()) m_store.updateState(id, [&](AppState& s) { s.lastError = msg; });
    return Outcome::bad(msg);
}

// ---- queries ----

Result<ResolvedApp> Engine::resolve(const QString& url, const AppOptions& options) {
    RepoRef repo = sources::parse(url);
    if (!repo.valid()) return {std::nullopt, QStringLiteral("not a GitHub, GitLab or Forgejo link")};
    FetchError err;
    if (repo.kind == SourceKind::Unknown) {
        // Asked once; the kind is kept in the app's config.
        const SourceKind k = sources::detect(repo, &err);
        if (k == SourceKind::Unknown) return {std::nullopt, err.message};
        repo = sources::withKind(repo, k);
    }
    QList<Release> rels;
    if (!fetchReleases(repo, rels, &err, false))
        return {std::nullopt, err.notFound ? QStringLiteral("there is no such repository on %1").arg(repo.site()) : err.message};
    ResolvedApp r;
    AppConfig& c = r.config;
    c.name = repo.name;
    c.author = repo.owner;
    c.url = repo.url();
    if (repo.kind != SourceKind::GitHub) c.source = sources::kindName(repo.kind);
    c.id = m_store.uniqueId(repo.name);
    c.options = options;
    picker::Pick p = picker::pick(rels, options);
    if (!p.release && !options.includePrereleases) {
        // Only pre-releases have a Frame download so far: follow those.
        AppOptions pre = options;
        pre.includePrereleases = true;
        if (const picker::Pick q = picker::pick(rels, pre); q.release) { p = q; c.options.includePrereleases = true; }
    }
    // Discover's "Installable / Link only" comes from here, also for a repo that is already added.
    rememberInstallable(repo.key(), p.release.has_value());
    for (const auto& a : m_store.apps())
        if (sources::repoOf(a).key().compare(repo.key(), Qt::CaseInsensitive) == 0)
            return {std::nullopt, QStringLiteral("%1 is already in the list").arg(a.name)};
    r.installable = p.release.has_value();
    if (!p.release) {
        // Nothing for the Frame by the default pick: its page lets the user pick a file.
        const picker::Pick any = picker::pick(rels, options, {}, false);
        if (any.release) r.latestVersion = version::normalize(any.release->tag);
    } else {
        r.latestVersion = version::normalize(p.release->tag);
        if (p.asset()) r.assetName = p.asset()->name;
        if (c.options.kind == InstallKind::Auto && p.asset() && picker::isAppImage(p.asset()->name))
            c.options.kind = InstallKind::AppImage;
    }
    return {r, {}};
}

Result<QList<Release>> Engine::releases(const QString& id) {
    const auto app = m_store.app(id);
    if (!app) return {std::nullopt, QStringLiteral("unknown app")};
    QList<Release> rels;
    FetchError err;
    // Read-only like a check: the feed first, the API only when something changed.
    if (!fetchReleases(sources::repoOf(*app), rels, &err, true)) return {std::nullopt, err.message};
    return {rels, {}};
}

Result<QList<AppConfig>> Engine::searchGithub(const QString& query) {
    QList<QJsonObject> items;
    FetchError err;
    if (!github().search(query, items, &err)) return {std::nullopt, err.message};
    QList<AppConfig> out;
    for (const auto& o : items) {
        AppConfig c;
        c.name = o["name"].toString();
        c.author = o["owner"].toObject()["login"].toString();
        c.url = o["html_url"].toString();
        c.id = c.name.toLower();
        c.options.note = o["description"].toString();
        out << c;
    }
    return {out, {}};
}

// ---- adoption ----

Engine::Installed Engine::detectInstalled(const AppConfig& app, const AppState& st, const QList<Release>& rels) {
    const AppOptions& o = app.options;
    if (!o.versionFile.isEmpty()) {
        const QString v = readVersionFile(paths().expand(o.versionFile));
        if (!v.isEmpty()) return {version::normalize(v), "version file"};
    }
    // Library app (or an unpacked Windows build): the current symlink.
    const QString cur = install::currentVersionDir(appDir(app.id));
    const bool folder = st.kind == InstallKind::LibraryApp || o.kind == InstallKind::LibraryApp || st.kind == InstallKind::Auto ||
                        (st.kind == InstallKind::Windows && !oneFile(app.id, st));
    if (!cur.isEmpty() && folder)
        if (QFileInfo::exists(appDir(app.id) + "/" + cur)) return {version::normalize(cur.section(".reinstall", 0, 0)), "symlink"};
    // A single file (AppImage): sha256 against the release digests, remembered by mtime.
    const QString file = programPath(app, st);
    if (!file.isEmpty() && QFileInfo(file).isFile()) {
        const qint64 mtime = QFileInfo(file).lastModified().toMSecsSinceEpoch();
        const QJsonObject ex = m_store.extra(app.id);
        if (qint64(ex["mtime"].toDouble()) == mtime && !ex["mtimeVersion"].toString().isEmpty())
            return {ex["mtimeVersion"].toString(), "file"};
        const QString sum = sha256File(file);
        for (const auto& r : rels)
            for (const auto& a : r.assets)
                if (!a.sha256.isEmpty() && a.sha256 == sum) {
                    const QString v = version::normalize(r.tag);
                    m_store.updateExtra(app.id, [&](QJsonObject& e) { e["mtime"] = double(mtime); e["mtimeVersion"] = v; });
                    return {v, "sha256"};
                }
    }
    if (!st.installedVersion.isEmpty()) return {st.installedVersion, "state"};
    return {};
}

// One file: an AppImage, an APK, or a bare Windows .exe. An unpacked Windows build is the app folder.
bool Engine::oneFile(const QString& id, const AppState& st) const {
    return st.kind == InstallKind::AppImage || st.kind == InstallKind::Android ||
           (st.kind == InstallKind::Windows && st.installPath != appDir(id));
}

QString Engine::programPath(const AppConfig& app, const AppState& st, const QString& assetName) const {
    if (!app.options.appImagePath.isEmpty()) return paths().expand(app.options.appImagePath);
    // Installing (assetName set) reuses only an AppImage's path: an APK or .exe there would take the wrong name.
    if ((assetName.isEmpty() ? oneFile(app.id, st) : st.kind == InstallKind::AppImage) && !st.installPath.isEmpty())
        return st.installPath;
    const QString name = !assetName.isEmpty()                         ? assetName
                         : app.options.kind == InstallKind::AppImage ? QStringLiteral(".AppImage")
                         : app.options.kind == InstallKind::Android  ? QStringLiteral(".apk")
                                                                     : QString();
    if (name.isEmpty()) return {};
    const char* ext = picker::isAppImage(name) ? ".AppImage" : picker::isApk(name) ? ".apk" : picker::isExe(name) ? ".exe" : "";
    return appDir(app.id) + "/" + app.id + ext;
}

QStringList Engine::watchPaths(const AppConfig& app, const AppState& st) const {
    QStringList out;
    if (!st.installPath.isEmpty()) out << st.installPath;
    if (!app.options.appImagePath.isEmpty()) out << paths().expand(app.options.appImagePath);
    if (!app.options.versionFile.isEmpty()) out << versionFileDir(paths().expand(app.options.versionFile));
    if (QFileInfo::exists(appDir(app.id))) out << appDir(app.id);
    out.removeDuplicates();
    return out;
}

// ---- check ----

Outcome Engine::check(const QString& id, const JobContext& ctx) {
    const auto app = m_store.app(id);
    if (!app) return Outcome::bad(QStringLiteral("unknown app"));
    const RepoRef repo = sources::repoOf(*app);
    QList<Release> rels;
    FetchError err;
    if (!fetchReleases(repo, rels, &err, true, &ctx)) {
        // The last good latest version stays.
        m_store.updateState(id, [&](AppState& s) { s.lastError = err.message; s.lastCheck = QDateTime::currentDateTimeUtc(); });
        Outcome o = Outcome::bad(err.message);
        o.rateLimited = err.rateLimited;
        return o;
    }
    const bool track = app->options.trackOnly || app->options.kind == InstallKind::TrackOnly;
    const AppState before = m_store.state(id);
    const picker::Pick p = picker::pick(rels, app->options, {}, !track, before.assetName);
    // Discover's Installable / Link only follows the latest check too (a track-only app can gain a Frame download).
    rememberInstallable(repo.key(), track ? picker::pick(rels, app->options).release.has_value() : p.release.has_value());
    // No Frame download: the latest release is still shown (Install offers its files).
    const picker::Pick any = p.release ? p : picker::pick(rels, app->options, {}, false);
    const Installed have = detectInstalled(*app, before, rels);
    // Newer without a higher number: a tag that moves (frame-latest) got a new file, or two tags that can't be
    // ordered by name (two build names) and the other one came out later.
    const bool rebuilt = [&] {
        if (!p.release || have.version.isEmpty()) return false;
        const QString latest = version::normalize(p.release->tag);
        if (latest == have.version) {
            const Asset* a = p.asset();
            return a && a->name == before.assetName && !a->sha256.isEmpty() && !before.assetSha256.isEmpty() &&
                   before.installedVersion == have.version && a->sha256 != before.assetSha256;
        }
        if (version::compare(latest, have.version) != 0) return false;
        for (const auto& r : rels)
            if (version::normalize(r.tag) == have.version) return r.date.isValid() && p.release->date > r.date;
        return false;
    }();
    QString msg;
    m_store.updateState(id, [&](AppState& s) {
        s.lastCheck = QDateTime::currentDateTimeUtc();
        s.installedVersion = have.version;
        s.devBuild = version::isDevBuild(have.version);
        if (p.release) {
            s.latestVersion = version::normalize(p.release->tag);
            s.latestDate = p.release->date;
            s.lastError.clear();
        } else {
            s.lastError = p.error;
            if (any.release) { s.latestVersion = version::normalize(any.release->tag); s.latestDate = any.release->date; }
        }
        s.updateAvailable = p.release && !s.installedVersion.isEmpty() && !s.latestVersion.isEmpty() &&
                            (rebuilt || version::newer(s.latestVersion, s.installedVersion));
        if (!have.version.isEmpty() && s.kind == InstallKind::Auto && !track) {
            if (app->options.kind != InstallKind::Auto) s.kind = app->options.kind;
            else if (have.how == "symlink") s.kind = InstallKind::LibraryApp;
            else if (have.how == "sha256" || have.how == "file") s.kind = InstallKind::AppImage;
        }
        if ((have.how == "sha256" || have.how == "file") && s.installPath.isEmpty()) s.installPath = programPath(*app, s);
        if (track) s.kind = InstallKind::TrackOnly;
        msg = s.installedVersion.isEmpty() ? QStringLiteral("not installed")
              : s.devBuild                 ? QStringLiteral("dev build %1").arg(s.installedVersion)
              : s.updateAvailable          ? QStringLiteral("%1 -> %2").arg(s.installedVersion, s.latestVersion)
                                           : QStringLiteral("up to date (%1)").arg(s.installedVersion);
        if (!p.release) msg = p.error;
    });
    return p.release ? Outcome::good(msg) : Outcome::bad(msg);
}

QStringList Engine::updatable() const {
    QStringList out;
    QString self;
    const auto states = m_store.states();
    for (const auto& a : m_store.apps()) {
        const AppState s = states.value(a.id);
        if (a.options.trackOnly || a.options.kind == InstallKind::TrackOnly) continue;
        if (s.installedVersion.isEmpty() || s.devBuild || !s.updateAvailable) continue;
        if (isSelf(a)) self = a.id; else out << a.id;
    }
    if (!self.isEmpty()) out << self;   // Plus itself last, so nothing else waits on it
    return out;
}

// ---- install ----

Outcome Engine::install(const QString& id, const QString& tag, const JobContext& ctx) {
    const auto app = m_store.app(id);
    if (!app) return Outcome::bad(QStringLiteral("unknown app"));
    if (app->options.trackOnly || app->options.kind == InstallKind::TrackOnly)
        return Outcome::bad(QStringLiteral("%1 is track only").arg(app->name));
    StoreLock::Hold hold(paths().lockFile(), [&] { return !ctx.stop(); },
                         [&] { ctx.step(id, QStringLiteral("Waiting for another install"), 0); });
    if (!hold.ok()) {
        Outcome o = Outcome::bad(ctx.stop() ? QStringLiteral("cancelled") : QStringLiteral("cannot take the install lock"));
        o.cancelled = ctx.stop();
        return o;
    }
    Outcome o = installLocked(*app, tag, ctx);
    if (!o.ok && !o.cancelled && !o.skipped) fail(id, o.message);
    else if (o.skipped) log(id, "skipped: " + o.message);
    else if (!o.ok) log(id, "cancelled");
    return o;
}

Outcome Engine::installLocked(const AppConfig& app, const QString& wantTag, const JobContext& ctx) {
    const QString id = app.id;
    auto cancelled = [] { Outcome o = Outcome::bad(QStringLiteral("cancelled")); o.cancelled = true; return o; };
    ctx.step(id, QStringLiteral("Checking"), 2);
    QList<Release> rels;
    FetchError err;
    if (!fetchReleases(sources::repoOf(app), rels, &err, false, &ctx)) {
        Outcome o = Outcome::bad(err.message);
        o.rateLimited = err.rateLimited;
        return o;
    }
    const AppState before = m_store.state(id);
    const picker::Pick p = picker::pick(rels, app.options, wantTag, true, before.assetName);
    if (!p.release) return Outcome::bad(p.error);
    const Release rel = *p.release;
    Asset asset;
    if (p.ambiguous) {
        QStringList names;
        for (const auto& a : p.candidates) names << a.name;
        const QString answer = ctx.ask(id, ConfirmKind::PickAsset, {{"choices", names}, {"release", rel.tag}});
        auto it = std::find_if(p.candidates.begin(), p.candidates.end(), [&](const Asset& a) { return a.name == answer; });
        if (it == p.candidates.end()) return ctx.stop() ? cancelled() : Outcome::skip(QStringLiteral("no download picked"));
        asset = *it;
    } else {
        asset = *p.asset();
    }
    if (const QString no = picker::refusal(asset.name); !no.isEmpty()) return Outcome::bad(no);
    if (ctx.stop()) return cancelled();

    // Never while it runs: checked before the download, and again before anything is replaced (a big download takes
    // long enough to start it meanwhile). Plus itself is the exception: its installer leaves the running copy alone.
    auto waitClosed = [&]() -> std::optional<Outcome> {
        if (isSelf(app)) return std::nullopt;
        for (int tries = 0;; ++tries) {
            const auto running = procs::find(watchPaths(app, before), app.options.processes);
            if (!running) return std::nullopt;
            if (tries >= 2) return Outcome::bad(QStringLiteral("%1 is running (%2): close it first").arg(app.name, running->name));
            const QString a = ctx.ask(id, ConfirmKind::CloseRunningApp, {{"name", app.name}, {"process", running->name}});
            if (a != "yes") {
                if (ctx.stop()) return cancelled();
                return Outcome::skip(QStringLiteral("%1 is running (%2)").arg(app.name, running->name));
            }
        }
    };
    if (const auto o = waitClosed()) return *o;

    // Download.
    QDir().mkpath(paths().workDir());
    QTemporaryDir work(paths().workDir() + "/" + id + "-XXXXXX");
    if (!work.isValid()) return Outcome::bad(QStringLiteral("cannot make a work folder"));
    QString file = work.path() + "/" + QFileInfo(asset.name).fileName();
    log(id, QStringLiteral("downloading %1 (%2 MB) from %3").arg(asset.name).arg(asset.size / 1048576).arg(rel.tag));
    QCryptographicHash hash(QCryptographicHash::Sha256);
    int lastPc = -1;
    const HttpResponse dl = http::download(QUrl(asset.url), file, [&](qint64 got, qint64 total) {
        if (total <= 0) total = asset.size;
        const int pc = scaled(got, total, 5, 80);
        if (pc != lastPc) { lastPc = pc; ctx.step(id, QStringLiteral("Downloading"), pc); }
    }, ctx.cancelled, &hash);
    if (dl.cancelled) return cancelled();
    if (!dl.error.isEmpty()) return Outcome::bad(dl.error);
    const QString sum = QString::fromLatin1(hash.result().toHex());
    bool verified = false;
    if (!asset.sha256.isEmpty()) {
        if (asset.sha256 != sum) return Outcome::bad(QStringLiteral("the download does not match the checksum the release lists"));
        verified = true;
    } else {
        log(id, "not verified: the release lists no checksum for " + asset.name);
    }
    if (ctx.stop()) return cancelled();

    // How to install it.
    InstallKind kind = app.options.kind;
    if (!app.options.installerPath.isEmpty()) kind = InstallKind::Installer;
    bool archive = picker::isArchive(asset.name);
    if (kind == InstallKind::Auto && picker::isApk(asset.name)) kind = InstallKind::Android;
    if (kind == InstallKind::Auto && picker::isExe(asset.name)) kind = InstallKind::Windows;
    if (kind == InstallKind::Auto && !archive) kind = InstallKind::AppImage;
    if (kind == InstallKind::AppImage && archive) return Outcome::bad(QStringLiteral("the download is an archive, not a program"));
    if (kind == InstallKind::Android && !archive && !picker::isApk(asset.name)) return Outcome::bad(QStringLiteral("the download is not an APK"));
    if (kind == InstallKind::Windows && !archive && !picker::isExe(asset.name))
        return Outcome::bad(QStringLiteral("the download is not a Windows program"));

    QString root, script;
    if (archive) {
        ctx.step(id, QStringLiteral("Unpacking"), 82);
        QString e;
        if (!archive::extract(file, work.path() + "/unpacked", &e, ctx.cancelled)) return ctx.stop() ? cancelled() : Outcome::bad(e);
        root = archive::contentRoot(work.path() + "/unpacked");
        script = install::findInstallScript(root);
        if (const QString f = app.options.installerFile; !f.isEmpty()) {
            if (!install::validProgram(f) || !QFileInfo(root + "/" + f).isFile() || QFileInfo(root + "/" + f).isSymLink())
                return Outcome::bad(QStringLiteral("%1 is not in this release").arg(f));
            script = QFileInfo(root + "/" + f).absoluteFilePath();
        }
        if (kind == InstallKind::Auto) {
            // No install.sh: a library app, or a Windows build when there's nothing for Linux but an .exe.
            const bool windows = picker::fit(asset.name) == picker::Fit::Windows ||
                                 (app.options.program.isEmpty() && !QFileInfo(root + "/run.sh").isFile() &&
                                  install::findPrograms(root).isEmpty() && !install::findWindowsPrograms(root).isEmpty());
            kind = !script.isEmpty() ? InstallKind::Installer : windows ? InstallKind::Windows : InstallKind::LibraryApp;
        }
        // A Frame port packed as an APK with its notes (no installer, no program): the APK is the app.
        if ((kind == InstallKind::LibraryApp && app.options.program.isEmpty() && !QFileInfo(root + "/run.sh").isFile()) ||
            kind == InstallKind::Android) {
            const QFileInfoList apks = QDir(root).entryInfoList({"*.apk"}, QDir::Files);
            if (apks.size() == 1 && !apks.first().isSymLink() && (kind == InstallKind::Android || install::findPrograms(root).isEmpty())) {
                kind = InstallKind::Android;
                file = apks.first().absoluteFilePath();
                archive = false;
            } else if (kind == InstallKind::Android) {
                return Outcome::bad(QStringLiteral("the download is not an APK"));
            }
        }
    }
    if (ctx.stop()) return cancelled();
    if (const auto o = waitClosed()) return *o;

    const QString oldVersion = before.installedVersion;
    const QString oldTag = m_store.extra(id)["installedTag"].toString();
    QString installPath;
    ctx.step(id, QStringLiteral("Installing"), 86);

    if (kind == InstallKind::Installer) {
        QString runScript = script;
        const bool override = !app.options.installerPath.isEmpty();
        if (override) runScript = paths().expand(app.options.installerPath);
        if (runScript.isEmpty() || !QFileInfo(runScript).isFile()) return Outcome::bad(QStringLiteral("the release has no installer"));
        // Trust is per repo: the plain slug on GitHub, host/path elsewhere. The catalog is GitHub only.
        const RepoRef ref = sources::repoOf(app);
        const QString repo = ref.key();
        const bool byCatalog = ref.kind == SourceKind::GitHub && catalog::trustedByCatalog(repo);
        if (!override && !m_store.isTrusted(repo) && !byCatalog) {
            const QString a = ctx.ask(id, ConfirmKind::TrustInstaller,
                                      {{"repo", repo}, {"scriptPath", QDir(root).relativeFilePath(runScript)},
                                       {"firstLines", install::firstLines(runScript)}});
            if (a != "yes") return ctx.stop() ? cancelled() : Outcome::skip(QStringLiteral("its installer was not trusted, so nothing was installed"));
            m_store.setTrusted(repo, true);
        }
        log(id, "running " + runScript);
        const QString fakeHome = qEnvironmentVariable("FTPLUS_HOME");
        const auto r = install::runInstaller(runScript, root.isEmpty() ? work.path() : root, logFile(id), installerTimeoutMs,
                                             ctx.cancelled, fakeHome, app.options.installerArgs);
        if (r.cancelled) return cancelled();
        if (!r.ok) return Outcome::bad(r.error + "; see " + paths().contract(logFile(id)));
        installPath = app.options.versionFile.isEmpty() ? QString() : versionFileDir(paths().expand(app.options.versionFile));
        keepUninstaller(id, root.isEmpty() ? work.path() : root);
    } else if (kind == InstallKind::AppImage) {
        installPath = programPath(app, before, asset.name);
        QString e;
        if (!install::swapProgram(file, installPath, &e)) return Outcome::bad(e);
        log(id, installPath + " replaced (the previous one is " + installPath + ".old)");
    } else if (kind == InstallKind::Android || (kind == InstallKind::Windows && !archive)) {
        // One file in the app's folder, swapped like an AppImage; its Steam entry runs it through Lepton or Proton.
        const QString dir = appDir(id);
        installPath = dir + "/" + id + (kind == InstallKind::Android ? ".apk" : ".exe");
        QString e;
        if (!install::swapProgram(file, installPath, &e)) return Outcome::bad(e);
        // Lepton shows the app's 2D window in SteamVR when this file is next to the APK.
        if (kind == InstallKind::Android && (!atomicWrite(dir + "/lepton-show-flatscreen", {}, 0644, &e) ||
                                             !atomicWrite(dir + "/lepton-launch.sh", install::leptonLauncherScript(), 0755, &e)))
            return Outcome::bad(e);
        log(id, installPath + " replaced (the previous one is " + installPath + ".old)");
    } else {   // library app, or an unpacked Windows build (no run.sh: Steam starts its .exe)
        const bool windows = kind == InstallKind::Windows;
        const QString dir = appDir(id);
        const QString vdir = install::safeVersionDir(version::normalize(rel.tag));
        if (vdir.isEmpty()) return Outcome::bad(QStringLiteral("cannot use the version name %1").arg(rel.tag));
        QString program = app.options.program;
        if (!program.isEmpty()) {
            if (!install::validProgram(program)) return Outcome::bad(QStringLiteral("the program to run is not inside the app"));
            if (!QFileInfo(root + "/" + program).isFile()) return Outcome::bad(QStringLiteral("%1 is not in this release").arg(program));
        } else if (windows || !QFileInfo(root + "/run.sh").isFile()) {
            const QStringList found = windows ? install::findWindowsPrograms(root) : install::findPrograms(root);
            if (found.isEmpty()) {
                if (windows) return Outcome::bad(QStringLiteral("no .exe at the top of the download"));
                QDirIterator exe(root, {"*.exe", "*.EXE"}, QDir::Files, QDirIterator::Subdirectories);
                if (exe.hasNext()) return Outcome::bad(QStringLiteral("this is a Windows build: install it as Windows (Proton)"));
                rememberInstallable(sources::repoOf(app).key(), false);   // Discover stops offering it
                return Outcome::bad(QStringLiteral("no program for the Frame found in the download"));
            }
            program = windows ? (found.size() == 1 ? found.first() : QString())
                              : install::mainProgram(found, {app.name, sources::repoOf(app).name, id});
            if (program.isEmpty()) {
                const QString a = ctx.ask(id, ConfirmKind::PickProgram, {{"choices", found}});
                if (!found.contains(a)) return ctx.stop() ? cancelled() : Outcome::skip(QStringLiteral("no program picked"));
                program = a;
            }
            AppConfig changed = app;
            changed.options.program = program;
            m_store.putApp(changed);
        }
        const QString cur = install::currentVersionDir(dir);
        QString e;
        if (cur == vdir) {
            // Reinstall of the same version: move it aside first so user files can be carried over.
            const QString aside = vdir + ".reinstall";
            QDir(dir + "/" + aside).removeRecursively();
            if (!QDir(dir).rename(vdir, aside) || !install::switchCurrent(dir, aside, &e)) return Outcome::bad(QStringLiteral("cannot reinstall"));
        }
        if (!windows && !program.isEmpty())   // a zip may have lost its permissions
            QFile::setPermissions(root + "/" + program, QFile::permissions(root + "/" + program) | QFileDevice::ExeOwner | QFileDevice::ExeUser);
        if (!install::placeVersion(root, dir, vdir, &e)) return Outcome::bad(e);
        if (!windows && !atomicWrite(dir + "/run.sh", install::launcherScript(program), 0755, &e)) return Outcome::bad(e);
        if (!install::switchCurrent(dir, vdir, &e)) return Outcome::bad(e);
        // Keep the one to roll back to: the old current, or on a reinstall the previous one we already had.
        const QString prevDir = install::safeVersionDir(cur != vdir ? oldVersion : before.previousVersion);
        const bool keepPrev = m_store.settings().keepPreviousVersion && !prevDir.isEmpty();
        install::pruneVersions(dir, keepPrev ? QStringList{prevDir} : QStringList{});
        installPath = dir;
    }

    // Recorded right after the swap; Steam and art come after and cannot break this.
    const QString newVersion = [&] {
        if (!app.options.versionFile.isEmpty()) {
            const QString v = readVersionFile(paths().expand(app.options.versionFile));
            if (!v.isEmpty()) return version::normalize(v);
        }
        return version::normalize(rel.tag);
    }();
    const bool sameVersion = version::normalize(oldVersion) == newVersion;
    m_store.updateState(id, [&](AppState& s) {
        if (!sameVersion && !oldVersion.isEmpty()) s.previousVersion = oldVersion;
        s.installedVersion = newVersion;
        s.installedAt = QDateTime::currentDateTimeUtc();
        s.devBuild = version::isDevBuild(newVersion);
        s.assetName = asset.name;
        s.assetSha256 = sum;
        s.verified = verified;
        s.kind = kind;
        s.installPath = installPath;
        if (s.latestVersion.isEmpty() || version::newer(newVersion, s.latestVersion)) s.latestVersion = newVersion;
        s.updateAvailable = version::newer(s.latestVersion, newVersion);
        s.lastError.clear();
    });
    m_store.updateExtra(id, [&](QJsonObject& e) {
        if (!sameVersion && !oldTag.isEmpty()) e["previousTag"] = oldTag;
        else if (!sameVersion && !oldVersion.isEmpty()) e["previousTag"] = oldVersion;
        e["installedTag"] = rel.tag;
        if (kind != InstallKind::Installer && QFileInfo(installPath).isFile()) {   // one file: no rehash on every check
            e["mtime"] = double(QFileInfo(installPath).lastModified().toMSecsSinceEpoch());
            e["mtimeVersion"] = newVersion;
        }
    });
    log(id, QStringLiteral("installed %1 (%2, %3)").arg(rel.tag, json::kindName(kind), verified ? "verified" : "not verified"));

    QString note;
    if (isSelf(app)) note = QStringLiteral("; close and reopen Frametanium Plus to use it");
    if (kind == InstallKind::Android && !install::leptonInstalled(paths().home)) {
        note = QStringLiteral("; install Lepton from Steam → Library → Tools before starting it");
        log(id, "Lepton is not installed");
    }
    const bool ownEntry = kind == InstallKind::Installer && !app.options.program.startsWith("~/") && !app.options.program.startsWith('/');
    // APKs and Windows programs only start from their Steam entry: it's always made.
    const bool needsEntry = kind == InstallKind::Android || kind == InstallKind::Windows;
    if (!ownEntry && (app.options.addToSteam || needsEntry) && m_steam) {
        ctx.step(id, QStringLiteral("Adding to Steam"), 95);
        const Outcome s = steamAfterInstall(app, ctx);
        if (!s.ok) note += "; not added to Steam: " + s.message;
        else autoArt(app, ctx);
    }
    ctx.step(id, QStringLiteral("Done"), 100);
    return Outcome::good(QStringLiteral("installed %1%2%3").arg(newVersion, verified ? QString() : QStringLiteral(" (not verified)"), note));
}

// ---- rollback, remove ----

Outcome Engine::rollback(const QString& id, const JobContext& ctx) {
    const auto app = m_store.app(id);
    if (!app) return Outcome::bad(QStringLiteral("unknown app"));
    const AppState st = m_store.state(id);
    if (st.previousVersion.isEmpty()) return Outcome::bad(QStringLiteral("there is no previous version"));
    if (st.kind == InstallKind::Installer || st.kind == InstallKind::Auto) {
        // Its installer again, with the previous release.
        QString tag = m_store.extra(id)["previousTag"].toString();
        if (tag.isEmpty()) tag = st.previousVersion;
        QList<Release> rels;
        if (fetchReleases(sources::repoOf(*app), rels, nullptr, false)) {
            for (const auto& r : rels)
                if (version::normalize(r.tag) == version::normalize(tag)) { tag = r.tag; break; }
        }
        return install(id, tag, ctx);
    }
    StoreLock::Hold hold(paths().lockFile(), [&] { return !ctx.stop(); });
    if (!hold.ok()) return Outcome::bad(QStringLiteral("cancelled"));
    if (const auto r = procs::find(watchPaths(*app, st), app->options.processes))
        return fail(id, QStringLiteral("%1 is running (%2): close it first").arg(app->name, r->name));
    ctx.step(id, QStringLiteral("Rolling back"), 50);
    QString e;
    if (oneFile(id, st)) {
        if (!install::rollbackProgram(st.installPath, &e)) return fail(id, e);
    } else if (st.kind == InstallKind::LibraryApp || st.kind == InstallKind::Windows) {
        const QString vdir = install::safeVersionDir(st.previousVersion);
        if (vdir.isEmpty() || !QFileInfo(appDir(id) + "/" + vdir).isDir()) return fail(id, QStringLiteral("the previous version is not kept"));
        if (!install::switchCurrent(appDir(id), vdir, &e)) return fail(id, e);
    }
    m_store.updateState(id, [&](AppState& s) {
        std::swap(s.installedVersion, s.previousVersion);
        s.devBuild = version::isDevBuild(s.installedVersion);
        s.updateAvailable = !s.latestVersion.isEmpty() && version::newer(s.latestVersion, s.installedVersion);
        s.installedAt = QDateTime::currentDateTimeUtc();
        s.lastError.clear();
    });
    m_store.updateExtra(id, [&](QJsonObject& x) {
        const QJsonValue a = x["installedTag"], b = x["previousTag"];
        x["installedTag"] = b;
        x["previousTag"] = a;
        x.remove("mtime");
    });
    log(id, "rolled back to " + st.previousVersion);
    ctx.step(id, QStringLiteral("Done"), 100);
    return Outcome::good(QStringLiteral("back on %1").arg(st.previousVersion));
}

namespace {
// Folders apps share: never deleted, whatever an app says.
const QStringList kShared{".config", ".local", ".local/share", ".local/bin", ".local/lib", ".local/state", ".cache", ".var",
                          ".var/app", ".steam", ".local/share/Steam", ".local/share/Steam/steamapps",
                          ".local/share/Steam/steamapps/common", ".local/share/Steam/steamapps/compatdata",
                          ".local/share/applications", ".local/share/icons",
                          ".config/systemd", ".config/systemd/user", "Applications", "Games", "Documents", "Downloads",
                          "Desktop", "Music", "Pictures", "Videos", "bin", "src", "snap"};
}

// A path Uninstall may delete: inside ~ (not ~ or a shared folder), no link on the way, not Plus's own files.
bool Engine::ownedPath(const QString& path) const {
    const QString home = QFileInfo(paths().home).canonicalFilePath();
    const QFileInfo fi(path);
    if (home.isEmpty() || !fi.isAbsolute() || !fi.exists() || fi.isSymLink()) return false;
    const QString clean = QDir::cleanPath(fi.absoluteFilePath());
    if (fi.canonicalFilePath() != clean) return false;   // a link somewhere on the way
    const QString rel = QDir(home).relativeFilePath(clean);
    if (rel.isEmpty() || rel == "." || rel.startsWith("..") || kShared.contains(rel)) return false;
    if (rel.count('/') == 0 && rel.startsWith('.')) return false;   // ~/.something is never one app's
    for (const QString& own : {paths().dataDir, paths().configDir, paths().cacheDir}) {
        const QString o = QDir::cleanPath(own);
        if (clean == o || clean.startsWith(o + "/") || o.startsWith(clean + "/")) return false;
    }
    return !rel.contains("frametanium-plus");   // the app itself and its Dev copy
}

QString Engine::compatDataDir(SteamAppId appid) const {
    return paths().home + "/.local/share/Steam/steamapps/compatdata/" + QString::number(appid);
}

QString Engine::keptUninstallerDir(const QString& id) const { return paths().dataDir + "/uninstallers/" + id; }

// Keeps the release's uninstall.sh and the small files next to it (helpers like steam-cef.py), so Uninstall works
// for installers that don't copy it anywhere. Regular files up to 2 MB, no links, not recursive.
void Engine::keepUninstaller(const QString& id, const QString& root) {
    const QString keep = keptUninstallerDir(id);
    QDir(keep).removeRecursively();
    QString from;
    for (const char* n : {"uninstall.sh", "tools/uninstall.sh", "bin/uninstall.sh", "steam-frame/uninstall.sh"}) {
        const QFileInfo f(root + "/" + n);
        if (f.isFile() && !f.isSymLink()) { from = f.absolutePath(); break; }
    }
    if (from.isEmpty()) return;
    QDir().mkpath(keep);
    for (const QFileInfo& f : QDir(from).entryInfoList(QDir::Files | QDir::Hidden)) {
        if (f.isSymLink() || f.size() > 2 * 1024 * 1024) continue;
        QFile::copy(f.absoluteFilePath(), keep + "/" + f.fileName());
        QFile(keep + "/" + f.fileName()).setPermissions(f.permissions());
    }
    log(id, "kept its uninstaller in " + paths().contract(keep));
}

UninstallPlan Engine::uninstallPlan(const QString& id) const {
    UninstallPlan plan;
    const auto app = m_store.app(id);
    if (!app) { plan.blocked = QStringLiteral("unknown app"); return plan; }
    if (isSelf(*app)) {
        plan.blocked = QStringLiteral("this is Frametanium Plus itself");
        return plan;
    }
    const AppState st = m_store.state(id);
    const InstallKind kind = app->options.trackOnly ? InstallKind::TrackOnly : st.kind;
    bool unsafe = false;
    auto take = [&](QStringList& to, const QString& p) {
        if (!QFileInfo::exists(p)) return;
        if (ownedPath(p)) to << QDir::cleanPath(p); else unsafe = true;
    };
    const bool folder = kind == InstallKind::LibraryApp || kind == InstallKind::Android || kind == InstallKind::Windows;
    if (folder) {
        take(plan.files, appDir(id));
        // The Proton prefix or Lepton's Android data, made by Steam for this entry alone.
        if (st.steamAppId && kind != InstallKind::LibraryApp) take(plan.dataPaths, compatDataDir(*st.steamAppId));
    } else if (kind == InstallKind::AppImage) {
        const QString f = st.installPath.isEmpty() ? programPath(*app, st) : st.installPath;
        if (QFileInfo(f).isFile()) { take(plan.files, f); take(plan.files, f + ".old"); }
    } else {
        // Its own installer put it there: its own uninstall.sh, next to what it installed.
        QStringList dirs;
        if (!st.installPath.isEmpty()) dirs << st.installPath;
        if (!app->options.versionFile.isEmpty()) dirs << versionFileDir(paths().expand(app->options.versionFile));
        for (const QString& d : dirs) {
            for (const char* n : {"uninstall.sh", "tools/uninstall.sh", "bin/uninstall.sh"}) {
                const QString f = d + "/" + n;
                if (QFileInfo(f).isFile() && ownedPath(f)) { plan.script = QDir::cleanPath(f); break; }
            }
            if (!plan.script.isEmpty()) break;
        }
        // Many installers don't copy their uninstall.sh: the copy kept from the release it came in.
        const QFileInfo kept(keptUninstallerDir(id) + "/uninstall.sh");
        if (plan.script.isEmpty() && kept.isFile() && !kept.isSymLink()) plan.script = kept.absoluteFilePath();
    }
    for (const QString& d : app->options.dataPaths) take(plan.dataPaths, paths().expand(d));
    plan.steamEntry = st.steamAppId.has_value();
    if (plan.files.isEmpty() && plan.script.isEmpty()) {
        plan.blocked = unsafe ? QStringLiteral("its files are outside what Frametanium Plus may delete")
                       : folder || kind == InstallKind::AppImage || st.installedVersion.isEmpty()
                           ? QStringLiteral("it isn't installed")
                           : QStringLiteral("no uninstaller is known for it");
        plan.dataPaths.clear();
    }
    return plan;
}

Outcome Engine::remove(const QString& id, bool uninstall, const JobContext& ctx, bool deleteData) {
    const auto app = m_store.app(id);
    if (!app) return Outcome::bad(QStringLiteral("unknown app"));
    const AppState st = m_store.state(id);
    QString note;
    if (uninstall) {
        const UninstallPlan plan = uninstallPlan(id);
        if (!plan.possible()) return Outcome::bad(plan.blocked);
        StoreLock::Hold hold(paths().lockFile(), [&] { return !ctx.stop(); });
        if (!hold.ok()) return Outcome::bad(QStringLiteral("cancelled"));
        if (const auto r = procs::find(watchPaths(*app, st), app->options.processes))
            return Outcome::bad(QStringLiteral("%1 is running (%2): close it first").arg(app->name, r->name));
        if (!plan.script.isEmpty()) {
            ctx.step(id, QStringLiteral("Running its uninstaller"), 20);
            log(id, "running " + plan.script);
            const auto r = install::runInstaller(plan.script, QFileInfo(plan.script).absolutePath(), logFile(id), installerTimeoutMs,
                                                 ctx.cancelled, qEnvironmentVariable("FTPLUS_HOME"), app->options.uninstallerArgs);
            if (r.cancelled) { Outcome o = Outcome::bad(QStringLiteral("cancelled")); o.cancelled = true; return o; }
            if (!r.ok) return fail(id, QStringLiteral("its uninstaller stopped (exit %1), so it is still installed; see %2")
                                           .arg(r.exitCode).arg(paths().contract(logFile(id))));
        }
        ctx.step(id, QStringLiteral("Removing"), 60);
        QDir(keptUninstallerDir(id)).removeRecursively();
        auto del = [&](const QString& p) {
            const QFileInfo fi(p);
            if (fi.isDir() && !fi.isSymLink()) QDir(p).removeRecursively(); else QFile::remove(p);
            log(id, "deleted " + p);
        };
        for (const QString& f : plan.files) del(f);
        if (!plan.files.isEmpty() && QFileInfo(plan.files.first()).absolutePath() == appDir(id)) QDir().rmdir(appDir(id));
        if (deleteData) for (const QString& d : plan.dataPaths) del(d);
        if (st.steamAppId) {
            QString e;
            if (!m_steam) note = QStringLiteral("; Steam is not reachable, so its entry stays");
            else if (!m_steam->removeShortcut(*st.steamAppId, &e)) note = "; the Steam entry stays: " + e;
        }
    }
    m_store.removeApp(id);
    m_store.removeState(id);
    if (isSelf(*app)) m_store.updateExtra(kSelfKey, [](QJsonObject& e) { e["removed"] = true; });
    log(id, (uninstall ? "uninstalled" : "no longer tracked") + note);
    ctx.step(id, QStringLiteral("Done"), 100);
    return Outcome::good((uninstall ? QStringLiteral("uninstalled") : QStringLiteral("removed")) + note);
}

// ---- Steam ----

Outcome Engine::steamAfterInstall(const AppConfig& app, const JobContext& ctx) {
    Q_UNUSED(ctx);
    const AppState st = m_store.state(app.id);
    // An installer that makes no Steam entry of its own: "program" names what it installed (~/... or /...).
    // Read again: the install may just have found it.
    const QString prog = m_store.app(app.id).value_or(app).options.program;
    const bool progPath = st.kind == InstallKind::Installer && (prog.startsWith("~/") || prog.startsWith('/'));
    // An unpacked Windows build: its .exe through `current`, so updates and rollbacks keep the same entry.
    const bool winDir = st.kind == InstallKind::Windows && !oneFile(app.id, st);
    const QString exe = st.kind == InstallKind::LibraryApp ? appDir(app.id) + "/run.sh"
                        : winDir                           ? (prog.isEmpty() ? QString() : appDir(app.id) + "/current/" + prog)
                        : progPath                         ? paths().expand(prog)
                                                           : st.installPath;
    if (exe.isEmpty() || (progPath && !QFileInfo(exe).isFile())) return Outcome::bad(QStringLiteral("nothing to start"));
    SteamAppId id = 0;
    QString e;
    if (!m_steam->ensureShortcut(app.name, exe, QFileInfo(exe).absolutePath(), app.options.vrApp, id, &e, st.steamAppId))
        return Outcome::bad(e);
    m_store.updateState(app.id, [&](AppState& s) { s.steamAppId = id; });
    log(app.id, QStringLiteral("Steam entry %1").arg(id));

    // Lepton or Proton, set once on a new entry: the user may pick another Proton or change the launch options later.
    // Linux kinds set nothing, and drop what an earlier Android or Windows install set.
    const QString had = m_store.extra(app.id)["compatTool"].toString();
    const bool fresh = !st.steamAppId || *st.steamAppId != id;
    QString tool, options;
    if (st.kind == InstallKind::Android) {
        if (!fresh && had == "lepton") return Outcome::good();
        tool = QStringLiteral("lepton");
        const QString wrapper = appDir(app.id) + "/lepton-launch.sh";
        options = (wrapper.contains(' ') ? '"' + wrapper + '"' : wrapper) + " %command%";
    } else if (st.kind == InstallKind::Windows) {
        if (!fresh && !had.isEmpty() && had != "lepton") return Outcome::good();
        const auto tools = m_steam->compatTools(id, &e);
        if (!tools) return Outcome::bad(e);
        tool = pickProton(*tools);
        if (tool.isEmpty()) return Outcome::bad(QStringLiteral("Steam offers no Proton for it"));
    } else if (had.isEmpty()) {
        return Outcome::good();
    }
    if (!m_steam->setCompatTool(id, tool, options, &e)) return Outcome::bad(e);
    m_store.updateExtra(app.id, [&](QJsonObject& x) { if (tool.isEmpty()) x.remove("compatTool"); else x["compatTool"] = tool; });
    log(app.id, tool.isEmpty() ? QStringLiteral("Steam entry: no compatibility tool") : "Steam entry runs through " + tool);
    return Outcome::good();
}

Outcome Engine::addToSteam(const QString& id, const JobContext& ctx) {
    const auto app = m_store.app(id);
    if (!app) return Outcome::bad(QStringLiteral("unknown app"));
    if (!m_steam) return Outcome::bad(QStringLiteral("Steam is not reachable"));
    const AppState st = m_store.state(id);
    if (st.kind == InstallKind::Installer) {
        // Its installer made the entry: find it by an exe inside the app's folders, then by name.
        QString e;
        std::optional<SteamAppId> found;
        for (const QString& dir : watchPaths(*app, st)) {
            if (QFileInfo(dir).isDir()) found = m_steam->findShortcut(QDir::cleanPath(dir) + "/", {}, &e);
            if (found) break;
        }
        if (!found) found = m_steam->findShortcut({}, app->name, &e);
        if (!found && (app->options.program.startsWith("~/") || app->options.program.startsWith('/'))) {
            const Outcome o = steamAfterInstall(*app, ctx);
            if (o.ok) autoArt(*app, ctx);
            return o;
        }
        if (!found) return Outcome::bad(e.isEmpty() ? QStringLiteral("its Steam entry was not found") : e);
        m_store.updateState(id, [&](AppState& s) { s.steamAppId = *found; });
        return Outcome::good(QStringLiteral("found its Steam entry"));
    }
    if (st.installedVersion.isEmpty()) return Outcome::bad(QStringLiteral("install it first"));
    ctx.step(id, QStringLiteral("Adding to Steam"), 50);
    const Outcome o = steamAfterInstall(*app, ctx);
    ctx.step(id, QStringLiteral("Done"), 100);
    return o;
}

Outcome Engine::removeFromSteam(const QString& id, const JobContext& ctx) {
    const AppState st = m_store.state(id);
    if (!st.steamAppId) return Outcome::good(QStringLiteral("not in Steam"));
    if (!m_steam) return Outcome::bad(QStringLiteral("Steam is not reachable"));
    ctx.step(id, QStringLiteral("Removing from Steam"), 50);
    QString e;
    if (!m_steam->removeShortcut(*st.steamAppId, &e)) return Outcome::bad(e);
    m_store.updateState(id, [&](AppState& s) { s.steamAppId.reset(); });
    ctx.step(id, QStringLiteral("Done"), 100);
    return Outcome::good();
}

static QString imageMime(const QByteArray& d) {
    if (d.startsWith("\x89PNG\r\n\x1a\n")) return QStringLiteral("png");
    if (d.startsWith("\xff\xd8\xff")) return QStringLiteral("jpeg");
    return {};
}

Outcome Engine::applyArtData(const QString& id, ArtKind kind, const QByteArray& data) {
    if (!m_steam) return Outcome::bad(QStringLiteral("Steam is not reachable"));
    const AppState st = m_store.state(id);
    if (!st.steamAppId) return Outcome::bad(QStringLiteral("add it to Steam first"));
    const QString mime = imageMime(data);
    if (mime.isEmpty()) return Outcome::bad(QStringLiteral("only PNG and JPEG art can go on Steam"));
    QString e;
    if (kind == ArtKind::Icon) {
        const QString path = paths().iconsDir() + "/" + id + (mime == "png" ? ".png" : ".jpg");
        if (!atomicWrite(path, data, 0644, &e)) return Outcome::bad(e);
        if (!m_steam->setIcon(*st.steamAppId, path, &e)) return Outcome::bad(e);
    } else if (!m_steam->setArtwork(*st.steamAppId, kind, data, mime, &e)) {
        return Outcome::bad(e);
    }
    log(id, "art set: " + json::artKindName(kind));
    return Outcome::good();
}

Outcome Engine::applyArt(const QString& id, const ArtCandidate& art, const JobContext& ctx) {
    if (!m_store.state(id).steamAppId) return Outcome::bad(QStringLiteral("add it to Steam first"));
    ctx.step(id, QStringLiteral("Downloading art"), 20);
    const HttpResponse r = http::get(QUrl(art.url), {});
    if (!r.ok()) return Outcome::bad(r.error.isEmpty() ? QStringLiteral("art download failed (HTTP %1)").arg(r.status) : r.error);
    ctx.step(id, QStringLiteral("Setting art"), 70);
    const Outcome o = applyArtData(id, art.kind, r.body);
    if (o.ok) ctx.step(id, QStringLiteral("Done"), 100);
    return o;
}

void Engine::autoArt(const AppConfig& app, const JobContext& ctx) {
    if (!m_store.settings().fetchArtAutomatically) return;
    if (m_store.extra(app.id)["artDone"].toBool()) return;
    ctx.step(app.id, QStringLiteral("Fetching art"), 97);
    int set = 0;
    if (!m_store.steamGridDbKey().isEmpty()) for (ArtKind k : {ArtKind::Portrait, ArtKind::Wide, ArtKind::Hero, ArtKind::Logo, ArtKind::Icon}) {
        if (ctx.stop()) return;
        const auto found = searchArt(app.id, k, true);
        if (!found.ok() || found.value->isEmpty()) continue;
        if (applyArt(app.id, found.value->first(), JobContext{}).ok) set++;
    }
    if (set > 0) { m_store.updateExtra(app.id, [](QJsonObject& e) { e["artDone"] = true; }); return; }
    // SteamGridDB doesn't know it: the project's card on GitHub, once, so the entry isn't blank.
    const RepoRef ref = sources::repoOf(app);
    if (ref.kind != SourceKind::GitHub || ctx.stop() || m_store.extra(app.id)["cardDone"].toBool()) return;
    const QString base = qEnvironmentVariable("FTPLUS_CARD_BASE", QStringLiteral("https://opengraph.githubassets.com"));
    const HttpResponse card = http::get(QUrl(base + "/1/" + ref.slug()), {}, {}, {}, 15000);
    if (card.ok() && applyArtData(app.id, ArtKind::Wide, card.body).ok)
        m_store.updateExtra(app.id, [](QJsonObject& e) { e["cardDone"] = true; });
}

Result<QList<ArtCandidate>> Engine::searchArt(const QString& id, ArtKind kind, bool sureOnly) {
    const auto app = m_store.app(id);
    if (!app) return {std::nullopt, QStringLiteral("unknown app")};
    SteamGridDb sgdb(m_store.steamGridDbKey());
    QString e;
    int game = m_store.extra(id)["sgdbGame"].toInt();
    if (game <= 0) {
        if (!sgdb.searchGame(app->name, game, &e, sureOnly)) return {std::nullopt, e};
        m_store.updateExtra(id, [&](QJsonObject& x) { x["sgdbGame"] = game; });
    }
    QList<ArtCandidate> out;
    if (!sgdb.art(game, kind, out, &e)) return {std::nullopt, e};
    return {out, {}};
}

namespace {
QMutex g_checksMutex;
}

void Engine::rememberInstallable(const QString& slug, bool installable) {
    QMutexLocker l(&g_checksMutex);
    const QString f = paths().cacheDir + "/catalog-checks.json";
    QByteArray b;
    readFile(f, b);
    QJsonObject o = QJsonDocument::fromJson(b).object();
    if (o.contains(slug.toLower()) && o[slug.toLower()].toBool() == installable) return;
    o[slug.toLower()] = installable;
    atomicWrite(f, QJsonDocument(o).toJson(QJsonDocument::Compact));
}

Result<QList<CatalogEntry>> Engine::catalog(bool refresh) {
    const QList<catalog::OwnEntry> own = catalog::builtIn();
    // awesome-steam-frame, cached with its ETag.
    const QString cache = paths().cacheDir + "/awesome-steam-frame.md", etagFile = cache + ".etag";
    QByteArray md, etag;
    const bool haveCache = readFile(cache, md);
    QString fetchError;
    // Twelve hours is long enough: a Frame that's never restarted still hears about new apps.
    const QDateTime looked = QFileInfo(cache + ".checked").lastModified();
    const bool old = !looked.isValid() || looked.secsTo(QDateTime::currentDateTime()) > 12 * 3600 || looked > QDateTime::currentDateTime();
    if (refresh || !haveCache || old) {
        Headers h;
        if (haveCache && readFile(etagFile, etag) && !etag.isEmpty()) h << qMakePair(QByteArrayLiteral("If-None-Match"), etag);
        const HttpResponse r = http::get(QUrl(catalog::defaultAwesomeUrl()), h);
        // Only a whole list replaces the one we have.
        if (r.ok() && !catalog::parseAwesome(r.body).isEmpty()) {
            md = r.body;
            atomicWrite(cache, md);
            if (r.headers.contains("etag")) atomicWrite(etagFile, r.headers.value("etag"));
            else QFile::remove(etagFile);
        }
        if (r.ok() || r.status == 304) atomicWrite(cache + ".checked", {});
        else {
            fetchError = r.error.isEmpty() ? QStringLiteral("the awesome-steam-frame list answered HTTP %1").arg(r.status) : r.error;
        }
    }
    QByteArray checksRaw;
    readFile(paths().cacheDir + "/catalog-checks.json", checksRaw);
    const QJsonObject checks = QJsonDocument::fromJson(checksRaw).object();
    const QHash<QString, catalog::FoundRepo> found = catalog::foundRepos(paths().cacheDir);
    QSet<QString> added;
    for (const auto& a : m_store.apps()) added.insert(sources::repoOf(a).key().toLower());

    QList<CatalogEntry> out;
    QHash<QString, int> bySlug;
    for (const auto& e : own) {
        CatalogEntry c = e.entry;
        const QString slug = GitHub::parseRepo(c.config.url).slug().toLower();
        c.added = added.contains(slug);
        bySlug.insert(slug, out.size());
        for (const auto& al : e.aliases) {
            bySlug.insert(al.toLower(), out.size());
            if (added.contains(al.toLower())) c.added = true;   // added before the repo was renamed
        }
        out << c;
    }
    QSet<QString> ids;
    for (const auto& c : out) ids.insert(c.config.id);
    const auto hidden = catalog::hiddenByCatalog();
    for (CatalogEntry c : catalog::parseAwesome(md)) {
        const QString slug = GitHub::parseRepo(c.config.url).slug().toLower();
        if (hidden.contains(slug)) continue;
        if (bySlug.contains(slug)) {
            CatalogEntry& mine = out[bySlug.value(slug)];
            if (mine.description.isEmpty()) mine.description = c.description;
            continue;
        }
        QString id = c.config.id;
        for (int n = 2; ids.contains(id); ++n) id = c.config.id + "-" + QString::number(n);
        ids.insert(id);
        c.config.id = id;
        c.added = added.contains(slug);
        if (checks.contains(slug)) { c.checked = true; c.installable = checks[slug].toBool(); }
        else if (found.contains(slug) && found[slug].checked.isValid()) { c.checked = true; c.installable = found[slug].installable; }
        bySlug.insert(slug, out.size());
        out << c;
    }
    // Found on GitHub: only the ones with a Frame download.
    QStringList slugs = found.keys();
    slugs.sort();
    for (const QString& slug : slugs) {
        const catalog::FoundRepo& f = found[slug];
        if (!f.installable || f.gone || hidden.contains(slug) || bySlug.contains(slug)) continue;
        if (checks.contains(slug) && !checks[slug].toBool()) continue;   // an install or a lookup since then found none
        const RepoRef ref = GitHub::parseRepo(f.slug);
        if (!ref.valid()) continue;
        CatalogEntry c;
        c.config.name = ref.name;
        c.config.author = ref.owner;
        c.config.url = ref.url();
        c.config.id = ref.name.toLower();
        for (int n = 2; ids.contains(c.config.id); ++n) c.config.id = ref.name.toLower() + "-" + QString::number(n);
        ids.insert(c.config.id);
        c.description = f.description;
        c.section = QString::fromLatin1(catalog::kGithubSection);
        c.config.categories = {c.section};
        c.origin = QStringLiteral("github");
        c.stars = f.stars;
        c.installable = c.checked = true;
        c.added = added.contains(slug);
        out << c;
    }
    if (md.isEmpty() && !fetchError.isEmpty() && out.isEmpty()) return {std::nullopt, fetchError};
    return {out, {}};
}

void Engine::discoverMore(bool force, const std::function<bool()>& stop) {
    static QMutex one;
    if (!one.tryLock()) return;
    const auto unlock = qScopeGuard([] { one.unlock(); });
    const QString file = paths().cacheDir + "/discover.json";
    QHash<QString, catalog::FoundRepo> found = catalog::foundRepos(paths().cacheDir);
    const QDateTime now = QDateTime::currentDateTimeUtc();
    QByteArray raw;
    readFile(file, raw);
    QDateTime searched = QDateTime::fromString(QJsonDocument::fromJson(raw).object()["searched"].toString(), Qt::ISODate);
    const bool token = !m_store.githubToken().isEmpty();
    const int envMost = qEnvironmentVariableIntValue("FTPLUS_DISCOVER_MOST");
    int most = envMost > 0 ? envMost : token ? 100 : 12;
    const int keep = envMost > 0 ? 5 : token ? 500 : 30;   // left for checks and installs
    const auto stopped = [&] { return stop && stop(); };

    if (force || !searched.isValid() || searched > now || searched.secsTo(now) > 12 * 3600) {
        bool all = true;
        for (const char* q : {"topic:steam-frame", "topic:steamframe", "\"steam frame\" in:name,description",
                              "steamframe in:name,description", "\"steam-frame\" in:name"}) {
            if (stopped()) return;
            QList<QJsonObject> items;
            FetchError err;
            if (!github().search(QString::fromLatin1(q), items, &err, 100, QStringLiteral("updated"))) { all = false; break; }
            for (const QJsonObject& o : items) {
                const QString slug = o["full_name"].toString();
                if (!GitHub::parseRepo(slug).valid() || o["private"].toBool()) continue;
                catalog::FoundRepo& f = found[slug.toLower()];
                f.slug = slug;
                f.description = o["description"].toString().simplified().left(300);
                f.stars = o["stargazers_count"].toInt();
                f.pushed = QDateTime::fromString(o["pushed_at"].toString(), Qt::ISODate);
                f.gone = o["fork"].toBool() || o["archived"].toBool();
            }
        }
        if (all) searched = now;
    }

    // The awesome list's apps get their answer here too, before the ones only found by the search.
    QByteArray md, checksRaw;
    readFile(paths().cacheDir + "/awesome-steam-frame.md", md);
    readFile(paths().cacheDir + "/catalog-checks.json", checksRaw);
    const QJsonObject checks = QJsonDocument::fromJson(checksRaw).object();
    QStringList ask;
    QSet<QString> listed;
    for (const CatalogEntry& e : catalog::parseAwesome(md)) {
        const QString slug = GitHub::parseRepo(e.config.url).slug();
        listed << slug.toLower();
        if (!checks.contains(slug.toLower()) && !found.value(slug.toLower()).checked.isValid()) ask << slug;
    }
    QList<catalog::FoundRepo> later;
    const auto hidden = catalog::hiddenByCatalog();
    for (auto it = found.cbegin(); it != found.cend(); ++it) {
        if (it->gone || hidden.contains(it.key()) || listed.contains(it.key()) || catalog::builtInFor(it.key())) continue;
        // Again only when it was pushed to since, and not at once: 2 days without a download, a week with one.
        const bool due = !it->checked.isValid() || (it->pushed > it->checked && it->checked.daysTo(now) >= (it->installable ? 7 : 2));
        if (due) later << *it;
    }
    std::sort(later.begin(), later.end(), [](const auto& a, const auto& b) { return a.stars != b.stars ? a.stars > b.stars : a.slug < b.slug; });
    for (const auto& f : later) ask << f.slug;

    for (const QString& slug : ask) {
        if (most-- <= 0 || stopped()) break;
        GitHub gh = github();
        QList<Release> rels;
        FetchError err;
        const RepoRef ref = GitHub::parseRepo(slug);
        if (!gh.releases(ref, rels, &err) && !err.notFound) break;   // offline or out of requests: next time
        catalog::FoundRepo& f = found[slug.toLower()];
        f.slug = slug;
        f.checked = now;
        AppOptions o;
        o.includePrereleases = true;
        const picker::Pick p = picker::pick(rels, o);
        // The list's apps are picked by people; a repo from the search has to say it's for the Frame.
        f.installable = p.release && (listed.contains(slug.toLower()) ||
                                      std::any_of(p.candidates.begin(), p.candidates.end(), [](const Asset& a) { return picker::namesFrame(a.name); }));
        if (gh.rateRemaining() >= 0 && gh.rateRemaining() < keep) break;
    }
    atomicWrite(file, catalog::foundJson(found, searched));
}

// ---- import / export ----

QByteArray Engine::exportJson() const {
    QJsonArray apps;
    for (const auto& a : m_store.apps()) apps.append(json::toJson(a));
    QJsonObject root{{"format", "frametanium-plus"}, {"version", 1}, {"apps", apps}};
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

ImportReport Engine::importJson(const QByteArray& data) {
    ImportReport rep;
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &pe);
    if (doc.isNull()) { rep.messages << "not JSON: " + pe.errorString(); return rep; }
    // Obtainium's export: its apps carry additionalSettings (a bare list in old versions).
    const QJsonArray list = doc.isArray() ? doc.array() : doc.object()["apps"].toArray();
    if (!list.isEmpty() && list.first().toObject().contains("additionalSettings")) return importObtainium(data);
    if (doc.isArray()) return importFrameUpdates(data);   // frame-updates apps.json
    const QJsonObject root = doc.object();
    if (root.contains("apps") && root["apps"].isArray()) {
        for (const auto& v : root["apps"].toArray()) {
            AppConfig c = json::configFrom(v.toObject());
            if (c.id.isEmpty() || !sources::parse(c.url).valid()) { rep.skipped++; rep.messages << "skipped an entry without a link"; continue; }
            const bool exists = m_store.app(c.id).has_value();
            m_store.putApp(c);
            exists ? rep.updated++ : rep.added++;
        }
        return rep;
    }
    // frame-updates installed.json: {id: {tag, time, mtime}}
    int n = 0;
    for (auto it = root.begin(); it != root.end(); ++it) {
        const QJsonObject o = it->toObject();
        if (!o.contains("tag")) continue;
        n++;
        if (!m_store.app(it.key())) { rep.skipped++; continue; }
        m_store.updateState(it.key(), [&](AppState& s) {
            if (s.installedVersion.isEmpty()) s.installedVersion = version::normalize(o["tag"].toString());
            if (o.contains("time")) s.installedAt = QDateTime::fromSecsSinceEpoch(qint64(o["time"].toDouble()));
        });
        rep.updated++;
    }
    if (n == 0) rep.messages << "nothing to import in this file";
    return rep;
}

ImportReport Engine::importFrameUpdates(const QByteArray& appsJson, const QByteArray& installedJson) {
    ImportReport rep;
    const QJsonArray list = QJsonDocument::fromJson(appsJson).array();
    for (const auto& v : list) {
        const QJsonObject o = v.toObject();
        const QString repo = o["repo"].toString();
        if (!GitHub::parseRepo(repo).valid()) { rep.skipped++; continue; }
        AppConfig c;
        c.id = o["id"].toString().toLower();
        if (c.id.isEmpty()) c.id = m_store.uniqueId(repo.section('/', 1));
        c.name = o["name"].toString(c.id);
        c.author = repo.section('/', 0, 0);
        c.url = "https://github.com/" + repo;
        AppOptions& op = c.options;
        op.includePrereleases = o["prereleases"].toBool(false);
        op.fallbackToOlderReleases = true;
        QString assetRe = globToRegex(o["asset"].toString("*"));
        QStringList ex;
        for (const auto& e : o["exclude"].toArray()) ex << globToRegex(e.toString()).mid(1).chopped(1);
        if (!ex.isEmpty()) assetRe = "^(?!(?:" + ex.join('|') + ")$)" + assetRe.mid(1);
        op.assetRegex = assetRe;
        QStringList skip;
        for (const auto& t : o["skip_tags"].toArray()) skip << QRegularExpression::escape(t.toString());
        if (!skip.isEmpty()) op.excludeTagsRegex = "^(?:" + skip.join('|') + ")$";
        const QString kind = o["kind"].toString();
        // "self" (it updates itself) is installable here too: its download decides the kind.
        if (kind == "installer") op.kind = InstallKind::Installer;
        else if (kind == "appimage" || (kind == "self" && picker::isAppImage(o["asset"].toString()))) op.kind = InstallKind::AppImage;
        else if (kind == "self") op.kind = InstallKind::Auto;
        else { op.kind = InstallKind::TrackOnly; op.trackOnly = true; }
        op.note = kind == "self" ? QString() : o["note"].toString();
        if (op.trackOnly && op.note.isEmpty()) op.note = "not updated here";
        op.installerPath = o["installer"].toString();
        for (const auto& v : o["args"].toArray()) op.installerArgs << v.toString();
        if (kind == "appimage" || kind == "self") op.appImagePath = o["path"].toString();
        const QJsonObject ver = o["version"].toObject();
        op.versionFile = ver["file"].toString(ver["link"].toString());
        for (const auto& p : o["process"].toArray()) op.processes << p.toString();
        // These already have their Steam entries (their installers or made by hand).
        op.addToSteam = false;
        if (!o["env"].toObject().isEmpty()) rep.messages << c.name + ": installer environment settings were dropped";
        // What the built-in catalog knows (FrameYap's --yes, LegendFrame's version marker) fills in what the list lacks.
        if (const auto own = catalog::builtInFor(repo)) {
            const AppOptions& known = own->entry.config.options;
            if (op.installerArgs.isEmpty()) op.installerArgs = known.installerArgs;
            if (op.versionFile.isEmpty()) op.versionFile = known.versionFile;
            if (op.installerFile.isEmpty()) op.installerFile = known.installerFile;
            if (op.program.isEmpty()) op.program = known.program;
            if (op.dataPaths.isEmpty()) op.dataPaths = known.dataPaths;
            // How the catalog installs it wins over "it updates itself" / "not updated here".
            if (op.trackOnly && !known.trackOnly) {
                op.trackOnly = false;
                op.kind = known.kind;
                op.note.clear();
                if (op.appImagePath.isEmpty()) op.appImagePath = known.appImagePath;
            }
            if (kind == "self") { op.kind = known.kind; op.trackOnly = known.trackOnly; op.note = known.note; }
            // An old repo name (BaijiVR) moves to the new one.
            c.url = own->entry.config.url;
        }
        const bool exists = m_store.app(c.id).has_value();
        m_store.putApp(c);
        exists ? rep.updated++ : rep.added++;
        // frame-updates already ran these installers without asking.
        if (kind == "installer") m_store.setTrusted(repo, true);
        m_store.updateState(c.id, [&](AppState& s) {
            if (op.trackOnly) s.kind = InstallKind::TrackOnly;
            else if (s.kind == InstallKind::Auto) s.kind = op.kind;
            if (op.kind == InstallKind::AppImage && s.installPath.isEmpty()) s.installPath = m_store.paths().expand(op.appImagePath);
        });
    }
    if (!installedJson.isEmpty()) {
        const QJsonObject inst = QJsonDocument::fromJson(installedJson).object();
        for (auto it = inst.begin(); it != inst.end(); ++it) {
            const QJsonObject o = it->toObject();
            if (!m_store.app(it.key()) || o["tag"].toString().isEmpty()) continue;
            m_store.updateState(it.key(), [&](AppState& s) {
                if (s.installedVersion.isEmpty()) s.installedVersion = version::normalize(o["tag"].toString());
                if (o.contains("time")) s.installedAt = QDateTime::fromSecsSinceEpoch(qint64(o["time"].toDouble()));
            });
            m_store.updateExtra(it.key(), [&](QJsonObject& e) {
                e["installedTag"] = o["tag"].toString();
                // frame-updates kept the AppImage mtime in seconds
                if (o.contains("mtime")) {
                    e["mtime"] = double(qint64(o["mtime"].toDouble() * 1000.0));
                    e["mtimeVersion"] = version::normalize(o["tag"].toString());
                }
            });
        }
    }
    return rep;
}

ImportReport Engine::importFrameUpdatesFromDisk() {
    QByteArray apps, installed;
    const QString h = paths().home;
    if (!readFile(h + "/.config/frame-updates/apps.json", apps)) {
        ImportReport r;
        r.messages << "no ~/.config/frame-updates/apps.json";
        return r;
    }
    readFile(h + "/.local/share/frame-updates/installed.json", installed);
    return importFrameUpdates(apps, installed);
}

namespace {
// One app another manager brings in, with the version it installed (none when it isn't installed).
struct Incoming { AppConfig config; QString tag; qint64 time = 0; bool trust = false; };

// The repos we track, also under the catalog's current name (BaijiVR is BaijiVRPlus now).
QSet<QString> trackedKeys(const QList<AppConfig>& apps) {
    QSet<QString> keys;
    for (const auto& a : apps) {
        const RepoRef r = sources::repoOf(a);
        keys << r.key().toLower();
        if (r.kind == SourceKind::GitHub)
            if (const auto own = catalog::builtInFor(r.slug())) keys << sources::parse(own->entry.config.url).key().toLower();
    }
    return keys;
}

// A GitHub repo the catalog knows comes in the catalog's way; anything else as the other manager had it.
AppConfig configFor(const RepoRef& ref, const QString& id, const QString& name) {
    if (ref.kind == SourceKind::GitHub)
        if (const auto own = catalog::builtInFor(ref.slug())) return own->entry.config;
    AppConfig c;
    c.id = id.toLower();
    c.name = name.isEmpty() ? ref.name : name;
    c.author = ref.owner.section('/', 0, 0);
    c.url = ref.url();
    if (ref.kind != SourceKind::GitHub) c.source = sources::kindName(ref.kind);
    c.options.fallbackToOlderReleases = true;
    return c;
}

// Frametanium's list as its catalog() builds it: built-ins by id, the user's entries change or add, a repo the
// user added replaces the built-in one, hidden ones go. Brings the installed ones and the ones the user added.
QList<Incoming> fromFrametanium(const QByteArray& builtinJson, const QByteArray& userJson, const QByteArray& installedJson,
                                const QString& home) {
    QMap<QString, QJsonObject> apps;
    for (const auto& v : QJsonDocument::fromJson(builtinJson).array())
        if (const QJsonObject o = v.toObject(); !o["id"].toString().isEmpty()) apps[o["id"].toString()] = o;
    const QJsonArray users = QJsonDocument::fromJson(userJson).array();
    QHash<QString, QString> addedRepo;   // lowercase repo -> the user's id
    for (const auto& v : users)
        if (const QJsonObject o = v.toObject(); !o["id"].toString().isEmpty() && !o["repo"].toString().isEmpty())
            addedRepo[o["repo"].toString().toLower()] = o["id"].toString();
    for (auto it = apps.begin(); it != apps.end();)
        it = addedRepo.value(it->value("repo").toString().toLower(), it.key()) != it.key() ? apps.erase(it) : std::next(it);
    QSet<QString> mine;
    for (const auto& v : users) {
        const QJsonObject o = v.toObject();
        const QString id = o["id"].toString();
        if (id.isEmpty()) continue;
        QJsonObject merged = apps.value(id);
        for (auto k = o.begin(); k != o.end(); ++k) merged[k.key()] = k.value();
        apps[id] = merged;
        if (!o["hidden"].toBool() && !o["repo"].toString().isEmpty()) mine << id;   // added, not a built-in's settings
    }
    const QJsonObject installed = QJsonDocument::fromJson(installedJson).object();
    QList<Incoming> out;
    for (auto it = apps.cbegin(); it != apps.cend(); ++it) {
        const QJsonObject& p = it.value();
        const QString id = it.key();
        if (p["hidden"].toBool() || id == "frametanium") continue;   // not Frametanium itself
        const RepoRef ref = GitHub::parseRepo(p["repo"].toString());
        if (!ref.valid() || ref.slug().compare("simplysanatori/FrametaniumPlus", Qt::CaseInsensitive) == 0) continue;
        const QJsonObject inst = installed[id].toObject();
        const QString mode = inst["mode"].toString(p["mode"].toString("game"));
        // Installed the way Frametanium tells: its folder is there (games: ~/devkit-game/<gameid>).
        const QString gameid = p["gameid"].toString();
        const QString folder = mode == "game" ? (gameid.isEmpty() ? QString() : home + "/devkit-game/" + gameid)
                             : mode == "auto" ? QString() : home + "/.local/share/frametanium/apps/" + id;
        const bool present = !folder.isEmpty() && QFileInfo(folder).isDir();
        if (!present && !mine.contains(id)) continue;   // only its catalog, not one of the user's apps
        Incoming in;
        in.config = configFor(ref, id, p["name"].toString());
        AppOptions& op = in.config.options;
        if (!catalog::builtInFor(ref.slug())) {
            const QString asset = p["asset"].toString();
            if (!asset.isEmpty()) op.assetRegex = globToRegex(asset);
            if (mode == "installer") { op.kind = InstallKind::Installer; op.addToSteam = false; }
            else if (p["type"].toString() == "appimage" || picker::isAppImage(asset)) op.kind = InstallKind::AppImage;
        }
        op.includePrereleases = op.includePrereleases || p["prereleases"].toBool();
        in.trust = mode == "installer" && present;   // Frametanium already ran its installer
        const QString tag = inst["tag"].toString();
        if (present && !tag.isEmpty() && tag != "unknown") {
            in.tag = tag;
            in.time = qint64(inst["time"].toDouble());
        }
        out << in;
    }
    return out;
}

// Obtainium's export: {"apps": [...]} (or a bare list in old versions). Its installed versions are Android ones.
QList<Incoming> fromObtainium(const QByteArray& data, ImportReport& rep) {
    const QJsonDocument doc = QJsonDocument::fromJson(data);
    const QJsonArray list = doc.isArray() ? doc.array() : doc.object()["apps"].toArray();
    QList<Incoming> out;
    int other = 0;
    for (const auto& v : list) {
        const QJsonObject o = v.toObject();
        RepoRef ref = sources::parse(o["url"].toString());
        const QString via = o["overrideSource"].toString();   // its source class when the host isn't the usual one
        if (ref.kind == SourceKind::Unknown && via == "GitLab") ref = sources::withKind(ref, SourceKind::GitLab);
        else if (ref.kind == SourceKind::Unknown && via == "Codeberg") ref = sources::withKind(ref, SourceKind::Forgejo);
        else if (ref.kind == SourceKind::GitHub && !via.isEmpty() && via != "GitHub") ref = {};
        if (!ref.valid() || ref.kind == SourceKind::Unknown) { other++; continue; }
        const QJsonObject extra = QJsonDocument::fromJson(o["additionalSettings"].toString().toUtf8()).object();
        Incoming in;
        in.config = configFor(ref, ref.name, o["name"].toString());
        AppOptions& op = in.config.options;
        op.includePrereleases = op.includePrereleases || extra["includePrereleases"].toBool();
        if (extra.contains("fallbackToOlderReleases")) op.fallbackToOlderReleases = extra["fallbackToOlderReleases"].toBool();
        out << in;
    }
    rep.skipped += other;
    if (other) rep.messages << QStringLiteral("%1 not on GitHub, GitLab or Codeberg").arg(other);
    return out;
}

void addIncoming(Store& store, const QList<Incoming>& list, ImportReport& rep) {
    QSet<QString> have = trackedKeys(store.apps());
    for (Incoming in : list) {
        AppConfig& c = in.config;
        const RepoRef ref = sources::repoOf(c);
        if (have.contains(ref.key().toLower())) { rep.skipped++; continue; }
        have << ref.key().toLower();
        c.id = store.uniqueId(c.id.isEmpty() ? ref.name.toLower() : c.id);
        store.putApp(c);
        rep.added++;
        if (in.trust) store.setTrusted(ref.key(), true);
        if (in.tag.isEmpty()) continue;
        // What it installed, so it doesn't show as an update.
        store.updateState(c.id, [&](AppState& s) {
            s.installedVersion = version::normalize(in.tag);
            if (in.time > 0) s.installedAt = QDateTime::fromSecsSinceEpoch(in.time);
            if (s.kind == InstallKind::Auto) s.kind = c.options.kind;
            if (c.options.kind == InstallKind::AppImage && s.installPath.isEmpty() && !c.options.appImagePath.isEmpty())
                s.installPath = store.paths().expand(c.options.appImagePath);
        });
        store.updateExtra(c.id, [&](QJsonObject& e) { e["installedTag"] = in.tag; });
    }
}

int newApps(const QList<Incoming>& list, const QSet<QString>& have) {
    QSet<QString> seen;
    for (const auto& in : list) {
        const QString k = sources::repoOf(in.config).key().toLower();
        if (!have.contains(k)) seen << k;
    }
    return int(seen.size());
}

// The newest obtainium-export*.json in ~/Downloads or ~/Documents.
QString obtainiumExport(const QString& home) {
    QFileInfo best;
    for (const QString& d : {home + "/Downloads", home + "/Documents"})
        for (const QFileInfo& f : QDir(d).entryInfoList({"obtainium-export*.json"}, QDir::Files))
            if (!f.isSymLink() && (!best.exists() || f.lastModified() > best.lastModified())) best = f;
    return best.exists() ? best.absoluteFilePath() : QString();
}

struct FrametaniumFiles { QByteArray builtin, user, installed; bool found = false; };
FrametaniumFiles frametaniumFiles(const QString& home) {
    FrametaniumFiles f;
    const bool a = readFile(home + "/.local/share/frametanium/service/catalog.json", f.builtin);
    const bool b = readFile(home + "/.config/frametanium/catalog.json", f.user);
    const bool c = readFile(home + "/.config/frametanium/installed.json", f.installed);
    f.found = a || b || c;
    return f;
}
} // namespace

ImportReport Engine::importFrametanium(const QByteArray& builtinJson, const QByteArray& userJson, const QByteArray& installedJson) {
    ImportReport rep;
    addIncoming(m_store, fromFrametanium(builtinJson, userJson, installedJson, paths().home), rep);
    return rep;
}

ImportReport Engine::importObtainium(const QByteArray& exportJson) {
    ImportReport rep;
    const QList<Incoming> list = fromObtainium(exportJson, rep);
    addIncoming(m_store, list, rep);
    return rep;
}

QList<OtherManager> Engine::otherManagers() const {
    QList<OtherManager> out;
    const QString h = paths().home;
    const QSet<QString> have = trackedKeys(m_store.apps());
    QByteArray fu;
    if (readFile(h + "/.config/frame-updates/apps.json", fu)) {
        QSet<QString> fresh;
        for (const auto& v : QJsonDocument::fromJson(fu).array()) {
            const RepoRef r = GitHub::parseRepo(v.toObject()["repo"].toString());
            if (!r.valid()) continue;
            const auto own = catalog::builtInFor(r.slug());
            const QString k = (own ? sources::parse(own->entry.config.url) : r).key().toLower();
            if (!have.contains(k)) fresh << k;
        }
        if (!fresh.isEmpty()) out << OtherManager{"frame-updates", "Frame Updates", int(fresh.size()), {}};
    }
    if (const FrametaniumFiles f = frametaniumFiles(h); f.found)
        if (const int n = newApps(fromFrametanium(f.builtin, f.user, f.installed, h), have))
            out << OtherManager{"frametanium", "Frametanium", n, {}};
    if (const QString file = obtainiumExport(h); !file.isEmpty()) {
        QByteArray data;
        ImportReport ignored;
        if (readFile(file, data))
            if (const int n = newApps(fromObtainium(data, ignored), have))
                out << OtherManager{"obtainium", "Obtainium", n, file};
    }
    return out;
}

ImportReport Engine::importFromManager(const QString& key) {
    const QString h = paths().home;
    if (key == "frame-updates") return importFrameUpdatesFromDisk();
    if (key == "frametanium") {
        const FrametaniumFiles f = frametaniumFiles(h);
        if (!f.found) { ImportReport r; r.messages << "no Frametanium lists found"; return r; }
        return importFrametanium(f.builtin, f.user, f.installed);
    }
    if (key == "obtainium") {
        QByteArray data;
        const QString file = obtainiumExport(h);
        if (file.isEmpty() || !readFile(file, data)) { ImportReport r; r.messages << "no obtainium-export file in Downloads or Documents"; return r; }
        return importObtainium(data);
    }
    ImportReport r;
    r.messages << "unknown app manager " + key;
    return r;
}

} // namespace ftp
