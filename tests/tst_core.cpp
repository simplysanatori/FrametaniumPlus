// The real Core: jobs on worker threads, signals on the GUI thread, confirms, single-flight checks; the CLI.
#include "cli/cli.h"
#include "core/core.h"
#include "fakehttp.h"
#include "testutil.h"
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
