// Headless modes for scripts and SSH. Progress goes to stderr, results to stdout.
#include "cli.h"
#include "../core/api.h"
#include "../core/background.h"
#include "../core/http.h"
#include "../core/install/procs.h"
#include "../core/sources/github.h"
#include "../core/sources/source.h"
#include "../core/steam/cefsteam.h"
#include <QCoreApplication>
#include <QFile>
#include <QEventLoop>
#include <QFutureWatcher>
#include <QHash>
#include <QRegularExpression>
#include <QThread>
#include <QTextStream>
#include <cstdio>
#include <unistd.h>

namespace ftp {

namespace {

QTextStream& out() { static QTextStream s(stdout); return s; }
QTextStream& err() { static QTextStream s(stderr); return s; }

const char* const kUsage =
    "usage: frametanium-plus --list\n"
    "       frametanium-plus --check\n"
    "       frametanium-plus --update-all --yes\n"
    "       frametanium-plus --add <link or owner/name>   (GitHub, GitLab or Forgejo)\n"
    "       frametanium-plus --install <link, owner/name or id>\n"
    "       frametanium-plus --discover   (looks for Frame apps on GitHub and lists what Discover has)\n"
    "       frametanium-plus --import <file.json>   (our export, frame-updates apps.json / installed.json, an Obtainium export)\n"
    "       frametanium-plus --import frame-updates|frametanium|obtainium   (from where that manager keeps its list)\n"
    "       frametanium-plus --background   (what Settings, In the background says: off, check, or check and install)\n"
    "       frametanium-plus --apply-background | --remove-background\n"
    "       frametanium-plus --steam-entries [--dev] | --remove-steam-entries [--dev]\n";

bool interactive() { return ::isatty(0) && ::isatty(2); }

QString askLine(const QString& prompt) {
    err() << prompt << Qt::flush;
    char buf[512];
    if (!std::fgets(buf, sizeof buf, stdin)) return {};
    return QString::fromLocal8Bit(buf).trimmed();
}

QString statusOf(const AppConfig& a, const AppState& s) {
    if (a.options.trackOnly || a.options.kind == InstallKind::TrackOnly)
        return a.options.note.isEmpty() ? QStringLiteral("track only") : a.options.note;
    if (!s.lastError.isEmpty()) return "error: " + s.lastError;
    if (s.installedVersion.isEmpty()) return QStringLiteral("not installed");
    if (s.devBuild) return QStringLiteral("dev build: not updated");
    if (s.updateAvailable) return QStringLiteral("update");
    return QStringLiteral("up to date");
}

void printTable(ICore& core) {
    const QList<AppConfig> apps = core.apps();
    int w = 4;
    for (const auto& a : apps) w = qMax(w, int(a.id.size()));
    for (const auto& a : apps) {
        const AppState s = core.state(a.id);
        out() << a.id.leftJustified(w + 2) << (s.installedVersion.isEmpty() ? "-" : s.installedVersion).leftJustified(22)
              << (s.latestVersion.isEmpty() ? "-" : s.latestVersion).leftJustified(18) << statusOf(a, s) << "\n";
    }
    out().flush();
}

// Runs the event loop until `job` finishes; answers questions; prints progress. Returns ok.
bool waitJob(ICore& core, JobId job, bool yes, QString* message = nullptr) {
    QEventLoop loop;
    bool ok = false;
    QHash<QString, QPair<QString, int>> last;   // app -> (step, percent/10)
    QList<QMetaObject::Connection> cs;
    cs << QObject::connect(&core, &ICore::jobProgress, &loop, [&](JobId j, const QString& app, const QString& step, int pc) {
        if (j != job) return;
        const auto key = qMakePair(step, pc / 10);
        if (last.value(app) == key && pc != 100) return;
        last[app] = key;
        err() << QString::number(pc).rightJustified(4) << "%  " << step << (app.isEmpty() ? "" : " " + app) << "\n" << Qt::flush;
    });
    cs << QObject::connect(&core, &ICore::appFinished, &loop, [&](JobId j, const QString& app, bool good, const QString& msg) {
        if (j != job) return;
        out() << app << ": " << (good ? "" : "FAILED: ") << msg << "\n" << Qt::flush;
    });
    cs << QObject::connect(&core, &ICore::needsConfirm, &loop, [&](JobId j, ConfirmKind kind, const QVariantMap& d) {
        if (j != job) return;
        QString answer = "no";
        switch (kind) {
        case ConfirmKind::TrustInstaller:
            // --yes never trusts an installer: that needs a person.
            if (interactive()) {
                err() << "\n" << d["repo"].toString() << " installs with its own script, " << d["scriptPath"].toString()
                      << ". Its first lines:\n\n" << d["firstLines"].toString() << "\n\n"
                      << "Later updates of this app run its installer without asking again.\n";
                const QString a = askLine("Trust and install? [y/N] ");
                if (a.startsWith('y', Qt::CaseInsensitive)) answer = "yes";
            } else {
                err() << d["repo"].toString() << ": its installer is not trusted yet; install it once from the app or a terminal\n";
            }
            break;
        case ConfirmKind::PickAsset:
        case ConfirmKind::PickProgram: {
            const QStringList choices = d["choices"].toStringList();
            if (interactive()) {
                err() << (kind == ConfirmKind::PickAsset ? "Which download?\n" : "Which program starts it?\n");
                for (int i = 0; i < choices.size(); ++i) err() << "  " << (i + 1) << ") " << choices[i] << "\n";
                const int n = askLine("Number: ").toInt();
                if (n >= 1 && n <= choices.size()) answer = choices[n - 1];
            } else {
                err() << "more than one choice (" << choices.join(", ") << "); run it in a terminal to pick\n";
            }
            break;
        }
        case ConfirmKind::CloseRunningApp:
            err() << d["name"].toString() << " is running (" << d["process"].toString() << ")\n";
            if (interactive() && !yes) {
                const QString a = askLine("Close it, then press Enter to go on (or n to stop): ");
                if (!a.startsWith('n', Qt::CaseInsensitive)) answer = "yes";
            }
            break;
        }
        core.confirm(j, answer);
    });
    cs << QObject::connect(&core, &ICore::jobFinished, &loop, [&](JobId j, bool good, const QString& msg) {
        if (j != job) return;
        ok = good;
        if (message) *message = msg;
        loop.quit();
    });
    cs << QObject::connect(&core, &ICore::rateLimit, &loop, [&](int remaining, const QDateTime& reset) {
        if (remaining == 0) err() << "GitHub's rate limit is used up until " << reset.toLocalTime().toString("HH:mm") << "\n" << Qt::flush;
    });
    if (core.runningJobs().contains(job)) loop.exec();
    for (const auto& c : cs) QObject::disconnect(c);
    return ok;
}

template <typename T> T waitFuture(QFuture<T> f) {
    QFutureWatcher<T> w;
    QEventLoop loop;
    QObject::connect(&w, &QFutureWatcher<T>::finished, &loop, &QEventLoop::quit);
    w.setFuture(f);
    if (!f.isFinished()) loop.exec();
    return f.result();
}

// The id for an existing app, by id or by its link.
QString findApp(ICore& core, const QString& arg) {
    for (const auto& a : core.apps()) if (a.id == arg) return a.id;
    const RepoRef want = sources::parse(arg);
    if (!want.valid()) return {};
    for (const auto& a : core.apps()) {
        const RepoRef have = sources::repoOf(a);
        if (sources::withKind(want, have.kind).key().compare(have.key(), Qt::CaseInsensitive) == 0) return a.id;
    }
    return {};
}

int addApp(ICore& core, const QString& url, QString* idOut) {
    AppOptions o;
    o.includePrereleases = core.settings().prereleasesByDefault;
    o.addToSteam = core.settings().addToSteamByDefault;
    const Result<ResolvedApp> res = waitFuture(core.resolveUrl(url, o));
    if (!res.ok()) { err() << url << ": " << res.error << "\n"; return 1; }
    const AppConfig* r = &res.value->config;
    core.addApp(*r);
    *idOut = r->id;
    // addApp checks it right away (this adopts an install that is already there).
    for (JobId j : core.runningJobs()) waitJob(core, j, false);
    const AppState s = core.state(r->id);
    out() << "added " << r->id << " (" << r->url << ")";
    if (r->options.trackOnly) out() << ": no download for the Frame, track only";
    else if (!s.installedVersion.isEmpty()) out() << ": installed " << s.installedVersion;
    out() << "\n" << Qt::flush;
    return 0;
}

// Plus's own two library entries (the app and Update All), made from the installed folder. Used by install.sh.
int steamEntries(bool remove, bool dev) {
    const QString dir = QCoreApplication::applicationDirPath();
    const QString sfx = dev ? QStringLiteral(" (Dev)") : QString();
    struct Entry { QString name, exe; };
    const QList<Entry> entries{{"Frametanium Plus" + sfx, dir + "/run.sh"}};
    CefSteam steam;
    int rc = 0;
    // Update All used to be a second Steam entry; it's a launcher shortcut now (install.sh). Drop the old entry.
    {
        QString error;
        if (const auto old = steam.findShortcut(dir + "/update-all.sh", {}, &error)) {
            if (steam.removeShortcut(*old, &error)) out() << "removed the old Update All entry\n";
            else err() << "old Update All entry: " << error << "\n";
        }
    }
    for (const Entry& e : entries) {
        QString error;
        if (remove) {
            if (const auto id = steam.findShortcut(e.exe, {}, &error)) {
                if (!steam.removeShortcut(*id, &error)) { err() << e.name << ": " << error << "\n"; rc = 1; }
                else out() << "removed " << e.name << "\n";
            }
            continue;
        }
        SteamAppId id = 0;
        if (!steam.ensureShortcut(e.name, e.exe, dir, false, id, &error)) { err() << e.name << ": " << error << "\n"; rc = 1; continue; }
        const QString d = dev ? QStringLiteral("-dev") : QString();
        const QList<QPair<ArtKind, QString>> art{{ArtKind::Portrait, "portrait" + d}, {ArtKind::Wide, "wide" + d},
                                                 {ArtKind::Hero, "hero" + d}, {ArtKind::Logo, "logo"}};
        for (const auto& [kind, file] : art) {
            QFile f(dir + "/art/" + file + ".png");
            if (f.open(QIODevice::ReadOnly) && !steam.setArtwork(id, kind, f.readAll(), "png", &error))
                err() << e.name << " art: " << error << "\n";
        }
        const QString icon = dir + "/art/icon" + d + ".png";
        if (QFile::exists(icon) && !steam.setIcon(id, icon, &error)) err() << e.name << " icon: " << error << "\n";
        out() << e.name << ": " << id << "\n";
    }
    out() << Qt::flush;
    return rc;
}

// The timer's run. Exits background::kTryLater (systemd tries again in 15 minutes) while a game runs or
// there's no network yet; any other outcome waits for the next timer.
int runBackground(ICore& core) {
    const QString mode = core.settings().background;
    if (mode != "check" && mode != "install") { out() << "background updates are off\n" << Qt::flush; return 0; }
    if (const auto game = procs::steamGameRunning()) {
        out() << "a game is running (" << *game << "): trying again in 15 minutes\n" << Qt::flush;
        return background::kTryLater;
    }
    // Soon after the Frame starts, Wi-Fi may not be up yet (a user service can't wait for it).
    const QUrl probe(GitHub::defaultApiBase() + "/rate_limit");   // never counts against the limit
    bool online = false;
    for (int i = 0; i < 6 && !online; ++i) {
        if (i) QThread::sleep(30);
        online = http::get(probe, {}, {}, {}, 15000).status != 0;
    }
    if (!online) { out() << "no network: trying again in 15 minutes\n" << Qt::flush; return background::kTryLater; }
    if (mode == "check") {
        waitJob(core, core.checkAll(), false);
        printTable(core);
        return 0;
    }
    QString msg;
    waitJob(core, core.updateAll(), true, &msg);   // --yes: running apps are skipped, new installers not trusted
    out() << msg << "\n";
    printTable(core);
    return 0;
}

} // namespace

bool isCliMode(const QStringList& args) {
    for (const auto& a : args)
        if (a == "--check" || a == "--add" || a == "--install" || a == "--list" || a == "--yes" || a == "--import" || a == "--steam-entries" ||
            a == "--remove-steam-entries" || a == "--discover" ||
            a == "--background" || a == "--apply-background" || a == "--remove-background")
            return true;
    // --update-all with no display: headless.
    if (args.contains("--update-all") && qEnvironmentVariableIsEmpty("DISPLAY") && qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY"))
        return true;
    return false;
}

int runCli(ICore& core, const QStringList& args) {
    const bool yes = args.contains("--yes");
    auto value = [&](const QString& flag) {
        const int i = args.indexOf(flag);
        return i >= 0 && i + 1 < args.size() ? args[i + 1] : QString();
    };

    if (args.contains("--apply-background") || args.contains("--remove-background")) {
        const QString dir = QCoreApplication::applicationDirPath();
        const QString e = args.contains("--remove-background") ? background::removeIfOurs(dir)
                                                                : background::apply(core.settings().background, dir);
        if (!e.isEmpty()) { err() << "background updates: " << e << "\n"; return 1; }
        return 0;
    }
    if (args.contains("--background")) return runBackground(core);
    if (args.contains("--discover")) {   // also how catalog/github.json is made (tools/update-discover.sh)
        const auto r = waitFuture(core.discoverMore(true));
        if (!r.ok()) { err() << r.error << "\n"; return 1; }
        for (const auto& e : *r.value)
            if (e.installable) out() << e.config.url << "  " << e.section << "\n";
        out() << Qt::flush;
        return 0;
    }
    if (args.contains("--steam-entries") || args.contains("--remove-steam-entries"))
        return steamEntries(args.contains("--remove-steam-entries"), args.contains("--dev"));
    if (args.contains("--import")) {
        const QString what = value("--import");
        ImportReport r;
        if (QStringList{"frame-updates", "frametanium", "obtainium"}.contains(what)) r = core.importFromManager(what);
        else {
            QFile f(what);
            if (!f.open(QIODevice::ReadOnly)) { err() << "can't read " << f.fileName() << "\n"; return 1; }
            r = core.importJson(f.readAll());
        }
        for (const QString& m : r.messages) err() << "  " << m << "\n";
        out() << "added " << r.added << ", updated " << r.updated << ", skipped " << r.skipped << "\n" << Qt::flush;
        return 0;
    }
    if (args.contains("--list")) {
        printTable(core);
        return 0;
    }
    if (args.contains("--check")) {
        const bool ok = waitJob(core, core.checkAll(), yes);
        printTable(core);
        return ok ? 0 : 1;
    }
    if (args.contains("--update-all")) {
        if (!yes) {
            if (!interactive()) { err() << "add --yes to install the updates without asking\n"; return 2; }
            waitJob(core, core.checkAll(), false);
            QStringList ids;
            for (const auto& a : core.apps()) {
                const AppState s = core.state(a.id);
                if (s.updateAvailable && !s.devBuild && !a.options.trackOnly && a.options.kind != InstallKind::TrackOnly) {
                    ids << a.id;
                    err() << "  " << a.id << " " << s.installedVersion << " -> " << s.latestVersion << "\n";
                }
            }
            if (ids.isEmpty()) { out() << "everything is up to date\n"; return 0; }
            if (!askLine("Install these updates? [y/N] ").startsWith('y', Qt::CaseInsensitive)) return 0;
        }
        QString msg;
        const bool ok = waitJob(core, core.updateAll(), yes, &msg);
        out() << msg << "\n" << Qt::flush;
        return ok ? 0 : 1;
    }
    if (args.contains("--add")) {
        const QString url = value("--add");
        if (url.isEmpty()) { err() << kUsage; return 2; }
        if (const QString have = findApp(core, url); !have.isEmpty()) { out() << have << " is already in the list\n"; return 0; }
        QString id;
        return addApp(core, url, &id);
    }
    if (args.contains("--install")) {
        const QString what = value("--install");
        if (what.isEmpty()) { err() << kUsage; return 2; }
        QString id = findApp(core, what);
        if (id.isEmpty() && addApp(core, what, &id) != 0) return 1;
        QString msg;
        const bool ok = waitJob(core, core.install(id), yes, &msg);
        out() << id << ": " << (ok ? "" : "FAILED: ") << msg << "\n" << Qt::flush;
        return ok && !msg.startsWith(QLatin1String("skipped: ")) ? 0 : 1;   // skipped: nothing was installed
    }
    err() << kUsage;
    return 2;
}

} // namespace ftp
