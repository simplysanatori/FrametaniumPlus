// Steam through the CEF port, against a fake Steam on its own thread.
#include "core/engine.h"
#include "core/steam/cef.h"
#include "core/steam/cefsteam.h"
#include "fakecef.h"
#include "fakehttp.h"
#include "testutil.h"
#include <QtTest>
using namespace ftp;

static const QByteArray kPng("\x89PNG\r\n\x1a\nrest", 12);

class TestSteam : public QObject { Q_OBJECT
private slots:
    void wsFrames() {
        const unsigned char mask[4] = {1, 2, 3, 4};
        for (int n : {5, 200, 70000}) {
            const QByteArray text(n, 'x');
            const QByteArray f = cef::wsTextFrame(text, mask);
            int op = 0;
            bool fin = false;
            QByteArray payload;
            QCOMPARE(cef::wsParseFrame(f, op, fin, payload), size_t(f.size()));
            QCOMPARE(payload, text);
            QCOMPARE(op, 1);
            QVERIFY(fin);
            QCOMPARE(cef::wsParseFrame(f.left(f.size() - 1), op, fin, payload), size_t(0));
        }
    }

    void scriptsCarryArgumentsAsJson() {
        const QString evil = "a\"b'c</script>`${x}`\n\\";
        const QString js = CefSteam::script("add", {{"name", evil}, {"exe", "/x"}, {"dir", "/"}});
        QVERIFY(js.startsWith("/*add*/"));
        const int a0 = js.indexOf("const a=") + 8, a1 = js.indexOf(";return (async");
        QCOMPARE(QJsonDocument::fromJson(js.mid(a0, a1 - a0).toUtf8()).object()["name"].toString(), evil);
        QVERIFY(CefSteam::script("nope", {}).isEmpty());
        QCOMPARE(CefSteam::artKindNumber(ArtKind::Wide), 3);
        QCOMPARE(CefSteam::artKindNumber(ArtKind::Icon), -1);
    }

    void evaluateAndShortcuts() {
        FakeCef fake;
        CefSteam steam(fake.port, 0);
        SteamAppId id = 0;
        QString err;
        QVERIFY2(steam.ensureShortcut("Tool", "/home/x/Applications/tool/run.sh", "/home/x/Applications/tool", true, id, &err), qPrintable(err));
        QVERIFY(id > 2147483648u);   // above 2^31 survives
        {
            QMutexLocker l(&fake.m);
            QCOMPARE(fake.ops, (QStringList{"find", "add", "set", "read"}));
            QCOMPARE(fake.shortcuts[id].name, QString("Tool"));
            QVERIFY(fake.shortcuts[id].vr);
        }
        // Found again, not added twice.
        SteamAppId again = 0;
        QVERIFY(steam.ensureShortcut("Tool", "/home/x/Applications/tool/run.sh", "/home/x/Applications/tool", false, again, &err));
        QCOMPARE(again, id);
        {
            QMutexLocker l(&fake.m);
            QCOMPARE(fake.shortcuts.size(), 1);
            QCOMPARE(fake.ops.count("add"), 1);
        }
        // Steam ignores the first set: read back, set again.
        {
            QMutexLocker l(&fake.m);
            fake.dropSets = 1;
        }
        SteamAppId other = 0;
        QVERIFY2(steam.ensureShortcut("Other", "/o", "/", false, other, &err), qPrintable(err));
        QVERIFY(other != id);
        {
            QMutexLocker l(&fake.m);
            QCOMPARE(fake.shortcuts[other].name, QString("Other"));
            QCOMPARE(fake.ops.mid(fake.ops.size() - 4), (QStringList{"set", "read", "set", "read"}));
        }
        QCOMPARE(*steam.findShortcut({}, "Other", &err), other);
        // The stored appid wins over a renamed entry and a moved exe.
        SteamAppId byKnown = 0;
        QVERIFY(steam.ensureShortcut("Renamed", "/moved", "/", false, byKnown, &err, other));
        QCOMPARE(byKnown, other);
        QVERIFY(!steam.findShortcut("/none", "None", &err));
        // A folder (trailing '/') finds the entry whose exe is inside it: entries made by an app's own installer.
        SteamAppId inst = 0;
        QVERIFY(steam.ensureShortcut("Installed By Itself", "/games/inst/run.sh", "/games/inst", false, inst, &err));
        const auto byDir = steam.findShortcut("/games/inst/", {}, &err);
        QVERIFY(byDir.has_value());
        QCOMPARE(*byDir, inst);
        QVERIFY(!steam.findShortcut("/games/other/", {}, &err));

        QVERIFY(steam.setArtwork(id, ArtKind::Hero, kPng, "png", &err));
        QVERIFY(!steam.setArtwork(id, ArtKind::Hero, "GIF89a", "gif", &err));
        QVERIFY(steam.setIcon(id, "/icons/tool.png", &err));
        QVERIFY(steam.removeShortcut(other, &err));
        QMutexLocker l(&fake.m);
        QCOMPARE(fake.art[id][1], QString("png"));
        QCOMPARE(fake.shortcuts[id].icon, QString("/icons/tool.png"));
        QVERIFY(!fake.shortcuts.contains(other));
        QVERIFY(fake.opArgs.last()["id"].toDouble() == double(other));
    }

    void unreachable() {
        CefSteam steam(1, 0);
        QString err;
        SteamAppId id = 0;
        QVERIFY(!steam.ensureShortcut("x", "/x", "/", false, id, &err));
        QVERIFY2(err.contains("not reachable"), qPrintable(err));
        QVERIFY_THROWS_EXCEPTION(cef::CefUnreachable, cef::evaluate("1", 1));
    }

    void engineAddsLibraryAppAndArt() {
        TempHome home;
        FakeHttp srv;
        qputenv("FTPLUS_GITHUB_API", srv.base().toUtf8());
        FakeCef fake;
        CefSteam steam(fake.port, 0);
        Engine eng(Paths::fromEnvironment());
        eng.setSteam(&steam);
        QTemporaryDir d;
        makeArchive(d.path() + "/a.tar.gz", {{"tool/bin/tool", fakeAarch64Elf(), true}});
        const QByteArray tar = readBytes(d.path() + "/a.tar.gz");
        srv.route("/repos/o/tool/releases?per_page=20", QJsonDocument(QJsonArray{releaseJson(srv.base(), "v1", {{"tool-linux-arm64.tar.gz", tar}})}).toJson());
        srv.route("/dl/v1/tool-linux-arm64.tar.gz", tar);
        srv.route("/art/hero.png", kPng);
        srv.route("/art/icon.png", kPng);
        srv.route("/art/bad.gif", "GIF89a");
        AppConfig c;
        c.id = "tool";
        c.name = "Tool";
        c.url = "https://github.com/o/tool";
        eng.store().putApp(c);
        const Outcome o = eng.install("tool", {}, JobContext{});
        QVERIFY2(o.ok, qPrintable(o.message));
        const AppState st = eng.store().state("tool");
        QVERIFY(st.steamAppId);
        {
            QMutexLocker l(&fake.m);
            QCOMPARE(fake.shortcuts[*st.steamAppId].exe, home.path() + "/Applications/tool/run.sh");
            QCOMPARE(fake.shortcuts[*st.steamAppId].dir, home.path() + "/Applications/tool");
        }
        // An update keeps the same entry (found by its exe).
        QVERIFY(eng.install("tool", "v1", JobContext{}).ok);
        QCOMPARE(*eng.store().state("tool").steamAppId, *st.steamAppId);

        ArtCandidate hero{ArtKind::Hero, "1", {}, srv.base() + "/art/hero.png", "image/png", {}};
        QVERIFY(eng.applyArt("tool", hero, JobContext{}).ok);
        ArtCandidate icon{ArtKind::Icon, "2", {}, srv.base() + "/art/icon.png", "image/png", {}};
        QVERIFY(eng.applyArt("tool", icon, JobContext{}).ok);
        QVERIFY(QFile::exists(eng.paths().iconsDir() + "/tool.png"));
        ArtCandidate gif{ArtKind::Wide, "3", {}, srv.base() + "/art/bad.gif", "image/gif", {}};
        QVERIFY(!eng.applyArt("tool", gif, JobContext{}).ok);

        QVERIFY(eng.removeFromSteam("tool", JobContext{}).ok);
        QVERIFY(!eng.store().state("tool").steamAppId);
        QMutexLocker l(&fake.m);
        QVERIFY(fake.shortcuts.isEmpty());
    }

    void uninstallRemovesFilesSteamAndAskedData() {
        TempHome home;
        FakeHttp srv;
        qputenv("FTPLUS_GITHUB_API", srv.base().toUtf8());
        FakeCef fake;
        CefSteam steam(fake.port, 0);
        Engine eng(Paths::fromEnvironment());
        eng.setSteam(&steam);
        srv.route("/repos/o/ai/releases?per_page=20", QJsonDocument(QJsonArray{releaseJson(srv.base(), "v1", {{"ai-aarch64.AppImage", "img"}})}).toJson());
        srv.route("/dl/v1/ai-aarch64.AppImage", "img");
        AppConfig c;
        c.id = "ai";
        c.name = "AI";
        c.url = "https://github.com/o/ai";
        // Its own data, two shared folders and a link out of ~: only the first may go.
        QDir().mkpath(home.path() + "/.local/share/AI/saves");
        QDir().mkpath(home.path() + "/Games");
        QTemporaryDir outside;
        QFile::link(outside.path(), home.path() + "/.local/share/ai-link");
        c.options.dataPaths = {"~/.local/share/AI", "~/.local/share", "~/Games", "~/.local/share/ai-link", "/etc"};
        eng.store().putApp(c);
        QVERIFY(eng.install("ai", {}, JobContext{}).ok);
        const AppState st = eng.store().state("ai");
        QVERIFY(st.steamAppId);
        const UninstallPlan plan = eng.uninstallPlan("ai");
        QVERIFY2(plan.possible(), qPrintable(plan.blocked));
        QCOMPARE(plan.files, QStringList{home.path() + "/Applications/ai/ai.AppImage"});
        QCOMPARE(plan.dataPaths, QStringList{home.path() + "/.local/share/AI"});
        QVERIFY(plan.steamEntry);
        // Uninstall with the data.
        const Outcome o = eng.remove("ai", true, JobContext{}, true);
        QVERIFY2(o.ok, qPrintable(o.message));
        QVERIFY(!QFileInfo::exists(home.path() + "/Applications/ai"));
        QVERIFY(!QFileInfo::exists(home.path() + "/.local/share/AI"));
        QVERIFY(QFileInfo::exists(home.path() + "/Games"));
        QVERIFY(QFileInfo::exists(outside.path()));
        QVERIFY(!eng.store().app("ai"));
        QMutexLocker l(&fake.m);
        QVERIFY(fake.shortcuts.isEmpty());
    }

    void uninstallRunsItsUninstaller() {
        TempHome home;
        Engine eng(Paths::fromEnvironment());
        const QString app = home.path() + "/Games/Tool/app";
        QDir().mkpath(app + "/tools");
        writeText(app + "/VERSION", "1.0.0\n");
        // It must not be able to read anything: stdin is closed.
        writeText(app + "/tools/uninstall.sh", "read -r x || true\nrm -rf \"$HOME/Games/Tool/app\"\n");
        AppConfig c;
        c.id = "tool";
        c.name = "Tool";
        c.url = "https://github.com/o/tool";
        c.options.kind = InstallKind::Installer;
        c.options.versionFile = "~/Games/Tool/app/VERSION";
        eng.store().putApp(c);
        eng.store().updateState("tool", [](AppState& s) { s.installedVersion = "1.0.0"; s.kind = InstallKind::Installer; });
        const UninstallPlan plan = eng.uninstallPlan("tool");
        QCOMPARE(plan.script, app + "/tools/uninstall.sh");
        QVERIFY(plan.files.isEmpty());
        QVERIFY(eng.remove("tool", true, JobContext{}).ok);
        QVERIFY(!QFileInfo::exists(app));
        QVERIFY(!eng.store().app("tool"));

        // A failing uninstaller keeps it tracked.
        QDir().mkpath(app + "/tools");
        writeText(app + "/VERSION", "1.0.0\n");
        writeText(app + "/uninstall.sh", "exit 3\n");
        eng.store().putApp(c);
        eng.store().updateState("tool", [](AppState& s) { s.installedVersion = "1.0.0"; s.kind = InstallKind::Installer; });
        const Outcome bad = eng.remove("tool", true, JobContext{});
        QVERIFY(!bad.ok);
        QVERIFY2(bad.message.contains("exit 3"), qPrintable(bad.message));
        QVERIFY(eng.store().app("tool"));

        // None known: say so, nothing happens; Stop tracking still works.
        QFile::remove(app + "/uninstall.sh");
        QFile::remove(app + "/tools/uninstall.sh");
        QCOMPARE(eng.uninstallPlan("tool").blocked, QString("no uninstaller is known for it"));
        QVERIFY(!eng.remove("tool", true, JobContext{}).ok);
        QVERIFY(eng.remove("tool", false, JobContext{}).ok);
        QVERIFY(QFileInfo::exists(app + "/VERSION"));

        // The uninstall.sh kept from the release it came in (GalaxyFrame's isn't copied anywhere), with its helper
        // next to it and the app's uninstallerArgs.
        const QString rel = home.path() + "/rel";
        QDir().mkpath(rel + "/steam-frame");
        writeText(rel + "/steam-frame/helper.txt", "ok\n");
        writeText(rel + "/steam-frame/uninstall.sh",
                  "[ \"$1\" = --yes ] || exit 7\n[ -f \"$(dirname \"$0\")/helper.txt\" ] || exit 8\nrm -rf \"$HOME/Games/Tool/app\"\n");
        c.options.uninstallerArgs = {"--yes"};
        eng.store().putApp(c);
        eng.store().updateState("tool", [](AppState& s) { s.installedVersion = "1.0.0"; s.kind = InstallKind::Installer; });
        eng.keepUninstaller("tool", rel);
        QCOMPARE(eng.uninstallPlan("tool").script, eng.keptUninstallerDir("tool") + "/uninstall.sh");
        const Outcome kept = eng.remove("tool", true, JobContext{});
        QVERIFY2(kept.ok, qPrintable(kept.message));
        QVERIFY(!QFileInfo::exists(app));
        QVERIFY(!QFileInfo::exists(eng.keptUninstallerDir("tool")));

        // Never Frametanium Plus itself.
        AppConfig self;
        self.id = "plus";
        self.name = "Frametanium Plus";
        self.url = "https://github.com/simplysanatori/FrametaniumPlus";
        eng.store().putApp(self);
        QCOMPARE(eng.uninstallPlan("plus").blocked, QString("this is Frametanium Plus itself"));
        QVERIFY(!eng.ownedPath(eng.paths().dataDir));
        QVERIFY(!eng.ownedPath(home.path()));
    }

    void steamFailureDoesNotBreakInstall() {
        TempHome home;
        FakeHttp srv;
        qputenv("FTPLUS_GITHUB_API", srv.base().toUtf8());
        CefSteam steam(1, 0);
        Engine eng(Paths::fromEnvironment());
        eng.setSteam(&steam);
        srv.route("/repos/o/ai/releases?per_page=20", QJsonDocument(QJsonArray{releaseJson(srv.base(), "v1", {{"ai-aarch64.AppImage", "img"}})}).toJson());
        srv.route("/dl/v1/ai-aarch64.AppImage", "img");
        AppConfig c;
        c.id = "ai";
        c.name = "AI";
        c.url = "https://github.com/o/ai";
        eng.store().putApp(c);
        const Outcome o = eng.install("ai", {}, JobContext{});
        QVERIFY2(o.ok, qPrintable(o.message));
        QVERIFY(o.message.contains("not added to Steam"));
        QCOMPARE(eng.store().state("ai").installedVersion, QString("1"));
        QVERIFY(!eng.store().state("ai").steamAppId);
    }
};

QTEST_GUILESS_MAIN(TestSteam)
#include "tst_steam.moc"
