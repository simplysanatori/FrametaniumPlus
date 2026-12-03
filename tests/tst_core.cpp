// The real Core: jobs on worker threads, signals on the GUI thread, confirms, single-flight checks; the CLI.
#include "cli/cli.h"
#include "core/core.h"
#include "fakehttp.h"
#include "testutil.h"
#include <QElapsedTimer>
#include <QProcess>
#include <QSignalSpy>
#include <QtTest>
using namespace ftp;

struct Repo {
    FakeHttp& srv;
    QString slug;
    QJsonArray rels;
    void add(const QString& tag, const QList<FakeAsset>& assets) {
        rels.prepend(releaseJson(srv.base(), tag, assets));
        for (const auto& a : assets) srv.route(("/dl/" + tag + "/" + a.name).toUtf8(), a.data);
        const QByteArray body = QJsonDocument(rels).toJson();
        srv.route(("/repos/" + slug + "/releases?per_page=20").toUtf8(), body, "\"" + QByteArray::number(qHash(body)) + "\"");
    }
};

static QByteArray lib(const QString& top) {
    QTemporaryDir d;
    makeArchive(d.path() + "/a.tar.gz", {{top + "/bin/tool", fakeAarch64Elf(), true}});
    return readBytes(d.path() + "/a.tar.gz");
}

// Waits for jobFinished(job) and returns (ok, message).
static QPair<bool, QString> finish(ICore& core, JobId job, QSignalSpy& spy) {
    for (int i = 0; i < 200; ++i) {
        for (const auto& args : spy)
            if (args[0].value<JobId>() == job) return {args[1].toBool(), args[2].toString()};
        spy.wait(100);
    }
    Q_UNUSED(core);
    return {false, "timeout"};
}

class TestCore : public QObject { Q_OBJECT
    QScopedPointer<TempHome> home;
    QScopedPointer<FakeHttp> srv;

private slots:
    void init() {
        home.reset(new TempHome);
        srv.reset(new FakeHttp);
        qputenv("FTPLUS_GITHUB_API", srv->base().toUtf8());
    }
    void cleanup() { srv.reset(); home.reset(); }

    void addInstallUpdateRollback() {
        // The fake server answers from this thread's event loop, which QSignalSpy::wait keeps running.
        Repo repo{*srv, "o/tool", {}};
        repo.add("v1.0.0", {{"tool-1.0.0-linux-arm64.tar.gz", lib("tool-1.0.0")}});
        Core core;
        QSignalSpy finished(&core, &ICore::jobFinished);
        QSignalSpy progress(&core, &ICore::jobProgress);
        QSignalSpy changed(&core, &ICore::stateChanged);
        bool offThread = false;
        connect(&core, &ICore::jobProgress, this, [&] { if (QThread::currentThread() != qApp->thread()) offThread = true; }, Qt::DirectConnection);
        connect(&core, &ICore::jobFinished, this, [&] { if (QThread::currentThread() != qApp->thread()) offThread = true; }, Qt::DirectConnection);

        AppConfig c;
        c.id = "tool";
        c.name = "Tool";
        c.url = "https://github.com/o/tool";
        c.options.addToSteam = false;
        core.addApp(c);
        QCOMPARE(core.apps().size(), 1);                    // in memory right away
        QCOMPARE(core.runningJobs().size(), 1);             // its first check
        auto r = finish(core, core.runningJobs().first(), finished);
        QVERIFY(r.first);
        QCOMPARE(core.state("tool").latestVersion, QString("1.0.0"));
        QVERIFY(core.state("tool").installedVersion.isEmpty());

        r = finish(core, core.install("tool"), finished);
        QVERIFY2(r.first, qPrintable(r.second));
        QCOMPARE(core.state("tool").installedVersion, QString("1.0.0"));
        QVERIFY(!progress.isEmpty());
        QVERIFY(!changed.isEmpty());
        QVERIFY(!offThread);

        repo.add("v1.1.0", {{"tool-1.1.0-linux-arm64.tar.gz", lib("tool-1.1.0")}});
        QSignalSpy perApp(&core, &ICore::appFinished);
        r = finish(core, core.updateAll(), finished);
        QVERIFY2(r.first, qPrintable(r.second));
        QCOMPARE(core.state("tool").installedVersion, QString("1.1.0"));
        QCOMPARE(perApp.size(), 1);
        r = finish(core, core.rollback("tool"), finished);
        QVERIFY2(r.first, qPrintable(r.second));
        QCOMPARE(core.state("tool").installedVersion, QString("1.0.0"));
        QVERIFY(!offThread);
    }

    void cancelStopsAStalledRequest() {
        // A server that never answers: Cancel (and closing the app) must not wait out the 30 s transfer timeout.
        FakeRoute stall;
        stall.silent = true;
        srv->route("/repos/o/slow/releases?per_page=20", stall);
        Core core;
        QSignalSpy finished(&core, &ICore::jobFinished);
        AppConfig c;
        c.id = "slow";
        c.url = "https://github.com/o/slow";
        c.options.addToSteam = false;
        core.addApp(c);
        const JobId job = core.runningJobs().first();
        QTest::qWait(400);
        QElapsedTimer t;
        t.start();
        core.cancel(job);
        const auto r = finish(core, job, finished);
        QVERIFY(!r.first);
        QVERIFY2(t.elapsed() < 3000, qPrintable(QString::number(t.elapsed())));
        // shutdown() returns at once too, with a request stalled.
        srv->seen.clear();
        core.check("slow");
        QTest::qWait(400);
        QVERIFY(!srv->seen.isEmpty());
        t.restart();
        core.shutdown();
        QVERIFY2(t.elapsed() < 3000, qPrintable(QString::number(t.elapsed())));
    }

    void gitCheckoutVersion() {
        // versionFile naming a git checkout: the highest tag on HEAD, loose (annotated, zlib-peeled) or packed.
        Repo repo{*srv, "o/co", {}};
        repo.add("v0.4.0", {});
        const QString co = home->path() + "/co";
        QDir().mkpath(co);
        auto git = [&](const QStringList& a) {
            QProcess p;
            p.setWorkingDirectory(co);
            p.start("git", QStringList{"-c", "user.name=t", "-c", "user.email=t@t", "-c", "commit.gpgSign=false",
                                       "-c", "tag.gpgSign=false", "-c", "init.defaultBranch=main"} + a);
            return p.waitForFinished() && p.exitCode() == 0;
        };
        QVERIFY(git({"init", "-q"}));
        QVERIFY(git({"commit", "-q", "--allow-empty", "-m", "a"}));
        QVERIFY(git({"tag", "v0.2.0"}));                                  // lightweight
        QVERIFY(git({"commit", "-q", "--allow-empty", "-m", "b"}));
        QVERIFY(git({"tag", "-a", "-m", "x", "v0.3.0-exp.1"}));
        QVERIFY(git({"tag", "-a", "-m", "x", "v0.3.0"}));                  // same commit, the release wins
        Core core;
        QSignalSpy finished(&core, &ICore::jobFinished);
        AppConfig c;
        c.id = "co";
        c.url = "https://github.com/o/co";
        c.options.trackOnly = true;
        c.options.addToSteam = false;
        c.options.versionFile = "~/co";
        core.addApp(c);
        QVERIFY(finish(core, core.runningJobs().first(), finished).first);
        QCOMPARE(core.state("co").installedVersion, QString("0.3.0"));
        QVERIFY(core.state("co").updateAvailable);
        QVERIFY(git({"pack-refs", "--all"}));
        QVERIFY(finish(core, core.check("co"), finished).first);
        QCOMPARE(core.state("co").installedVersion, QString("0.3.0"));
        QVERIFY(git({"checkout", "-q", "v0.2.0"}));                       // detached HEAD on a packed lightweight tag
        QVERIFY(finish(core, core.check("co"), finished).first);
        QCOMPARE(core.state("co").installedVersion, QString("0.2.0"));
    }

    void confirmAndCancel() {
        Repo repo{*srv, "o/inst", {}};
        QTemporaryDir d;
        makeArchive(d.path() + "/a.tar.gz", {{"install.sh", "mkdir -p \"$HOME/x\" && echo 2.0 > \"$HOME/x/VERSION\"\n", true}});
        repo.add("v2.0", {{"inst-linux-arm64.tar.gz", readBytes(d.path() + "/a.tar.gz")}});
        Core core;
        QSignalSpy finished(&core, &ICore::jobFinished);
        AppConfig c;
        c.id = "inst";
        c.url = "https://github.com/o/inst";
        c.options.versionFile = "~/x/VERSION";
        core.addApp(c);
        finish(core, core.runningJobs().first(), finished);

        // Cancel while it asks.
        JobId asked = 0;
        auto conn = connect(&core, &ICore::needsConfirm, this, [&](JobId j, ConfirmKind k, const QVariantMap& details) {
            QCOMPARE(k, ConfirmKind::TrustInstaller);
            QCOMPARE(details["repo"].toString(), QString("o/inst"));
            asked = j;
            core.cancel(j);
        });
        JobId job = core.install("inst");
        auto r = finish(core, job, finished);
        QVERIFY(!r.first);
        QCOMPARE(asked, job);
        disconnect(conn);
        QVERIFY(core.state("inst").installedVersion.isEmpty());

        // Say yes.
        conn = connect(&core, &ICore::needsConfirm, this, [&](JobId j, ConfirmKind, const QVariantMap&) { core.confirm(j, "yes"); });
        r = finish(core, core.install("inst"), finished);
        QVERIFY2(r.first, qPrintable(r.second));
        QCOMPARE(core.state("inst").installedVersion, QString("2.0"));
        disconnect(conn);
    }

    void multiAppSignals() {
        // updateAll: per-app progress with the app's own 0-100, appFinished per app, a "no" is a skip (ok, "skipped: "),
        // and nothing fires before the starting call has returned.
        Repo tool{*srv, "o/tool", {}};
        tool.add("v1.0.0", {{"tool-1.0.0-linux-arm64.tar.gz", lib("tool-1.0.0")}});
        Repo inst{*srv, "o/inst", {}};
        QTemporaryDir d;
        makeArchive(d.path() + "/a.tar.gz", {{"install.sh", "mkdir -p \"$HOME/y\" && echo 1.0 > \"$HOME/y/VERSION\"\n", true}});
        inst.add("v1.0", {{"inst-linux-arm64.tar.gz", readBytes(d.path() + "/a.tar.gz")}});
        Core core;
        QSignalSpy finished(&core, &ICore::jobFinished);
        AppConfig a;
        a.id = "tool";
        a.url = "https://github.com/o/tool";
        a.options.addToSteam = false;
        core.addApp(a);
        finish(core, core.runningJobs().first(), finished);
        QVERIFY(finish(core, core.install("tool"), finished).first);
        AppConfig b;
        b.id = "inst";
        b.url = "https://github.com/o/inst";
        b.options.versionFile = "~/y/VERSION";
        b.options.addToSteam = false;
        core.addApp(b);
        finish(core, core.runningJobs().first(), finished);
        // Pretend inst 0.9 is installed so it has an update; it asks to trust its installer, and we say no.
        QDir().mkpath(home->path() + "/y");
        QFile v(home->path() + "/y/VERSION");
        QVERIFY(v.open(QIODevice::WriteOnly));
        v.write("0.9\n");
        v.close();
        tool.add("v1.1.0", {{"tool-1.1.0-linux-arm64.tar.gz", lib("tool-1.1.0")}});

        QSignalSpy perApp(&core, &ICore::appFinished);
        QSignalSpy progress(&core, &ICore::jobProgress);
        QSignalSpy asks(&core, &ICore::needsConfirm);
        connect(&core, &ICore::needsConfirm, this, [&](JobId j, ConfirmKind, const QVariantMap&) { core.confirm(j, "no"); });
        // Unknown app: fails at once on the worker, still nothing before the call returns.
        const JobId bad = core.install("nope");
        bool early = false;
        for (const auto& f : finished) early |= f[0].value<JobId>() == bad;
        QVERIFY(!early);
        QVERIFY(!finish(core, bad, finished).first);

        QVERIFY(finish(core, core.checkAll(), finished).first);
        QCOMPARE(perApp.count(), 2);   // checkAll: one per app
        QVERIFY(core.state("inst").updateAvailable);
        perApp.clear();
        progress.clear();
        const JobId job = core.updateAll();
        QVERIFY(progress.isEmpty() && perApp.isEmpty());   // queued: nothing during the call
        const auto r = finish(core, job, finished);
        QVERIFY2(r.first, qPrintable(r.second));
        QVERIFY2(r.second.contains("1 updated") && r.second.contains("1 skipped"), qPrintable(r.second));
        QCOMPARE(perApp.count(), 2);
        QHash<QString, QPair<bool, QString>> res;
        for (const auto& p : perApp) res.insert(p[1].toString(), {p[2].toBool(), p[3].toString()});
        QVERIFY(res["tool"].first);
        QVERIFY(!res["tool"].second.startsWith("skipped: "));
        QVERIFY(res["inst"].first);
        QVERIFY2(res["inst"].second.startsWith("skipped: "), qPrintable(res["inst"].second));
        QVERIFY(core.state("inst").lastError.isEmpty());
        QCOMPARE(asks.count(), 1);
        QCOMPARE(asks[0][2].toMap()["appId"].toString(), QString("inst"));
        // tool's own progress reaches 100; the check phase has no appId and stays within 0-10.
        int toolMax = 0;
        for (const auto& p : progress) {
            if (p[0].value<JobId>() != job) continue;
            if (p[1].toString() == "tool") toolMax = qMax(toolMax, p[3].toInt());
            if (p[2].toString() == "Checking for updates") { QVERIFY(p[1].toString().isEmpty()); QVERIFY(p[3].toInt() <= 10); }
        }
        QCOMPARE(toolMax, 100);
        QCOMPARE(core.state("tool").installedVersion, QString("1.1.0"));
    }

    void checksAreSingleFlight() {
        Repo repo{*srv, "o/a", {}};
        repo.add("v1", {{"a-linux-arm64.tar.gz", "x"}});
        Core core;
        QSignalSpy finished(&core, &ICore::jobFinished);
        AppConfig c;
        c.id = "a";
        c.url = "https://github.com/o/a";
        core.addApp(c);
        finish(core, core.runningJobs().first(), finished);
        const JobId one = core.checkAll();
        QCOMPARE(core.checkAll(), one);
        QCOMPARE(core.check("a"), one);
        QVERIFY(finish(core, one, finished).first);
        const JobId two = core.checkAll();
        QVERIFY(two != one);
        QVERIFY(finish(core, two, finished).first);
    }

    void settingsPersistInOrder() {
        {
            Core core;
            Settings s = core.settings();
            s.textScale = 1.5;
            core.setSettings(s);
            core.setGithubToken("tok");
            QVERIFY(core.settings().hasGithubToken);
            QCOMPARE(core.settings().textScale, 1.5);
            core.waitForIdle();
        }
        Core again;
        QCOMPARE(again.settings().textScale, 1.5);
        QVERIFY(again.settings().hasGithubToken);
        QVERIFY(!again.exportJson().contains("tok"));
    }

    void cli() {
        Repo repo{*srv, "o/cl", {}};
        repo.add("v1", {{"cl-linux-arm64.tar.gz", lib("cl")}});
        Core core;
        QVERIFY(isCliMode({"--list"}));
        QVERIFY(isCliMode({"--update-all", "--yes"}));
        QCOMPARE(runCli(core, {"--list"}), 0);
        QCOMPARE(runCli(core, {"--bogus"}), 2);
        QCOMPARE(runCli(core, {"--install", "https://github.com/o/cl"}), 0);
        QCOMPARE(core.state("cl").installedVersion, QString("1"));
        QCOMPARE(runCli(core, {"--add", "o/cl"}), 0);   // already there
        QCOMPARE(core.apps().size(), 1);
        repo.add("v2", {{"cl2-linux-arm64.tar.gz", lib("cl")}});
        QCOMPARE(runCli(core, {"--check"}), 0);
        QVERIFY(core.state("cl").updateAvailable);
        QCOMPARE(runCli(core, {"--update-all", "--yes"}), 0);
        QCOMPARE(core.state("cl").installedVersion, QString("2"));
        QCOMPARE(runCli(core, {"--install", "o/nothing-here"}), 1);
        core.waitForIdle();
    }
};

QTEST_GUILESS_MAIN(TestCore)
#include "tst_core.moc"
