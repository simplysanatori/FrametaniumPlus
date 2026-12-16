// End to end on the engine: a fake GitHub serving releases built here, installs into a temp home.
#include "core/engine.h"
#include "core/install/extract.h"
#include "core/install/kinds.h"
#include "core/install/procs.h"
#include "core/picker.h"
#include "fakehttp.h"
#include "testutil.h"
#include <QtTest>
#include <sys/stat.h>
using namespace ftp;

// Releases of one repo on the fake server, newest first.
struct FakeRepo {
    FakeHttp& srv;
    QString slug;
    QJsonArray releases;
    FakeRepo(FakeHttp& s, QString sl) : srv(s), slug(std::move(sl)) { publish(); }
    void add(const QString& tag, const QList<FakeAsset>& assets, bool pre = false) {
        releases.prepend(releaseJson(srv.base(), tag, assets, pre));
        for (const auto& a : assets) srv.route(("/dl/" + tag + "/" + a.name).toUtf8(), a.data);
        publish();
    }
    void publish() {
        // A new ETag per change, like GitHub.
        const QByteArray body = QJsonDocument(releases).toJson();
        srv.route(("/repos/" + slug + "/releases?per_page=20").toUtf8(), body, "\"" + QByteArray::number(qHash(body)) + "\"");
    }
};

static QByteArray tarGz(const QList<Member>& m) {
    QTemporaryDir d;
    const QString f = d.path() + "/a.tar.gz";
    makeArchive(f, m);
    return readBytes(f);
}

struct Asks {
    QList<ConfirmKind> kinds;
    QList<QVariantMap> details;
    std::function<QString(ConfirmKind, const QVariantMap&)> answer = [](ConfirmKind, const QVariantMap&) { return QString("no"); };
    JobContext ctx() {
        JobContext c;
        c.confirm = [this](ConfirmKind k, const QVariantMap& d) { kinds << k; details << d; return answer(k, d); };
        c.progress = [this](const QString&, const QString&, int pc) { percents << pc; };
        return c;
    }
    QList<int> percents;
};

class TestInstall : public QObject { Q_OBJECT
    QScopedPointer<TempHome> home;
    QScopedPointer<FakeHttp> srv;
    QScopedPointer<Engine> eng;

    AppConfig addApp(const QString& id, const QString& slug, InstallKind kind = InstallKind::Auto) {
        AppConfig c;
        c.id = id;
        c.name = id;
        c.url = "https://github.com/" + slug;
        c.options.kind = kind;
        c.options.addToSteam = false;
        eng->store().putApp(c);
        return c;
    }
    QString H(const QString& rel) const { return home->path() + "/" + rel; }

private slots:
    void init() {
        home.reset(new TempHome);
        srv.reset(new FakeHttp);
        qputenv("FTPLUS_GITHUB_API", srv->base().toUtf8());
        eng.reset(new Engine(Paths::fromEnvironment()));
    }
    void cleanup() { eng.reset(); srv.reset(); home.reset(); }

    // ---- extraction ----
    void extractRefusesEscapes_data() {
        QTest::addColumn<QList<Member>>("members");
        QTest::newRow("dotdot") << QList<Member>{{"../evil", "x"}};
        QTest::newRow("absolute") << QList<Member>{{"/tmp/ftplus-evil", "x"}};
        QTest::newRow("link-out") << QList<Member>{{"a/l", {}, false, false, "../../etc"}};
        QTest::newRow("link-abs") << QList<Member>{{"l", {}, false, false, "/etc/passwd"}};
        QTest::newRow("F5-chain") << QList<Member>{{"a/b/up", {}, false, false, ".."}, {"a/b/up/../../x", "x"}};
        QTest::newRow("link-through-link") << QList<Member>{{"d/up", {}, false, false, ".."}, {"d/x", {}, false, false, "up/.."}};
        QTest::newRow("write-through-link") << QList<Member>{{"l", {}, false, false, "."}, {"l/f", "x"}};
        QTest::newRow("hardlink-out") << QList<Member>{{"h", {}, false, false, {}, "../../etc/passwd"}};
    }
    void extractRefusesEscapes() {
        QFETCH(QList<Member>, members);
        QTemporaryDir d;
        const QString a = d.path() + "/x.tar.gz";
        QVERIFY(makeArchive(a, members));
        QString err;
        QVERIFY(!archive::extract(a, d.path() + "/out/inner", &err));
        QVERIFY(!err.isEmpty());
        QVERIFY(!QFile::exists(d.path() + "/evil"));
        QVERIFY(!QFile::exists(d.path() + "/out/x"));
        QVERIFY(!QFile::exists("/tmp/ftplus-evil"));
    }
    void extractNormalAndUnderSymlinkedParent() {
        QTemporaryDir d;
        QDir().mkpath(d.path() + "/real");
        QVERIFY(QFile::link(d.path() + "/real", d.path() + "/linked"));
        const QString z = d.path() + "/z.zip";
        QVERIFY(makeArchive(z, {{"app/run.sh", "#!/bin/sh\n", true}}));
        QString zerr;
        QVERIFY2(archive::extract(z, d.path() + "/zip", &zerr), qPrintable(zerr));
        QVERIFY(QFileInfo(d.path() + "/zip/app/run.sh").isExecutable());
        const QString a = d.path() + "/x.tar.gz";
        QVERIFY(makeArchive(a, {{"top/", {}, false, true}, {"top/bin/tool", fakeAarch64Elf(), true}, {"top/lib/libx.so.1", "lib"},
                                {"top/lib/libx.so", {}, false, false, "libx.so.1"}, {"top/hard", {}, false, false, {}, "top/lib/libx.so.1"}}));
        QString err;
        QVERIFY2(archive::extract(a, d.path() + "/linked/out", &err), qPrintable(err));
        const QString root = archive::contentRoot(d.path() + "/linked/out");
        QCOMPARE(QFileInfo(root).fileName(), QString("top"));
        QVERIFY(QFileInfo(root + "/bin/tool").isExecutable());
        QCOMPARE(readBytes(root + "/lib/libx.so"), QByteArray("lib"));
        QCOMPARE(readBytes(root + "/hard"), QByteArray("lib"));
        QCOMPARE(install::findPrograms(root), QStringList{"bin/tool"});
    }

    // ---- library app: install, update with user files, rollback ----
    void libraryApp() {
        FakeRepo repo(*srv, "o/tool");
        repo.add("v1.0.0", {{"tool-1.0.0-linux-arm64.tar.gz", tarGz({{"tool-1.0.0/bin/tool", fakeAarch64Elf(), true},
                                                                       {"tool-1.0.0/data.txt", "one"}})}});
        addApp("tool", "o/tool");
        Asks asks;
        Outcome o = eng->install("tool", {}, asks.ctx());
        QVERIFY2(o.ok, qPrintable(o.message));
        QVERIFY(asks.kinds.isEmpty());
        QVERIFY(asks.percents.contains(100));
        QVERIFY(std::is_sorted(asks.percents.begin(), asks.percents.end()));
        AppState st = eng->store().state("tool");
        QCOMPARE(st.installedVersion, QString("1.0.0"));
        QCOMPARE(st.kind, InstallKind::LibraryApp);
        QVERIFY(st.verified);
        QCOMPARE(QFileInfo(H("Applications/tool/current")).symLinkTarget(), H("Applications/tool/1.0.0"));
        const QByteArray run = readBytes(H("Applications/tool/run.sh"));
        QVERIFY(run.contains("cd \"$D\"/'bin'"));
        QVERIFY(run.contains("exec ./'tool'"));
        QVERIFY(QFileInfo(H("Applications/tool/run.sh")).isExecutable());
        QCOMPARE(eng->store().app("tool")->options.program, QString("bin/tool"));
        // The user puts a save in the install folder.
        writeText(H("Applications/tool/current/saves/game.sav"), "mine");

        repo.add("v1.1.0", {{"tool-1.1.0-linux-arm64.tar.gz", tarGz({{"tool-1.1.0/bin/tool", fakeAarch64Elf(), true},
                                                                       {"tool-1.1.0/data.txt", "two"}})}});
        QVERIFY(eng->check("tool", {}).ok);
        st = eng->store().state("tool");
        QVERIFY(st.updateAvailable);
        QCOMPARE(eng->updatable(), QStringList{"tool"});
        o = eng->install("tool", {}, asks.ctx());
        QVERIFY2(o.ok, qPrintable(o.message));
        st = eng->store().state("tool");
        QCOMPARE(st.installedVersion, QString("1.1.0"));
        QCOMPARE(st.previousVersion, QString("1.0.0"));
        QVERIFY(!st.updateAvailable);
        QCOMPARE(readBytes(H("Applications/tool/current/data.txt")), QByteArray("two"));
        QCOMPARE(readBytes(H("Applications/tool/current/saves/game.sav")), QByteArray("mine"));
        QVERIFY(QFileInfo(H("Applications/tool/1.0.0")).isDir());

        o = eng->rollback("tool", asks.ctx());
        QVERIFY2(o.ok, qPrintable(o.message));
        QCOMPARE(eng->store().state("tool").installedVersion, QString("1.0.0"));
        QCOMPARE(readBytes(H("Applications/tool/current/data.txt")), QByteArray("one"));
        // A fresh check sees the symlink: 1.0.0 with an update.
        QVERIFY(eng->check("tool", {}).ok);
        QVERIFY(eng->store().state("tool").updateAvailable);

        // Reinstall the same version keeps the save.
        writeText(H("Applications/tool/current/saves/two.sav"), "again");
        o = eng->install("tool", "v1.0.0", asks.ctx());
        QVERIFY2(o.ok, qPrintable(o.message));
        QCOMPARE(readBytes(H("Applications/tool/current/saves/two.sav")), QByteArray("again"));
        QCOMPARE(QFileInfo(H("Applications/tool/current")).symLinkTarget(), H("Applications/tool/1.0.0"));
        QVERIFY(!QFileInfo::exists(H("Applications/tool/1.0.0.reinstall")));
        // Reinstalling the current one keeps the version to roll back to.
        QCOMPARE(eng->store().state("tool").previousVersion, QString("1.1.0"));
        QVERIFY(QFileInfo(H("Applications/tool/1.1.0")).isDir());
    }

    void libraryAppPicksProgram() {
        FakeRepo repo(*srv, "o/two");
        repo.add("v2", {{"two-linux-arm64.tar.gz", tarGz({{"bin/a", fakeAarch64Elf(), true}, {"bin/b", fakeAarch64Elf(), true}})}});
        addApp("two", "o/two");
        Asks asks;
        asks.answer = [](ConfirmKind k, const QVariantMap& d) { return k == ConfirmKind::PickProgram ? d["choices"].toStringList().last() : QString("no"); };
        const Outcome o = eng->install("two", {}, asks.ctx());
        QVERIFY2(o.ok, qPrintable(o.message));
        QCOMPARE(asks.kinds, QList<ConfirmKind>{ConfirmKind::PickProgram});
        QCOMPARE(eng->store().app("two")->options.program, QString("bin/b"));
    }

    // Picked by hand from the download sheet: an x86-64 tarball (FEX runs it) installs as a library app;
    // a Windows zip forced to Library app says to install it as Windows.
    void pickedX86AndWindowsBuilds() {
        QByteArray x86 = fakeAarch64Elf();
        x86[18] = char(62);   // EM_X86_64
        FakeRepo repo(*srv, "o/pc");
        repo.add("v3.1", {{"pc-3.1-linux-x86_64.tar.gz", tarGz({{"pc/pc", x86, true}, {"pc/lib/libpc.so", x86, true}})},
                          {"pc-3.1-windows.zip", tarGz({{"pc/pc.exe", "MZ", false}})}});
        AppConfig c = addApp("pc", "o/pc");
        c.options.assetRegex = picker::filterFor("pc-3.1-linux-x86_64.tar.gz", "v3.1");
        eng->store().putApp(c);
        Asks asks;
        Outcome o = eng->install("pc", {}, asks.ctx());
        QVERIFY2(o.ok, qPrintable(o.message));
        QCOMPARE(eng->store().app("pc")->options.program, QString("pc"));
        QCOMPARE(eng->store().state("pc").kind, InstallKind::LibraryApp);

        c.options.assetRegex = picker::filterFor("pc-3.1-windows.zip", "v3.1");
        c.options.kind = InstallKind::LibraryApp;
        c.options.program.clear();
        eng->store().putApp(c);
        o = eng->install("pc", "v3.1", asks.ctx());
        QVERIFY(!o.ok);
        QVERIFY2(o.message.contains("Windows (Proton)"), qPrintable(o.message));
    }

    // An APK: one file in the app's folder, swapped with .old like an AppImage, next to Lepton's flatscreen file
    // and the launch wrapper. Never picked on its own; the pick sheet sets the filter and the kind.
    void androidApk() {
        FakeRepo repo(*srv, "o/droid");
        repo.add("v1.0", {{"droid-1.0.apk", "apk-one"}});
        AppConfig c = addApp("droid", "o/droid");
        QVERIFY(!eng->install("droid", {}, JobContext{}).ok);   // no Frame download
        c.options.assetRegex = picker::filterFor("droid-1.0.apk", "v1.0");
        eng->store().putApp(c);   // Auto: the .apk makes it an Android app
        Outcome o = eng->install("droid", {}, JobContext{});
        QVERIFY2(o.ok, qPrintable(o.message));
        QVERIFY2(o.message.contains("install Lepton"), qPrintable(o.message));
        const QString apk = H("Applications/droid/droid.apk");
        QCOMPARE(readBytes(apk), QByteArray("apk-one"));
        QVERIFY(QFileInfo::exists(H("Applications/droid/lepton-show-flatscreen")));
        QVERIFY(QFileInfo(H("Applications/droid/lepton-launch.sh")).isExecutable());
        QVERIFY(readBytes(H("Applications/droid/lepton-launch.sh")).contains("exec \"$@\""));
        AppState st = eng->store().state("droid");
        QCOMPARE(st.kind, InstallKind::Android);
        QCOMPARE(st.installPath, apk);

        // With Lepton there: no warning. The update keeps the old APK for rollback.
        writeText(H(".local/share/Steam/steamapps/common/Lepton/lepton"), "#!/bin/sh\n");
        QFile::setPermissions(H(".local/share/Steam/steamapps/common/Lepton/lepton"), QFile::ReadOwner | QFile::ExeOwner);
        repo.add("v1.1", {{"droid-1.1.apk", "apk-two"}});
        o = eng->install("droid", {}, JobContext{});
        QVERIFY2(o.ok && !o.message.contains("Lepton"), qPrintable(o.message));
        QCOMPARE(readBytes(apk), QByteArray("apk-two"));
        QCOMPARE(readBytes(apk + ".old"), QByteArray("apk-one"));
        // A check reads the installed version back from the file.
        QVERIFY(eng->check("droid", {}).ok);
        QCOMPARE(eng->store().state("droid").installedVersion, QString("1.1"));
        QCOMPARE(eng->store().state("droid").kind, InstallKind::Android);
        QVERIFY(eng->rollback("droid", JobContext{}).ok);
        QCOMPARE(readBytes(apk), QByteArray("apk-one"));
        QCOMPARE(eng->store().state("droid").installedVersion, QString("1.0"));

        const UninstallPlan plan = eng->uninstallPlan("droid");
        QCOMPARE(plan.files, QStringList{H("Applications/droid")});
        QVERIFY(eng->remove("droid", true, JobContext{}).ok);
        QVERIFY(!QFileInfo::exists(H("Applications/droid")));
    }

    // Windows: a zip unpacks like a library app (no run.sh; Steam starts the .exe through current), a bare .exe is
    // placed like a program file, and setups are refused before the download.
    void windowsBuilds() {
        FakeRepo repo(*srv, "o/game");
        const QByteArray zip1 = tarGz({{"Game/Game.exe", "MZ1"}, {"Game/UnityCrashHandler64.exe", "MZ"},
                                       {"Game/unins000.exe", "MZ"}, {"Game/Game_Data/level", "1"}});
        repo.add("v1", {{"Game-1-windows.zip", zip1}, {"Game-1-arm64.apk", "apk"}});
        AppConfig c = addApp("game", "o/game");
        c.options.assetRegex = picker::filterFor("Game-1-windows.zip", "v1");
        eng->store().putApp(c);
        Asks asks;
        Outcome o = eng->install("game", {}, asks.ctx());
        QVERIFY2(o.ok, qPrintable(o.message));
        QVERIFY(asks.kinds.isEmpty());
        AppState st = eng->store().state("game");
        QCOMPARE(st.kind, InstallKind::Windows);
        QCOMPARE(st.installPath, H("Applications/game"));
        QCOMPARE(eng->store().app("game")->options.program, QString("Game.exe"));
        QCOMPARE(QFileInfo(H("Applications/game/current")).symLinkTarget(), H("Applications/game/1"));
        QCOMPARE(readBytes(H("Applications/game/current/Game.exe")), QByteArray("MZ1"));
        QVERIFY(!QFileInfo::exists(H("Applications/game/run.sh")));
        // An update keeps the save the game wrote next to itself; rollback switches current back.
        writeText(H("Applications/game/current/save.dat"), "mine");
        repo.add("v2", {{"Game-2-windows.zip", tarGz({{"Game/Game.exe", "MZ2"}})}});
        QVERIFY(eng->install("game", {}, asks.ctx()).ok);
        QCOMPARE(readBytes(H("Applications/game/current/save.dat")), QByteArray("mine"));
        QVERIFY(eng->check("game", {}).ok);
        QCOMPARE(eng->store().state("game").installedVersion, QString("2"));
        QVERIFY(eng->rollback("game", asks.ctx()).ok);
        QCOMPARE(readBytes(H("Applications/game/current/Game.exe")), QByteArray("MZ1"));
        QCOMPARE(eng->uninstallPlan("game").files, QStringList{H("Applications/game")});

        // Two programs at the top: asked, as with Linux programs.
        FakeRepo two(*srv, "o/two");
        two.add("v1", {{"two-win64.zip", tarGz({{"a.exe", "MZ"}, {"b.exe", "MZ"}, {"sub/c.exe", "MZ"}})}});
        c = addApp("two", "o/two", InstallKind::Windows);
        c.options.assetRegex = "win64";
        eng->store().putApp(c);
        asks.answer = [](ConfirmKind k, const QVariantMap& d) { return k == ConfirmKind::PickProgram ? d["choices"].toStringList().last() : QString("no"); };
        QVERIFY(eng->install("two", {}, asks.ctx()).ok);
        QCOMPARE(asks.details.last()["choices"].toStringList(), (QStringList{"a.exe", "b.exe"}));
        QCOMPARE(eng->store().app("two")->options.program, QString("b.exe"));

        // A bare .exe: <id>.exe in the app's folder, the old one kept.
        FakeRepo bare(*srv, "o/bare");
        bare.add("v1", {{"Bare-1.exe", "MZ-one"}, {"Bare-Setup-1.exe", "setup"}});
        c = addApp("bare", "o/bare");
        c.options.assetRegex = "^Bare-\\d.*\\.exe$";
        eng->store().putApp(c);
        QVERIFY(eng->install("bare", {}, JobContext{}).ok);
        QCOMPARE(eng->store().state("bare").kind, InstallKind::Windows);
        QCOMPARE(readBytes(H("Applications/bare/bare.exe")), QByteArray("MZ-one"));
        bare.add("v2", {{"Bare-2.exe", "MZ-two"}});
        QVERIFY(eng->install("bare", {}, JobContext{}).ok);
        QCOMPARE(readBytes(H("Applications/bare/bare.exe.old")), QByteArray("MZ-one"));
        QVERIFY(eng->rollback("bare", JobContext{}).ok);
        QCOMPARE(readBytes(H("Applications/bare/bare.exe")), QByteArray("MZ-one"));

        // Installers: refused, nothing downloaded or changed.
        c.options.assetRegex = "Setup";
        eng->store().putApp(c);
        o = eng->install("bare", "v1", JobContext{});
        QVERIFY(!o.ok);
        QVERIFY2(o.message.contains("Windows installer"), qPrintable(o.message));
        QCOMPARE(readBytes(H("Applications/bare/bare.exe")), QByteArray("MZ-one"));
    }

    // What Frametanium installed stays installed, and up to date, after our first check.
    void frametaniumVersionsSurviveACheck() {
        writeText(H(".local/share/frametanium/service/catalog.json"), fixture("frametanium/service-catalog.json"));
        writeText(H(".config/frametanium/catalog.json"), fixture("frametanium/catalog.json"));
        writeText(H(".config/frametanium/installed.json"), fixture("frametanium/installed.json"));
        for (const QString& d : {".local/share/frametanium/apps/kartframe", ".local/share/frametanium/apps/toolx",
                                 "devkit-game/Ocarina_of_Time_SoH"})
            QVERIFY(QDir().mkpath(H(d)));
        QCOMPARE(eng->importFromManager("frametanium").added, 8);
        FakeRepo soh(*srv, "Cogential/Shipwright-frame");
        soh.add("v9.1.2", {{"soh-steam-frame-arm64.zip", "zip"}, {"soh-steam-frame-3d-arm64.zip", "zip"}}, true);
        FakeRepo tool(*srv, "someone/toolx");
        tool.add("v0.3.0", {{"toolx-0.3.0-aarch64.tar.gz", "tgz"}});
        FakeRepo kart(*srv, "simplysanatori/KartFrame");
        kart.add("v1.0.1", {{"kartframe-1.0.1-linux-arm64.tar.gz", "tgz"}});
        for (const char* id : {"soh", "toolx", "kartframe"}) {
            QVERIFY2(eng->check(id, {}).ok, id);
            const AppState st = eng->store().state(id);
            QVERIFY2(!st.installedVersion.isEmpty(), id);
            QVERIFY2(!st.updateAvailable, id);
        }
        QCOMPARE(eng->store().state("soh").installedVersion, QString("9.1.2"));
        QCOMPARE(eng->store().state("toolx").installedVersion, QString("0.3.0"));
    }

    void runShQuoting() {
        QVERIFY(!install::validProgram("../x"));
        QVERIFY(!install::validProgram("a/../../x"));
        QVERIFY(!install::validProgram("/bin/sh"));
        QVERIFY(!install::validProgram("a\nb"));
        const QByteArray s = install::launcherScript("odd dir/it's $(x)");
        QVERIFY(s.contains("cd \"$D\"/'odd dir'"));
        QVERIFY(s.contains("exec ./'it'\\''s $(x)'"));
    }

    // ---- its installer ----
    void installerApp() {
        // Writes VERSION into $HOME and records what it saw.
        const QByteArray script =
            "#!/bin/bash\nset -e\nmkdir -p \"$HOME/Games/inst/app\"\n"
            "cp \"$FRAME_UPDATES_SRC/VERSION\" \"$HOME/Games/inst/app/VERSION\"\n"
            "{ echo \"plus=$FRAMETANIUM_PLUS\"; echo \"src=$FRAME_UPDATES_SRC\"; echo \"preload=${LD_PRELOAD:-none}\";"
            " echo \"rt=${STEAM_RUNTIME:-none}\"; echo \"args=$*\"; if read -t 1 x; then echo stdin=open; else echo stdin=closed; fi; } > \"$HOME/Games/inst/seen\"\n"
            "echo installer-output\n";
        FakeRepo repo(*srv, "o/inst");
        repo.add("v1.2.0", {{"inst-1.2.0-linux-arm64.tar.gz", tarGz({{"inst/install.sh", script, true}, {"inst/VERSION", "inst 1.2.0-7-gabcdef12\n"}})}});
        AppConfig c = addApp("inst", "o/inst");
        c.options.versionFile = "~/Games/inst/app/VERSION";
        c.options.installerArgs = {"--yes", "two words"};
        eng->store().putApp(c);
        qputenv("LD_PRELOAD", "");
        qputenv("STEAM_RUNTIME", "1");

        Asks asks;   // says no: skipped, not an error
        Outcome o = eng->install("inst", {}, asks.ctx());
        QVERIFY(!o.ok);
        QVERIFY(o.skipped);
        QVERIFY(o.reportOk());
        QVERIFY(o.reportMessage().startsWith("skipped: "));
        QVERIFY(eng->store().state("inst").lastError.isEmpty());
        QCOMPARE(asks.kinds, QList<ConfirmKind>{ConfirmKind::TrustInstaller});
        QCOMPARE(asks.details[0]["appId"].toString(), QString("inst"));
        QCOMPARE(asks.details[0]["repo"].toString(), QString("o/inst"));
        QCOMPARE(asks.details[0]["scriptPath"].toString(), QString("install.sh"));
        QVERIFY(asks.details[0]["firstLines"].toString().startsWith("#!/bin/bash"));
        QVERIFY(!QFile::exists(H("Games/inst/app/VERSION")));

        asks.answer = [](ConfirmKind, const QVariantMap&) { return QString("yes"); };
        o = eng->install("inst", {}, asks.ctx());
        qunsetenv("STEAM_RUNTIME");
        qunsetenv("LD_PRELOAD");
        QVERIFY2(o.ok, qPrintable(o.message));
        QVERIFY(eng->store().isTrusted("o/inst"));
        const AppState st = eng->store().state("inst");
        QCOMPARE(st.kind, InstallKind::Installer);
        QCOMPARE(st.installedVersion, QString("1.2.0-7-gabcdef12"));   // read back from its VERSION file
        QVERIFY(st.devBuild);
        const QByteArray seen = readBytes(H("Games/inst/seen"));
        QVERIFY2(seen.contains("plus=1"), seen.constData());
        QVERIFY(seen.contains("preload=none"));
        QVERIFY(seen.contains("rt=none"));
        QVERIFY(seen.contains("stdin=closed"));
        QVERIFY(seen.contains("args=--yes two words"));
        QVERIFY(seen.contains("src=" + eng->paths().workDir().toUtf8()));
        QVERIFY(readBytes(eng->logFile("inst")).contains("installer-output"));
        // Trusted now: no question the second time. Dev build: never in Update All.
        const int asked = asks.kinds.size();
        o = eng->install("inst", {}, asks.ctx());
        QVERIFY(o.ok);
        QCOMPARE(asks.kinds.size(), asked);
        QVERIFY(eng->check("inst", {}).ok);
        QVERIFY(eng->updatable().isEmpty());
        // Work folders are cleaned up.
        QVERIFY(QDir(eng->paths().workDir()).entryList(QDir::NoDotAndDotDot | QDir::AllEntries).isEmpty());
    }

    void installerTimeoutKillsGroup() {
        FakeRepo repo(*srv, "o/slow");
        repo.add("v1", {{"slow-linux-arm64.tar.gz", tarGz({{"install.sh", "sleep 30 &\necho $! > \"$HOME/child\"\nsleep 30\n", true}})}});
        addApp("slow", "o/slow");
        eng->store().setTrusted("o/slow", true);
        eng->installerTimeoutMs = 700;
        QElapsedTimer t;
        t.start();
        const Outcome o = eng->install("slow", {}, JobContext{});
        QVERIFY(!o.ok);
        QVERIFY2(o.message.contains("too long"), qPrintable(o.message));
        QVERIFY(t.elapsed() < 10000);
        const int child = readBytes(H("child")).trimmed().toInt();
        QVERIFY(child > 0);
        QTRY_VERIFY_WITH_TIMEOUT(!QFileInfo::exists(QString("/proc/%1/cmdline").arg(child)) ||
                                     readBytes(QString("/proc/%1/stat").arg(child)).contains(" Z "), 3000);
        QVERIFY(!eng->store().state("slow").lastError.isEmpty());
        QVERIFY(eng->store().state("slow").installedVersion.isEmpty());
    }

    // ---- AppImage ----
    void appImageSwapAndRollback() {
        FakeRepo repo(*srv, "o/thing");
        repo.add("v1", {{"Thing-1-aarch64.AppImage", "image-one"}, {"Thing-1-x86_64.AppImage", "x86"}});
        addApp("thing", "o/thing");
        QVERIFY(eng->install("thing", {}, JobContext{}).ok);
        const QString p = H("Applications/thing/thing.AppImage");
        QCOMPARE(readBytes(p), QByteArray("image-one"));
        QVERIFY(QFileInfo(p).isExecutable());
        QCOMPARE(eng->store().state("thing").kind, InstallKind::AppImage);
        repo.add("v2", {{"Thing-2-aarch64.AppImage", "image-two"}});
        QVERIFY(eng->install("thing", {}, JobContext{}).ok);
        QCOMPARE(readBytes(p), QByteArray("image-two"));
        QCOMPARE(readBytes(p + ".old"), QByteArray("image-one"));
        QVERIFY(eng->rollback("thing", JobContext{}).ok);
        QCOMPARE(readBytes(p), QByteArray("image-one"));
        QCOMPARE(eng->store().state("thing").installedVersion, QString("1"));
        QCOMPARE(eng->store().state("thing").previousVersion, QString("2"));
    }

    void adoptsExistingAppImageBySha256() {
        FakeRepo repo(*srv, "o/bs");
        repo.add("v1.0", {{"BS-1.0-arm64.AppImage", "old-image"}});
        repo.add("v1.1", {{"BS-1.1-arm64.AppImage", "new-image"}});
        writeText(H("Applications/BS.AppImage"), "old-image", true);
        AppConfig c = addApp("bs", "o/bs", InstallKind::AppImage);
        c.options.appImagePath = "~/Applications/BS.AppImage";
        eng->store().putApp(c);
        QVERIFY(eng->check("bs", {}).ok);
        AppState st = eng->store().state("bs");
        QCOMPARE(st.installedVersion, QString("1.0"));
        QVERIFY(st.updateAvailable);
        QVERIFY(eng->install("bs", {}, JobContext{}).ok);
        QCOMPARE(readBytes(H("Applications/BS.AppImage")), QByteArray("new-image"));   // existing path kept
        QVERIFY(eng->check("bs", {}).ok);
        QCOMPARE(eng->store().state("bs").installedVersion, QString("1.1"));
    }

    // ---- verification ----
    void digestMismatchStops() {
        FakeRepo repo(*srv, "o/bad");
        repo.add("v1", {{"bad-linux-arm64.tar.gz", tarGz({{"bin/x", fakeAarch64Elf(), true}}), true, QString(64, 'a')}});
        addApp("bad", "o/bad");
        const Outcome o = eng->install("bad", {}, JobContext{});
        QVERIFY(!o.ok);
        QVERIFY(o.message.contains("checksum"));
        QVERIFY(!QFileInfo::exists(H("Applications/bad")));
        QCOMPARE(eng->store().state("bad").lastError, o.message);
    }
    void noDigestIsNotVerified() {
        FakeRepo repo(*srv, "o/nd");
        repo.add("v1", {{"nd-linux-arm64.tar.gz", tarGz({{"bin/x", fakeAarch64Elf(), true}}), false}});
        addApp("nd", "o/nd");
        const Outcome o = eng->install("nd", {}, JobContext{});
        QVERIFY2(o.ok, qPrintable(o.message));
        QVERIFY(o.message.contains("not verified"));
        QVERIFY(!eng->store().state("nd").verified);
        QVERIFY(readBytes(eng->logFile("nd")).contains("not verified"));
    }

    // ---- running apps ----
    void runningAppBlocksBeforeDownload() {
        FakeRepo repo(*srv, "o/run");
        repo.add("v1", {{"run-linux-arm64.tar.gz", tarGz({{"bin/x", fakeAarch64Elf(), true}})}});
        addApp("run", "o/run");
        QVERIFY(eng->install("run", {}, JobContext{}).ok);
        // A program started from the install folder (a copy of sleep with a long name).
        const QString prog = H("Applications/run/current/bin/a-very-long-process-name");
        QVERIFY(QFile::copy("/usr/bin/sleep", prog));
        QFile::setPermissions(prog, QFileDevice::ReadOwner | QFileDevice::ExeOwner);
        QProcess p;
        p.start(prog, {"30"});
        QVERIFY(p.waitForStarted());
        auto found = procs::find({H("Applications/run")}, {});
        QVERIFY(found);
        QCOMPARE(found->pid, int(p.processId()));
        // By name only (comm is cut to 15 characters).
        QVERIFY(procs::find({}, {"a-very-long-process-name"}));
        QVERIFY(!procs::find({H("Applications/nothing")}, {"no-such-process-name"}));
        // A name as a plain argument or inside shell code is not that program running; a script path or a Wine .exe is.
        {
            const auto run = [](const QStringList& a) { auto* q = new QProcess; q->start("sh", a); q->waitForStarted(); return q; };
            QScopedPointer<QProcess> word(run({"-c", "sleep 30; :", "zzftpapp"}));
            QScopedPointer<QProcess> code(run({"-c", "sleep 30; : /x/zzftpapp", "sh"}));
            QVERIFY(!procs::find({}, {"zzftpapp"}));
            QScopedPointer<QProcess> exe(run({"-c", "sleep 30; :", "Z:\\games\\Tomb Raider\\zzftpapp.exe"}));
            QVERIFY(procs::find({}, {"zzftpapp.exe"}));
            QScopedPointer<QProcess> script(run({"-c", "sleep 30; :", "/x/zzftpapp"}));
            QVERIFY(procs::find({}, {"zzftpapp"}));
            for (QProcess* q : {word.data(), code.data(), exe.data(), script.data()}) { q->kill(); q->waitForFinished(); }
        }

        repo.add("v2", {{"run2-linux-arm64.tar.gz", tarGz({{"bin/x", fakeAarch64Elf(), true}})}});
        const int before = srv->seen.size();
        Asks asks;
        const Outcome o = eng->install("run", {}, asks.ctx());
        QVERIFY(!o.ok);
        QVERIFY2(o.message.contains("is running"), qPrintable(o.message));
        QVERIFY(o.skipped);   // the user said no: skipped, no error marker
        QVERIFY(eng->store().state("run").lastError.isEmpty());
        QCOMPARE(asks.kinds, QList<ConfirmKind>{ConfirmKind::CloseRunningApp});
        QCOMPARE(asks.details[0]["appId"].toString(), QString("run"));
        for (int i = before; i < srv->seen.size(); ++i) QVERIFY(!srv->seen[i].path.startsWith("/dl/"));   // nothing downloaded
        p.kill();
        p.waitForFinished();
        QVERIFY(eng->install("run", {}, JobContext{}).ok);
    }

    void trackOnlyAndRemove() {
        FakeRepo repo(*srv, "o/tr");
        repo.add("v3", {{"tr-windows.zip", "w"}});
        AppConfig c = addApp("tr", "o/tr", InstallKind::TrackOnly);
        c.options.trackOnly = true;
        eng->store().putApp(c);
        QVERIFY(eng->check("tr", {}).ok);
        QCOMPARE(eng->store().state("tr").latestVersion, QString("3"));
        QVERIFY(!eng->install("tr", {}, JobContext{}).ok);
        QVERIFY(eng->remove("tr", false, JobContext{}).ok);
        QVERIFY(!eng->store().app("tr"));
    }

    void removeLibraryApp() {
        FakeRepo repo(*srv, "o/rm");
        repo.add("v1", {{"rm-linux-arm64.tar.gz", tarGz({{"bin/x", fakeAarch64Elf(), true}})}});
        addApp("rm", "o/rm");
        QVERIFY(eng->install("rm", {}, JobContext{}).ok);
        QVERIFY(eng->remove("rm", true, JobContext{}).ok);
        QVERIFY(!QFileInfo::exists(H("Applications/rm")));
        QVERIFY(eng->store().state("rm").installedVersion.isEmpty());
    }

    void failedCheckKeepsLatest() {
        FakeRepo repo(*srv, "o/k");
        repo.add("v1", {{"k-linux-arm64.tar.gz", "x"}});
        addApp("k", "o/k");
        QVERIFY(eng->check("k", {}).ok);
        srv->routes.remove("/repos/o/k/releases?per_page=20");
        QDir(eng->paths().httpCacheDir()).removeRecursively();
        QVERIFY(!eng->check("k", {}).ok);
        const AppState st = eng->store().state("k");
        QCOMPARE(st.latestVersion, QString("1"));
        QVERIFY(!st.lastError.isEmpty());
    }

    void resolveUrl() {
        FakeRepo repo(*srv, "o/res");
        repo.add("v1", {{"Res-1-aarch64.AppImage", "x"}});
        const auto r = eng->resolve("https://github.com/o/res", AppOptions{});
        QVERIFY2(r.ok(), qPrintable(r.error));
        QCOMPARE(r.value->config.id, QString("res"));
        QCOMPARE(r.value->config.options.kind, InstallKind::AppImage);
        QCOMPARE(r.value->latestVersion, QString("1"));
        QCOMPARE(r.value->assetName, QString("Res-1-aarch64.AppImage"));
        QVERIFY(r.value->installable);
        // Nothing for the Frame: not track only (its page offers the files), the latest version still shown.
        FakeRepo none(*srv, "o/winonly");
        none.add("v2.1", {{"w-windows-x64.zip", "x"}});
        const auto t = eng->resolve("o/winonly", AppOptions{});
        QVERIFY2(t.ok(), qPrintable(t.error));
        QVERIFY(!t.value->installable);
        QVERIFY(!t.value->config.options.trackOnly);
        QCOMPARE(t.value->latestVersion, QString("2.1"));
        QVERIFY(t.value->assetName.isEmpty());
        QVERIFY(!eng->resolve("not a link", AppOptions{}).ok());
        QVERIFY(!eng->resolve("o/none", AppOptions{}).ok());
    }

    // ---- 0.2.0: the right thing, every time ----
    void installerNames() {
        const auto found = [this](const QString& dir, const QStringList& files) {
            const QString root = H("layout-" + dir);
            for (const auto& f : files) writeText(root + "/" + f, "#!/bin/sh\n", true);
            const QString s = install::findInstallScript(root);
            return s.isEmpty() ? s : QDir(root).relativeFilePath(s);
        };
        QCOMPARE(found("plain", {"install.sh", "install-other.sh"}), QString("install.sh"));
        QCOMPARE(found("case", {"Install.sh"}), QString("Install.sh"));
        QCOMPARE(found("named", {"install-banjo.sh", "run.sh"}), QString("install-banjo.sh"));
        QCOMPARE(found("two", {"install-a.sh", "install-b.sh"}), QString());
        QCOMPARE(found("sub", {"frame/install.sh"}), QString("frame/install.sh"));
        QCOMPARE(found("none", {"run.sh"}), QString());
    }
    void mainProgramChoice() {
        QCOMPARE(install::mainProgram({"bin/a", "bin/b", "run.sh"}, {"x"}), QString("run.sh"));
        QCOMPARE(install::mainProgram({"bin/helper", "bin/tool"}, {"tool"}), QString("bin/tool"));
        QCOMPARE(install::mainProgram({"bin/a", "bin/b"}, {"x"}), QString());
    }
    void userBus() {
        // Desktop Mode programs can have their own XDG_RUNTIME_DIR, without the user's bus in it.
        const QString usual = H("run/user"), own = H("run/user/app");
        writeText(usual + "/bus", "");
        QDir().mkpath(own);
        QCOMPARE(install::userBusDir(own, usual), usual);
        QCOMPARE(install::userBusDir(usual, usual), usual);
    }
    void zipWithoutExecBits() {
        // Zips made on Windows carry no permissions.
        QTemporaryDir d;
        makeArchive(d.path() + "/a.zip", {{"game/game.arm64", fakeAarch64Elf()}, {"game/data.bin", "x"}});
        FakeRepo repo(*srv, "o/game");
        repo.add("v1", {{"game-aarch64.zip", readBytes(d.path() + "/a.zip")}});
        addApp("game", "o/game");
        const Outcome o = eng->install("game", {}, Asks().ctx());
        QVERIFY2(o.ok, qPrintable(o.message));
        QCOMPARE(eng->store().state("game").installedVersion, QString("1"));
    }
    void truncatedReplyIsNotKept() {
        FakeRepo repo(*srv, "o/cut");
        repo.add("v1", {{"cut-aarch64.AppImage", "x"}});
        const QByteArray path = "/repos/o/cut/releases?per_page=20";
        const FakeRoute good = srv->routes[path];
        FakeRoute bad = good;
        bad.body = good.body.left(good.body.size() / 2);
        srv->routes[path] = bad;
        addApp("cut", "o/cut");
        QVERIFY(!eng->check("cut", {}).ok);
        srv->routes[path] = good;   // same ETag: a kept half reply would come back as "not modified"
        const Outcome o = eng->check("cut", {});
        QVERIFY2(o.ok, qPrintable(o.message));
        QCOMPARE(eng->store().state("cut").latestVersion, QString("1"));
    }
    void onlyPrereleases() {
        FakeRepo repo(*srv, "o/beta");
        repo.add("v0.1", {{"beta-aarch64.AppImage", "x"}}, true);
        const auto r = eng->resolve("o/beta", AppOptions{});
        QVERIFY2(r.ok(), qPrintable(r.error));
        QVERIFY(r.value->installable);
        QVERIFY(r.value->config.options.includePrereleases);
    }
    void rebuiltUnderTheSameTag() {
        FakeRepo repo(*srv, "o/roll");
        const auto lib = [](const QByteArray& extra) { return tarGz({{"roll/bin/roll", fakeAarch64Elf() + extra, true}}); };
        repo.add("latest", {{"roll-aarch64.tar.gz", lib("1")}});
        addApp("roll", "o/roll");
        QVERIFY(eng->install("roll", {}, Asks().ctx()).ok);
        QVERIFY(eng->check("roll", {}).ok);
        QVERIFY(!eng->store().state("roll").updateAvailable);
        repo.releases = {};
        repo.add("latest", {{"roll-aarch64.tar.gz", lib("22")}});
        QVERIFY(eng->check("roll", {}).ok);
        QVERIFY(eng->store().state("roll").updateAvailable);
        QVERIFY(eng->install("roll", {}, Asks().ctx()).ok);
        QVERIFY(eng->check("roll", {}).ok);
        QVERIFY(!eng->store().state("roll").updateAvailable);
    }
    void plusTracksAndUpdatesItself() {
        const QString app = H(".local/share/frametanium-plus/app");
        writeText(app + "/VERSION", "0.2.0\n");
        writeText(H("elsewhere/VERSION"), "0.2.0\n");
        eng->trackSelf(H("elsewhere"));   // a Dev copy or a build folder
        QVERIFY(eng->store().apps().isEmpty());
        eng->trackSelf(app);
        QCOMPARE(eng->store().apps().size(), 1);
        const AppConfig self = eng->store().apps().first();
        QVERIFY(Engine::isSelf(self));
        QCOMPARE(eng->store().state(self.id).installedVersion, QString("0.2.0"));
        eng->trackSelf(app);
        QCOMPARE(eng->store().apps().size(), 1);

        FakeRepo repo(*srv, "simplysanatori/FrametaniumPlus");
        const QByteArray script = "#!/bin/bash\nset -e\ncp \"$(dirname \"$0\")/VERSION\" \"$HOME/.local/share/frametanium-plus/app/VERSION\"\n";
        repo.add("v0.2.1", {{"frametanium-plus-0.2.1-linux-arm64.tar.gz",
                             tarGz({{"frametanium-plus/install.sh", script, true}, {"frametanium-plus/VERSION", "0.2.1\n"}})}});
        addApp("other", "o/other");
        eng->store().updateState("other", [](AppState& s) { s.installedVersion = "1"; s.latestVersion = "2"; s.updateAvailable = true; });
        QVERIFY(eng->check(self.id, {}).ok);
        QCOMPARE(eng->updatable(), (QStringList{"other", self.id}));   // last: it's the one running the others
        const Outcome o = eng->install(self.id, {}, Asks().ctx());
        QVERIFY2(o.ok, qPrintable(o.message));
        QVERIFY(o.message.contains("reopen"));
        QCOMPARE(eng->store().state(self.id).installedVersion, QString("0.2.1"));

        QVERIFY(eng->remove(self.id, false, {}).ok);
        eng->trackSelf(app);   // taken off the list: stays off
        for (const auto& a : eng->store().apps()) QVERIFY(!Engine::isSelf(a));
        QVERIFY(QFile::exists(app + "/VERSION"));
    }
};

QTEST_GUILESS_MAIN(TestInstall)
#include "tst_install.moc"
