// Background updates: the systemd units, the systemctl calls, the Dev copy leaving the normal copy's timer alone,
// game detection, and the --background run.
#include "cli/cli.h"
#include "core/background.h"
#include "core/core.h"
#include "core/install/procs.h"
#include "fakehttp.h"
#include "testutil.h"
#include <QProcess>
#include <QtTest>
using namespace ftp;

class TestBackground : public QObject { Q_OBJECT
    QScopedPointer<TempHome> home;
    QString log;

    QString makeCopy(const QString& name) {
        const QString dir = home->path() + "/" + name + "/app";
        QDir().mkpath(dir);
        QFile f(dir + "/run.sh");
        f.open(QIODevice::WriteOnly);
        f.write("#!/bin/sh\n");
        f.close();
        f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        return dir;
    }
    QString unit(const QString& ext) const { return background::unitDir() + "/frametanium-plus-background." + ext; }
    QString calls() const { QFile f(log); f.open(QIODevice::ReadOnly); return QString::fromUtf8(f.readAll()); }

private slots:
    void init() {
        home.reset(new TempHome);
        log = home->path() + "/systemctl.log";
        const QString fake = home->path() + "/systemctl";
        QFile f(fake);
        f.open(QIODevice::WriteOnly);
        f.write(("#!/bin/sh\necho \"$*\" >> '" + log + "'\n").toUtf8());
        f.close();
        f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("FTPLUS_SYSTEMCTL", fake.toUtf8());
    }
    void cleanup() { qunsetenv("FTPLUS_SYSTEMCTL"); home.reset(); }

    void onAndOff() {
        QVERIFY(background::unitDir().startsWith(home->path()));   // never the real ~/.config
        const QString app = makeCopy("frametanium-plus");
        QCOMPARE(background::apply("install", app), QString());
        QVERIFY(QFile::exists(unit("timer")));
        QFile s(unit("service"));
        QVERIFY(s.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(s.readAll());
        QVERIFY(text.contains("ExecStart=\"" + app + "/run.sh\" --background"));
        QVERIFY(text.contains("RestartForceExitStatus=75"));
        QVERIFY(calls().contains("--user daemon-reload"));
        QVERIFY(calls().contains("--user enable --now frametanium-plus-background.timer"));

        QCOMPARE(background::apply("off", app), QString());
        QVERIFY(!QFile::exists(unit("timer")));
        QVERIFY(!QFile::exists(unit("service")));
        QVERIFY(calls().contains("--user disable --now frametanium-plus-background.timer"));
    }

    void onlyInstalledCopies() {
        QVERIFY(!background::apply("check", home->path() + "/build").isEmpty());
        QVERIFY(!QFile::exists(unit("timer")));
    }

    void removingADevCopyKeepsTheOther() {
        const QString main = makeCopy("frametanium-plus"), dev = makeCopy("frametanium-plus-dev");
        QCOMPARE(background::apply("check", main), QString());
        QCOMPARE(background::removeIfOurs(dev), QString());
        QVERIFY(QFile::exists(unit("timer")));
        QCOMPARE(background::removeIfOurs(main), QString());
        QVERIFY(!QFile::exists(unit("timer")));
    }

    void gameDetection() {
        auto start = [](const QStringList& a) { auto* p = new QProcess; p->start("sh", a); p->waitForStarted(); return p; };
        // Frametanium Plus itself, started from its Steam entry, is not a game.
        QScopedPointer<QProcess> self(start({"-c", "sleep 30; :", "SteamLaunch", "AppId=4242", "/x/frametanium-plus/app/run.sh"}));
        QTest::qWait(100);
        QVERIFY(procs::steamGameRunning().value_or(QString()) != "AppId=4242");
        QScopedPointer<QProcess> game(start({"-c", "sleep 30; :", "SteamLaunch", "AppId=4343", "/games/x"}));
        QTest::qWait(100);
        const auto found = procs::steamGameRunning();
        QVERIFY(found);
        QVERIFY(*found != "AppId=4242");
        for (QProcess* p : {self.data(), game.data()}) { p->kill(); p->waitForFinished(); }
    }

    void backgroundRun() {
        FakeHttp srv;
        srv.route("/rate_limit", "{}");
        qputenv("FTPLUS_GITHUB_API", srv.base().toUtf8());
        Core core;
        QCOMPARE(runCli(core, {"--background"}), 0);   // off: nothing to do
        Settings s = core.settings();
        s.background = "check";
        core.setSettings(s);
        QScopedPointer<QProcess> game(new QProcess);
        game->start("sh", {"-c", "sleep 30; :", "SteamLaunch", "AppId=4343"});
        QVERIFY(game->waitForStarted());
        QTest::qWait(100);
        QCOMPARE(runCli(core, {"--background"}), background::kTryLater);   // a game runs: later
        game->kill();
        game->waitForFinished();
        if (procs::steamGameRunning()) QSKIP("a real Steam game is running on this machine");
        QCOMPARE(runCli(core, {"--background"}), 0);
        QVERIFY(!srv.seen.isEmpty());
        QCOMPARE(srv.seen.first().path, QByteArray("/rate_limit"));
    }
};

QTEST_GUILESS_MAIN(TestBackground)
#include "tst_background.moc"
