#include "core/engine.h"
#include "core/fileutil.h"
#include "core/http.h"
#include "core/picker.h"
#include "core/sources/github.h"
#include "fakehttp.h"
#include "testutil.h"
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QtTest>
using namespace ftp;

static QList<Release> rel(const char* slug) {
    QString f = QString(slug).replace('/', "__") + ".releases.json";
    return GitHub::parseReleases(fixture("github/" + f));
}

// A hand-made releases.atom like github.com's: (tag, updated) per entry, newest first.
static QByteArray feed(const QList<QPair<QString, QString>>& entries) {
    QByteArray x = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<feed xmlns=\"http://www.w3.org/2005/Atom\" "
                   "xmlns:media=\"http://search.yahoo.com/mrss/\" xml:lang=\"en-US\">\n"
                   "  <id>tag:github.com,2008:https://github.com/o/r/releases</id>\n  <title>Release notes from r</title>\n";
    for (const auto& e : entries)
        x += "  <entry>\n    <id>tag:github.com,2008:Repository/42/" + e.first.toUtf8() + "</id>\n    <updated>" + e.second.toUtf8() +
             "</updated>\n    <title>" + e.first.toUtf8() + "</title>\n    <content type=\"html\">&lt;p&gt;notes&lt;/p&gt;</content>\n  </entry>\n";
    return x + "</feed>\n";
}

static int countPath(const FakeHttp& srv, const QByteArray& path) {
    int n = 0;
    for (const auto& r : srv.seen) n += r.path == path ? 1 : 0;
    return n;
}

// The API answer for one release, published at `when`.
static QByteArray oneRelease(const QString& tag, const QDateTime& when, bool withAsset = true) {
    QJsonObject a{{"name", "x-" + tag + "-linux-arm64.tar.gz"}, {"browser_download_url", "https://github.com/o/r/x.tar.gz"}, {"size", 1}};
    QJsonObject r{{"tag_name", tag}, {"name", tag}, {"draft", false}, {"prerelease", false},
                  {"published_at", when.toString(Qt::ISODate)}, {"assets", withAsset ? QJsonArray{a} : QJsonArray{}}};
    return QJsonDocument(QJsonArray{r}).toJson();
}

class TestGitHub : public QObject { Q_OBJECT
private slots:
    void parseRepo() {
        QCOMPARE(GitHub::parseRepo("https://github.com/DaVarga/bs-manager").slug(), QString("DaVarga/bs-manager"));
        QCOMPARE(GitHub::parseRepo("github.com/baketnk/frame-yap/releases/tag/v1").slug(), QString("baketnk/frame-yap"));
        QCOMPARE(GitHub::parseRepo("coah80/framecorder").slug(), QString("coah80/framecorder"));
        QCOMPARE(GitHub::parseRepo("https://github.com/a/b.git").slug(), QString("a/b"));
        QVERIFY(!GitHub::parseRepo("https://gitlab.com/a/b").valid());
        QVERIFY(!GitHub::parseRepo("a/b/c").valid());
        QVERIFY(!GitHub::parseRepo("a/..").valid());
    }

    void parsesFixtures() {
        const auto r = rel("simplysanatori/BaijiVR");
        QCOMPARE(r.size(), 3);
        QCOMPARE(r[0].tag, QString("v0.9.2"));
        QVERIFY(r[0].date.isValid());
        QCOMPARE(r[0].assets[0].sha256.size(), 64);
        QVERIFY(r[0].assets[0].url.startsWith("https://github.com/"));
    }

    void defaultPick_data() {
        QTest::addColumn<QString>("repo");
        QTest::addColumn<bool>("pre");
        QTest::addColumn<QString>("exclude");
        QTest::addColumn<QString>("tag");
        QTest::addColumn<QString>("asset");
        QTest::newRow("azahar") << "simplysanatori/AzaharVR" << false << "" << "v1.5.2" << "azaharframe-1.5.2-linux-arm64.tar.gz";
        QTest::newRow("kart") << "simplysanatori/KartFrame" << false << "" << "v1.0.1" << "kartframe-1.0.1-linux-arm64.tar.gz";
        QTest::newRow("galaxy") << "simplysanatori/GalaxyFrame" << false << "" << "v1.2.0" << "galaxyframe-1.2.0-linux-arm64.tar.gz";
        QTest::newRow("primed") << "simplysanatori/PrimedFrame" << false << "" << "v2.0.1" << "primedframe-2.0.1-linux-arm64.tar.gz";
        QTest::newRow("open") << "simplysanatori/OpenFrame" << false << "" << "v1.2.0" << "openframe-1.2.0-linux-arm64.tar.gz";
        QTest::newRow("legend") << "simplysanatori/LegendFrame" << false << "" << "v1.0.1" << "legendframe-1.0.1-steam-frame-linux-arm64.zip";
        QTest::newRow("awakening") << "simplysanatori/AwakeningFrame" << true << "" << "v0.2.1" << "awakeningframe-0.2.1-linux-arm64.tar.gz";
        QTest::newRow("moonlight") << "simplysanatori/moonlight-xr-steam-frame" << false << "" << "v1.3.4" << "moonlight-xr-steam-frame-1.3.4-linux-arm64.tar.gz";
        QTest::newRow("baiji") << "simplysanatori/BaijiVR" << false << "" << "v0.9.2" << "baijivr-0.9.2-linux-arm64.tar.gz";
        QTest::newRow("passthrough") << "simplysanatori/FramePassthrough" << false << "" << "v0.2.1" << "framepassthrough-0.2.1-linux-arm64.tar.gz";
        QTest::newRow("bsmanager") << "DaVarga/bs-manager" << false << "" << "v1.6.0-frame.10" << "BSManager-1.6.0-frame.10-arm64.AppImage";
        QTest::newRow("savagewind") << "Revivedx/SavageWindRecomp" << true << "^nightly$" << "v0.7.0-beta.1" << "Savage_Wind-0.7.0-beta.1-aarch64.AppImage";
        QTest::newRow("frameplayerx") << "remotesojourner/frameplayerx" << false << "" << "v0.22.0" << "frameplayerx-0.22.0-aarch64.zip";
        QTest::newRow("frameyap") << "baketnk/frame-yap" << false << "" << "v0.1.202611032013" << "frameyap-0.1.202611032013-linux-aarch64.tar.gz";
        QTest::newRow("framecorder") << "coah80/framecorder" << false << "" << "v0.2.1" << "framecorder-arm64.tar.gz";
    }
    void defaultPick() {
        QFETCH(QString, repo);
        QFETCH(bool, pre);
        QFETCH(QString, exclude);
        QFETCH(QString, tag);
        QFETCH(QString, asset);
        AppOptions o;
        o.includePrereleases = pre;
        o.excludeTagsRegex = exclude;
        const auto p = picker::pick(rel(qPrintable(repo)), o);
        QVERIFY2(p.release, qPrintable(p.error));
        QCOMPARE(p.release->tag, tag);
        QVERIFY2(!p.ambiguous, qPrintable(p.candidates.size() > 1 ? p.candidates[1].name : QString()));
        QCOMPARE(p.asset()->name, asset);
    }

    void pickOptions() {
        AppOptions o;
        // All prereleases and prereleases off: nothing.
        auto p = picker::pick(rel("simplysanatori/AwakeningFrame"), o);
        QVERIFY(!p.release);
        QVERIFY(!p.error.isEmpty());
        // Savage Wind without the exclude: the nightly.
        o.includePrereleases = true;
        p = picker::pick(rel("Revivedx/SavageWindRecomp"), o);
        QCOMPARE(p.release->tag, QString("nightly"));
        // Regex override picks the framedrop zip.
        AppOptions r;
        r.assetRegex = "framedrop-linux-arm64\\.zip$";
        p = picker::pick(rel("simplysanatori/BaijiVR"), r);
        QCOMPARE(p.asset()->name, QString("baijivr-0.9.2-framedrop-linux-arm64.zip"));
        // A specific tag.
        p = picker::pick(rel("simplysanatori/BaijiVR"), AppOptions{}, "v0.9.0");
        QCOMPARE(p.asset()->name, QString("baijivr-0.9.0-linux-arm64.tar.gz"));
        // Fallback to older releases: latest without a download is skipped, or not.
        QList<Release> rs = rel("simplysanatori/BaijiVR");
        rs[0].assets.clear();
        p = picker::pick(rs, AppOptions{});
        QCOMPARE(p.release->tag, QString("v0.9.1"));
        AppOptions nofb;
        nofb.fallbackToOlderReleases = false;
        p = picker::pick(rs, nofb);
        QVERIFY(!p.release);
        // Ties ask.
        Release t;
        t.tag = "v1";
        t.assets << Asset{"a-linux-arm64.tar.gz", "u", 1, ""} << Asset{"b-linux-arm64.tar.gz", "u", 1, ""};
        p = picker::pick({t}, AppOptions{});
        QVERIFY(p.ambiguous);
        QCOMPARE(p.candidates.size(), 2);
        QVERIFY(!p.asset());
        // Track only: no download needed.
        p = picker::pick(rel("simplysanatori/AzaharVR"), AppOptions{}, {}, false);
        QCOMPARE(p.release->tag, QString("v1.5.2"));
    }

    void assetScores() {
        for (const char* bad : {"x-linux-x86_64.tar.gz", "x-arm64.apk", "x-windows-arm64.zip", "x-macos-arm64", "x-arm64.tar.gz.sha256",
                                "SHA256SUMS", "x-arm64.AppImage.sig", "latest-linux-arm64.yml", "x-amd64.deb", "x-arm64.dmg"})
            QVERIFY2(picker::assetScore(bad) < 0, bad);
        for (const char* good : {"x-linux-arm64.tar.gz", "x-aarch64.AppImage", "x-arm64.zip", "tool-linux-aarch64"})
            QVERIFY2(picker::assetScore(good) >= 0, good);
        // An installer AppImage is not the app.
        QVERIFY(picker::assetScore("Full_Keyboard_installer-aarch64.AppImage") < 0);
    }

    void neutralArchives() {
        auto release = [](const QStringList& names) {
            Release r;
            r.tag = "v0.4.1";
            for (const auto& n : names) r.assets << Asset{n, "u", 1, ""};
            return QList<Release>{r};
        };
        // No arch anywhere: the plain tarball, not the checksums.
        auto p = picker::pick(release({"frame-mic-tuner-0.4.1.tar.gz", "SHA256SUMS"}), {});
        QVERIFY2(p.asset(), qPrintable(p.error));
        QCOMPARE(p.asset()->name, QString("frame-mic-tuner-0.4.1.tar.gz"));
        // A build of the same file for another OS or arch: the plain one is not for the Frame.
        QVERIFY(!picker::pick(release({"tool-0.4.1.tar.gz", "tool-0.4.1-x86_64.tar.gz"}), {}).release);
        QVERIFY(!picker::pick(release({"tool.tar.gz", "tool-windows.zip"}), {}).release);
        QVERIFY(!picker::pick(release({"tool-0.4.1-src.tar.gz"}), {}).release);
        // An arm64 build wins over a plain one.
        p = picker::pick(release({"tool-0.4.1.tar.gz", "tool-0.4.1-arm64.tar.gz"}), {});
        QCOMPARE(p.asset()->name, QString("tool-0.4.1-arm64.tar.gz"));
        // x86-only stays out.
        QVERIFY(!picker::pick(release({"tool-x86_64.AppImage"}), {}).release);
        // The keyboard: the tarball, not its installer AppImage.
        p = picker::pick(release({"framekeyboard-0.20.0-aarch64.tar.gz", "Full_Keyboard_installer-aarch64.AppImage", "SHA256SUMS"}), {});
        QCOMPARE(p.asset()->name, QString("framekeyboard-0.20.0-aarch64.tar.gz"));
    }

    void fitsAndFilters() {
        QCOMPARE(picker::fit("frame-mic-tuner-0.4.1.tar.gz"), picker::Fit::Frame);
        QCOMPARE(picker::fit("framecorder-x86_64.AppImage"), picker::Fit::X86);
        QCOMPARE(picker::fit("FramePort-linux-x64.tar.gz"), picker::Fit::X86);
        QCOMPARE(picker::fit("FramePort-windows-x64.zip"), picker::Fit::Windows);
        QCOMPARE(picker::fit("Game.exe"), picker::Fit::Windows);
        QCOMPARE(picker::fit("framemate.apk"), picker::Fit::Android);
        // Windows installers are listed, then refused; portable builds and APKs aren't.
        QCOMPARE(picker::fit("framecorder-setup.exe"), picker::Fit::Windows);
        QCOMPARE(picker::fit("x.msi"), picker::Fit::Windows);
        for (const char* no : {"framecorder-setup.exe", "x.msi", "Tool_Installer_1.2.exe"}) QVERIFY2(!picker::refusal(no).isEmpty(), no);
        for (const char* yes : {"Game.exe", "FramePort-windows-x64.zip", "framemate.apk", "tool-arm64.tar.gz"})
            QVERIFY2(picker::refusal(yes).isEmpty(), yes);
        for (const char* none : {"SHA256SUMS", "x.tar.gz.sig", "FramePort-macos-arm64.zip", "framemate.aab", "framemate-agent.flatpak",
                                 "frametop.framedrop.json", "FramePort-tour.mp4", "frameport-1.4.1-py3-none-any.whl"})
            QVERIFY2(picker::fit(none) == picker::Fit::None, none);
        // The automatic pick never takes an APK or an .exe, even when it's the only file: the pick sheet offers them.
        auto release = [](const QStringList& names) {
            Release r;
            r.tag = "v1";
            for (const auto& n : names) r.assets << Asset{n, "u", 1, ""};
            return QList<Release>{r};
        };
        QCOMPARE(picker::pick(release({"app-arm64.apk", "app-linux-arm64.tar.gz", "app.exe"}), {}).asset()->name,
                 QString("app-linux-arm64.tar.gz"));
        QVERIFY(!picker::pick(release({"app-arm64.apk"}), {}).release);
        QVERIFY(!picker::pick(release({"app.exe"}), {}).release);
        const QString f = picker::filterFor("frame-mic-tuner-0.4.1.tar.gz", "v0.4.1");
        const QRegularExpression re(f, QRegularExpression::CaseInsensitiveOption);
        QVERIFY(re.match("frame-mic-tuner-0.4.1.tar.gz").hasMatch());
        QVERIFY(re.match("frame-mic-tuner-0.5.0.tar.gz").hasMatch());
        QVERIFY(!re.match("SHA256SUMS").hasMatch());
        QVERIFY(!re.match("frame-mic-tuner-0.5.0.tar.gz.sha256").hasMatch());
        const QRegularExpression kb(picker::filterFor("framekeyboard-0.20.0-aarch64.tar.gz", "0.20.0"));
        QVERIFY(kb.match("framekeyboard-0.21.3-aarch64.tar.gz").hasMatch());
        QVERIFY(!kb.match("framekeyboard-0.21.3-x86_64.tar.gz").hasMatch());
        // No version in the name: the exact name.
        QCOMPARE(picker::filterFor("FramePort-linux-arm64.tar.gz", "v1.4.1"), QString("^FramePort\\-linux\\-arm64\\.tar\\.gz$"));
    }

    void importedFrameUpdatesMatchTheirGlobs() {
        TempHome h;
        Engine e(Paths::fromEnvironment());
        const ImportReport r = e.importFrameUpdates(fixture("frame-updates/apps.json"), fixture("frame-updates/installed.json"));
        QCOMPARE(r.added, 17);
        const QJsonArray src = QJsonDocument::fromJson(fixture("frame-updates/apps.json")).array();
        int checked = 0;
        for (const auto& v : src) {
            const QJsonObject o = v.toObject();
            const QString f = o["repo"].toString().replace('/', "__") + ".releases.json";
            if (!QFile::exists(QStringLiteral(FTPLUS_FIXTURES) + "/github/" + f)) continue;
            const AppConfig c = *e.store().app(o["id"].toString());
            if (c.options.trackOnly) continue;
            const auto p = picker::pick(GitHub::parseReleases(fixture("github/" + f)), c.options);
            QVERIFY2(p.release, qPrintable(c.id + ": " + p.error));
            const QRegularExpression glob(globToRegex(o["asset"].toString()));
            QVERIFY2(glob.match(p.asset()->name).hasMatch(), qPrintable(c.id + ": " + p.asset()->name));
            checked++;
        }
        QVERIFY(checked >= 12);
        // Details.
        const AppConfig sw = *e.store().app("savagewind");
        QCOMPARE(sw.options.kind, InstallKind::AppImage);
        QCOMPARE(sw.options.appImagePath, QString("~/Applications/SavageWind/Savage_Wind-aarch64.AppImage"));
        QCOMPARE(sw.options.excludeTagsRegex, QString("^(?:nightly)$"));
        QVERIFY(!QRegularExpression(sw.options.assetRegex).match("Savage_Wind-0.7.0-nightly.1-aarch64.AppImage").hasMatch());
        QVERIFY(QRegularExpression(sw.options.assetRegex).match("Savage_Wind-0.7.0-beta.1-aarch64.AppImage").hasMatch());
        // "Updates itself" apps install here too, the way the catalog says; a custom build stays track only.
        const AppConfig mkw = *e.store().app("mkw");
        QVERIFY(!mkw.options.trackOnly);
        QCOMPARE(mkw.options.kind, InstallKind::AppImage);
        QVERIFY(mkw.options.note.isEmpty());
        QCOMPARE(e.store().state("mkw").installPath, h.path() + "/Applications/mkw-recomp/mkw-recomp-aarch64.AppImage");
        const AppConfig fc = *e.store().app("framecorder");
        QCOMPARE(fc.options.kind, InstallKind::Installer);
        QCOMPARE(fc.options.installerFile, QString("framecorder-setup"));
        QVERIFY(fc.options.note.isEmpty());
        QVERIFY(!e.store().isTrusted("coah80/framecorder"));
        const AppConfig botw = *e.store().app("botw-bettervr");
        QVERIFY(!botw.options.trackOnly);
        QCOMPARE(botw.options.kind, InstallKind::AppImage);
        QVERIFY(botw.options.note.isEmpty());
        QCOMPARE(e.store().app("baiji")->url, QString("https://github.com/simplysanatori/BaijiVR"));   // its new name
        QCOMPARE(e.store().app("frameplayerx")->options.installerPath, QString("~/.local/share/frameplayerx-art/frametanium-install.sh"));
        QCOMPARE(e.store().app("frameyap")->options.versionFile, QString("~/.local/share/frameyap/current"));
        // Filled in from the built-in catalog where the list has none.
        QCOMPARE(e.store().app("frameyap")->options.installerArgs, QStringList{"--yes"});
        QVERIFY(e.store().app("legendframe")->options.versionFile.endsWith("/Tomb Raider Legend/.legendframe-version"));
        QVERIFY(!e.store().app("azahar")->options.addToSteam);
        QVERIFY(e.store().isTrusted("simplysanatori/AzaharVR"));
        QCOMPARE(e.store().state("kartframe").installedVersion, QString("1.0.0"));
        QCOMPARE(e.store().state("savagewind").installPath, h.path() + "/Applications/SavageWind/Savage_Wind-aarch64.AppImage");
        QCOMPARE(qint64(e.store().extra("savagewind")["mtime"].toDouble()), qint64(1764500000500));
    }

    void importsFrametanium() {
        TempHome h;
        const QString home = h.path();
        writeText(home + "/.local/share/frametanium/service/catalog.json", fixture("frametanium/service-catalog.json"));
        writeText(home + "/.config/frametanium/catalog.json", fixture("frametanium/catalog.json"));
        writeText(home + "/.config/frametanium/installed.json", fixture("frametanium/installed.json"));
        // What Frametanium sees as installed: the folders are there (framecorder's isn't).
        for (const QString& d : {"/.local/share/frametanium/apps/kartframe", "/.local/share/frametanium/apps/toolx",
                                 "/devkit-game/Ocarina_of_Time_SoH", "/devkit-game/FF7"})
            QVERIFY(QDir().mkpath(home + d));
        Engine e(Paths::fromEnvironment());
        AppConfig baiji; baiji.id = "baiji"; baiji.name = "Baiji"; baiji.url = "https://github.com/simplysanatori/BaijiVR";
        e.store().putApp(baiji);   // tracked under its old name already

        QList<OtherManager> others = e.otherManagers();
        QCOMPARE(others.size(), 1);
        QCOMPARE(others[0].key, QString("frametanium"));
        QCOMPARE(others[0].apps, 7);

        const ImportReport r = e.importFromManager("frametanium");
        QCOMPARE(r.added, 7);
        QCOMPARE(r.skipped, 1);
        // Not: its hidden one, a built-in the user re-added under another id, an uninstalled built-in, Frametanium.
        for (const char* id : {"ff7", "xash", "rtcw", "frametanium"}) QVERIFY2(!e.store().app(id), id);
        // Catalog apps come in the catalog's way, with the version Frametanium installed.
        const AppConfig kf = *e.store().app("kartframe");
        QCOMPARE(kf.options.kind, InstallKind::Installer);
        QCOMPARE(kf.options.versionFile, QString("~/Games/KartFrame/app/VERSION"));
        QCOMPARE(e.store().state("kartframe").installedVersion, QString("1.0.1"));
        QCOMPARE(e.store().extra("kartframe")["installedTag"].toString(), QString("v1.0.1"));
        QVERIFY(e.store().app("moonlight"));
        QVERIFY(e.store().app("framecorder"));
        QVERIFY(e.store().state("framecorder").installedVersion.isEmpty());   // its folder is gone
        // A game: its zip, prereleases as Frametanium had them.
        const AppConfig soh = *e.store().app("soh");
        QCOMPARE(soh.url, QString("https://github.com/Cogential/Shipwright-frame"));
        QVERIFY(soh.options.includePrereleases);
        QVERIFY(!soh.options.trackOnly);
        const QRegularExpression sohRe(soh.options.assetRegex);
        QVERIFY(sohRe.match("soh-steam-frame-arm64.zip").hasMatch());
        QVERIFY(!sohRe.match("soh-steam-frame-3d-arm64.zip").hasMatch());
        QCOMPARE(e.store().state("soh").installedVersion, QString("9.1.2"));
        // Installers it ran are trusted; an AppImage it never installed is just added.
        QCOMPARE(e.store().app("toolx")->options.kind, InstallKind::Installer);
        QVERIFY(e.store().isTrusted("someone/toolx"));
        QCOMPARE(e.store().state("toolx").installedVersion, QString("0.3.0"));
        QCOMPARE(e.store().app("frame-thing")->options.kind, InstallKind::AppImage);
        QVERIFY(e.store().state("frame-thing").installedVersion.isEmpty());
        QCOMPARE(e.store().app("my-xash")->url, QString("https://github.com/Cogential/xash3d-frame"));
        QCOMPARE(e.store().apps().size(), 8);
        // Asked again: nothing new.
        QVERIFY(e.otherManagers().isEmpty());
        QCOMPARE(e.importFromManager("frametanium").added, 0);
    }

    void importsObtainium() {
        TempHome h;
        const QString file = h.path() + "/Downloads/obtainium-export-2026-12-01.json";
        writeText(file, fixture("obtainium/obtainium-export-2026-12-01.json"));
        Engine e(Paths::fromEnvironment());
        const QList<OtherManager> others = e.otherManagers();
        QCOMPARE(others.size(), 1);
        QCOMPARE(others[0].key, QString("obtainium"));
        QCOMPARE(others[0].apps, 5);
        QCOMPARE(others[0].file, file);

        // The Import field reads it too.
        const ImportReport r = e.importJson(fixture("obtainium/obtainium-export-2026-12-01.json"));
        QCOMPARE(r.added, 5);
        QCOMPARE(r.skipped, 2);
        QCOMPARE(r.messages, QStringList{"2 not on GitHub, GitLab or Codeberg"});
        const AppConfig fa = *e.store().app("frame-app");
        QCOMPARE(fa.url, QString("https://github.com/someone/frame-app"));
        QCOMPARE(fa.name, QString("Frame App"));
        QVERIFY(fa.options.includePrereleases);
        QVERIFY(!fa.options.fallbackToOlderReleases);
        // Its APK filter, track only and Android version stay behind.
        QVERIFY(fa.options.assetRegex.isEmpty());
        QVERIFY(!fa.options.trackOnly);
        QVERIFY(e.store().state("frame-app").installedVersion.isEmpty());
        QCOMPARE(e.store().app("tool")->url, QString("https://gitlab.com/group/sub/tool"));
        QCOMPARE(e.store().app("tool")->source, QString("gitlab"));
        QCOMPARE(e.store().app("thing")->url, QString("https://codeberg.org/owner/thing"));
        QCOMPARE(e.store().app("proj")->url, QString("https://git.example.org/owner/proj"));
        QCOMPARE(e.store().app("proj")->source, QString("forgejo"));
        QCOMPARE(e.store().app("azahar")->name, QString("Azahar VR"));
        QVERIFY(e.otherManagers().isEmpty());
    }

    void parsesRecordedFeed() {
        QList<FeedEntry> e;
        QVERIFY(GitHub::parseFeed(fixture("github/simplysanatori__BaijiVR.releases.atom"), e));
        QCOMPARE(e.size(), 10);
        QCOMPARE(e[0].tag, QString("v0.9.2"));
        QCOMPARE(e[0].updated, QString("2026-11-27T20:38:06Z"));
        QCOMPARE(e[3].tag, QString("baiji-v0.2-alpha"));   // tags without a release are in the feed too
        QList<FeedEntry> slash;
        QVERIFY(GitHub::parseFeed(feed({{"app/v1.0", "2026-01-01T00:00:00Z"}}), slash));
        QCOMPARE(slash.value(0).tag, QString("app/v1.0"));
        QList<FeedEntry> none;
        QVERIFY(!GitHub::parseFeed("<html>sign in</html>", none));
        QVERIFY(!GitHub::parseFeed("{\"message\":\"x\"}", none));
    }

    void feedFirst() {
        TempHome h;
        FakeHttp srv;
        const QByteArray api = "/repos/simplysanatori/BaijiVR/releases?per_page=20";
        const QByteArray atom = "/simplysanatori/BaijiVR/releases.atom";
        srv.route(api, fixture("github/simplysanatori__BaijiVR.releases.json"), "\"e1\"");
        srv.route(atom, fixture("github/simplysanatori__BaijiVR.releases.atom"), "W/\"f1\"");
        GitHub gh("tok", h.path() + "/cache", srv.base(), srv.base());
        const RepoRef repo{"simplysanatori", "BaijiVR"};
        QList<Release> out;
        FetchError err;
        bool usedApi = false;

        // Nothing cached: the feed, then the API.
        QVERIFY2(gh.releasesFeedFirst(repo, out, &err, &usedApi), qPrintable(err.message));
        QVERIFY(usedApi);
        QCOMPARE(out.size(), 3);
        QCOMPARE(countPath(srv, api), 1);
        QCOMPARE(countPath(srv, atom), 1);
        for (const auto& r : srv.seen)
            if (r.path == atom) QVERIFY(!r.headers.contains("authorization"));   // the token is for the API only

        // Feed unchanged (304): no API call, the cached releases.
        out.clear();
        QVERIFY(gh.releasesFeedFirst(repo, out, &err, &usedApi));
        QVERIFY(!usedApi);
        QCOMPARE(out.size(), 3);
        QCOMPARE(out[0].tag, QString("v0.9.2"));
        QCOMPARE(srv.seen.last().path, atom);
        QCOMPARE(srv.seen.last().headers.value("if-none-match"), QByteArray("W/\"f1\""));
        QVERIFY(!srv.seen.last().headers.contains("authorization"));
        QCOMPARE(countPath(srv, api), 1);

        // The feed changed but has no new tag and no edited entry (the plain tags too): still no API call.
        QByteArray same = fixture("github/simplysanatori__BaijiVR.releases.atom");
        same.replace("Release notes trimmed", "Notes trimmed");
        srv.route(atom, same, "W/\"f2\"");
        QVERIFY(gh.releasesFeedFirst(repo, out, &err, &usedApi));
        QVERIFY(!usedApi);
        QCOMPARE(countPath(srv, api), 1);
        QVERIFY(gh.releasesFeedFirst(repo, out, &err, &usedApi));   // and its ETag was kept
        QCOMPARE(srv.seen.last().headers.value("if-none-match"), QByteArray("W/\"f2\""));
        QVERIFY(!usedApi);

        // A new tag: the API (a conditional request).
        QByteArray newer = same;   // one entry on top
        newer.insert(newer.indexOf("<entry>"), "<entry>\n    <id>tag:github.com,2008:Repository/1469455025/v0.9.3</id>\n"
                                               "    <updated>2026-12-01T10:00:00Z</updated>\n  </entry>\n  ");
        srv.route(atom, newer, "W/\"f3\"");
        QVERIFY(gh.releasesFeedFirst(repo, out, &err, &usedApi));
        QVERIFY(usedApi);
        QCOMPARE(countPath(srv, api), 2);
        QCOMPARE(srv.seen.last().path, api);
        QCOMPARE(srv.seen.last().headers.value("if-none-match"), QByteArray("\"e1\""));
        // ... and the next 304 on the feed needs nothing more (v0.9.3 is now seen, even though the API lacks it).
        QVERIFY(gh.releasesFeedFirst(repo, out, &err, &usedApi));
        QVERIFY(!usedApi);
        QCOMPARE(countPath(srv, api), 2);

        // A new tag while the API is rate limited: it fails, and the next check asks the API again
        // (the feed's new ETag was not kept, so no 304 hides the tag).
        QByteArray newest = newer;
        newest.replace("Repository/1469455025/v0.9.3</id>", "Repository/1469455025/v0.9.4</id>");
        srv.route(atom, newest, "W/\"f4\"");
        FakeRoute limited;
        limited.status = 403;
        limited.body = "{\"message\":\"API rate limit exceeded\"}";
        limited.headers = {{"X-RateLimit-Remaining", "0"}, {"X-RateLimit-Reset", "1764800000"}};
        srv.route(api, limited);
        FetchError lim;
        QVERIFY(!gh.releasesFeedFirst(repo, out, &lim, &usedApi));
        QVERIFY(lim.rateLimited);
        QCOMPARE(countPath(srv, api), 3);
        srv.route(api, fixture("github/simplysanatori__BaijiVR.releases.json"), "\"e1\"");
        QVERIFY(gh.releasesFeedFirst(repo, out, &err, &usedApi));
        QVERIFY(usedApi);
        QCOMPARE(countPath(srv, api), 4);
        QCOMPARE(srv.seen.value(srv.seen.size() - 2).headers.value("if-none-match"), QByteArray("W/\"f3\""));

        // An edited entry (same tag, new <updated>, e.g. a prerelease made a full release): the API.
        QByteArray edited = newest;
        edited.replace("2026-11-27T20:38:06Z", "2026-12-02T08:00:00Z");
        srv.route(atom, edited, "W/\"f5\"");
        QVERIFY(gh.releasesFeedFirst(repo, out, &err, &usedApi));
        QVERIFY(usedApi);
        QCOMPARE(countPath(srv, api), 5);

        // The feed failing (not there, an error page) falls back to the API as before.
        srv.routes.remove(atom);
        QVERIFY(gh.releasesFeedFirst(repo, out, &err, &usedApi));
        QVERIFY(usedApi);
        QCOMPARE(countPath(srv, api), 6);
        srv.route(atom, "<html>error</html>", "W/\"f6\"");
        QVERIFY(gh.releasesFeedFirst(repo, out, &err, &usedApi));
        QVERIFY(usedApi);
        QCOMPARE(countPath(srv, api), 7);
        QCOMPARE(out.size(), 3);

        // No cache dir: always the API.
        GitHub nocache("", {}, srv.base(), srv.base());
        QVERIFY(nocache.releasesFeedFirst(repo, out, &err, &usedApi));
        QVERIFY(usedApi);
    }

    void feedFirstWaitsForANewRelease() {
        // A release published minutes before the API answer may still be getting its downloads: the API again.
        TempHome h;
        FakeHttp srv;
        const QByteArray api = "/repos/o/r/releases?per_page=20", atom = "/o/r/releases.atom";
        srv.route(atom, feed({{"v1", "2026-12-01T10:00:00Z"}}), "W/\"a\"");
        srv.route(api, oneRelease("v1", QDateTime::currentDateTimeUtc().addSecs(-60)), "\"r1\"");
        GitHub gh("", h.path() + "/cache", srv.base(), srv.base());
        QList<Release> out;
        bool usedApi = false;
        QVERIFY(gh.releasesFeedFirst({"o", "r"}, out, nullptr, &usedApi));
        QVERIFY(gh.releasesFeedFirst({"o", "r"}, out, nullptr, &usedApi));
        QVERIFY(usedApi);
        QCOMPARE(countPath(srv, api), 2);
        // Settled (published a day before): the feed is enough.
        srv.route(api, oneRelease("v1", QDateTime::currentDateTimeUtc().addDays(-1)), "\"r2\"");
        QVERIFY(gh.releasesFeedFirst({"o", "r"}, out, nullptr, &usedApi));
        QVERIFY(usedApi);
        QVERIFY(gh.releasesFeedFirst({"o", "r"}, out, nullptr, &usedApi));
        QVERIFY(!usedApi);
        QCOMPARE(countPath(srv, api), 3);
        // A recent release with no downloads yet: asked again.
        srv.route(api, oneRelease("v1", QDateTime::currentDateTimeUtc().addDays(-2), false), "\"r3\"");
        srv.route(atom, feed({{"v1", "2026-12-01T11:00:00Z"}}), "W/\"b\"");   // edited: the API once
        QVERIFY(gh.releasesFeedFirst({"o", "r"}, out, nullptr, &usedApi));
        QVERIFY(usedApi);
        QVERIFY(gh.releasesFeedFirst({"o", "r"}, out, nullptr, &usedApi));
        QVERIFY(usedApi);
        QCOMPARE(countPath(srv, api), 5);
    }

    void checkReadsTheFeedFirst() {
        // Engine::check end to end: the second check of an unchanged repo makes no API call; installs still do.
        TempHome h;
        FakeHttp srv;
        qputenv("FTPLUS_GITHUB_API", srv.base().toUtf8());
        qputenv("FTPLUS_GITHUB_WEB", srv.base().toUtf8());
        const QByteArray api = "/repos/simplysanatori/BaijiVR/releases?per_page=20";
        srv.route(api, fixture("github/simplysanatori__BaijiVR.releases.json"), "\"e1\"");
        srv.route("/simplysanatori/BaijiVR/releases.atom", fixture("github/simplysanatori__BaijiVR.releases.atom"), "W/\"f1\"");
        Engine e(Paths::fromEnvironment());
        AppConfig c;
        c.id = "baiji";
        c.name = "Baiji VR";
        c.url = "https://github.com/simplysanatori/BaijiVR";
        e.store().putApp(c);
        QVERIFY(e.check("baiji", {}).ok);
        QCOMPARE(e.store().state("baiji").latestVersion, QString("0.9.2"));
        QVERIFY(e.check("baiji", {}).ok);
        QVERIFY(e.check("baiji", {}).ok);
        QCOMPARE(countPath(srv, api), 1);
        QVERIFY(e.releases("baiji").ok());   // the app page's list too
        QCOMPARE(countPath(srv, api), 1);
        qputenv("FTPLUS_GITHUB_API", "http://127.0.0.1:1");
        qputenv("FTPLUS_GITHUB_WEB", "http://127.0.0.1:1");
    }

    void rateLimitLeavesTheFeed() {
        // App A has a new tag and the API is out of requests; app B has nothing new: B still checks fine from the
        // feed, also when only the 24 h guard wanted the API, and no API request goes out after the limit.
        TempHome h;
        FakeHttp srv;
        qputenv("FTPLUS_GITHUB_API", srv.base().toUtf8());
        qputenv("FTPLUS_GITHUB_WEB", srv.base().toUtf8());
        const QDateTime old = QDateTime::currentDateTimeUtc().addDays(-3);
        const QByteArray apiA = "/repos/o/a/releases?per_page=20", apiB = "/repos/o/b/releases?per_page=20";
        srv.route(apiA, oneRelease("v1", old), "\"a1\"");
        srv.route(apiB, oneRelease("v1", old), "\"b1\"");
        srv.route("/o/a/releases.atom", feed({{"v1", "2026-11-01T00:00:00Z"}}), "W/\"fa1\"");
        srv.route("/o/b/releases.atom", feed({{"v1", "2026-11-01T00:00:00Z"}}), "W/\"fb1\"");
        Engine e(Paths::fromEnvironment());
        for (const char* id : {"a", "b"}) {
            AppConfig c;
            c.id = id;
            c.url = QStringLiteral("https://github.com/o/") + id;
            e.store().putApp(c);
            QVERIFY(e.check(id, {}).ok);
        }
        srv.route("/o/a/releases.atom", feed({{"v2", "2026-12-03T00:00:00Z"}, {"v1", "2026-11-01T00:00:00Z"}}), "W/\"fa2\"");
        FakeRoute limited;
        limited.status = 403;
        limited.body = "{\"message\":\"API rate limit exceeded\"}";
        limited.headers = {{"X-RateLimit-Remaining", "0"},
                           {"X-RateLimit-Reset", QByteArray::number(QDateTime::currentSecsSinceEpoch() + 3600)}};
        srv.route(apiA, limited);
        const Outcome oa = e.check("a", {});
        QVERIFY(!oa.ok);
        QVERIFY(oa.rateLimited);
        QCOMPARE(countPath(srv, apiA), 2);
        const Outcome ob = e.check("b", {});
        QVERIFY2(ob.ok, qPrintable(ob.message));
        QCOMPARE(countPath(srv, apiB), 1);
        // B's API answer is now 2 days old (the 24 h guard wants the API), but the API is blocked until the reset:
        // the cached answer stands and no request is sent.
        const QString base = e.paths().httpCacheDir() + "/" +
            QString::fromLatin1(QCryptographicHash::hash((srv.base() + apiB).toUtf8(), QCryptographicHash::Sha1).toHex());
        QByteArray raw;
        QVERIFY(readFile(base + ".feed.json", raw));
        QJsonObject st = QJsonDocument::fromJson(raw).object();
        st["apiAt"] = QDateTime::currentDateTimeUtc().addDays(-2).toString(Qt::ISODate);
        QVERIFY(atomicWrite(base + ".feed.json", QJsonDocument(st).toJson()));
        const int before = srv.seen.size();
        QVERIFY(e.check("b", {}).ok);
        QVERIFY(e.check("a", {}).rateLimited);   // A again: blocked without a request
        for (int i = before; i < srv.seen.size(); ++i) QVERIFY2(!srv.seen[i].path.startsWith("/repos/"), srv.seen[i].path.constData());
        QCOMPARE(e.store().state("b").latestVersion, QString("1"));
        GitHub::clearRateLimitBlocks();
        qputenv("FTPLUS_GITHUB_API", "http://127.0.0.1:1");
        qputenv("FTPLUS_GITHUB_WEB", "http://127.0.0.1:1");
    }

    void etagTokenAndRateLimit() {
        TempHome h;
        FakeHttp srv;
        const QByteArray path = "/repos/simplysanatori/BaijiVR/releases?per_page=20";
        srv.route(path, fixture("github/simplysanatori__BaijiVR.releases.json"), "\"e1\"");
        srv.extraHeaders = {{"X-RateLimit-Remaining", "41"}, {"X-RateLimit-Reset", "1764800000"}};
        GitHub gh("tok", h.path() + "/cache", srv.base());
        int seenRemaining = -1;
        gh.onRateLimit = [&](int r, const QDateTime&) { seenRemaining = r; };
        QList<Release> out;
        FetchError err;
        QVERIFY2(gh.releases({"simplysanatori", "BaijiVR"}, out, &err), qPrintable(err.message));
        QCOMPARE(out.size(), 3);
        QCOMPARE(seenRemaining, 41);
        QCOMPARE(srv.seen.last().headers.value("authorization"), QByteArray("Bearer tok"));
        QVERIFY(srv.seen.last().headers.value("if-none-match").isEmpty());
        // Second time: conditional, 304, same data.
        out.clear();
        QVERIFY(gh.releases({"simplysanatori", "BaijiVR"}, out, &err));
        QCOMPARE(srv.seen.last().headers.value("if-none-match"), QByteArray("\"e1\""));
        QCOMPARE(out.size(), 3);

        // Downloads never carry the token.
        srv.route("/dl/file.bin", "hello");
        const HttpResponse d = http::download(QUrl(srv.base() + "/dl/file.bin"), h.path() + "/f.bin", {}, {}, nullptr);
        QVERIFY2(d.ok(), qPrintable(d.error));
        QVERIFY(!srv.seen.last().headers.contains("authorization"));

        // A redirect to another origin drops the token.
        FakeRoute redir;
        redir.status = 302;
        redir.headers = {{"Location", QStringLiteral("http://localhost:%1/moved").arg(srv.serverPort()).toUtf8()}};
        srv.route("/repos/o/r/releases?per_page=20", redir);
        srv.route("/moved", "[]");
        QVERIFY(gh.releases({"o", "r"}, out, &err));
        QCOMPARE(srv.seen.last().path, QByteArray("/moved"));
        QVERIFY(!srv.seen.last().headers.contains("authorization"));

        // Rate limited.
        FakeRoute limited;
        limited.status = 403;
        limited.body = "{\"message\":\"API rate limit exceeded\"}";
        srv.route("/repos/o/x/releases?per_page=20", limited);
        srv.extraHeaders = {{"X-RateLimit-Remaining", "0"}, {"X-RateLimit-Reset", "1764800000"}};
        QVERIFY(!gh.releases({"o", "x"}, out, &err));
        QVERIFY(err.rateLimited);
        QCOMPARE(seenRemaining, 0);
        QVERIFY(err.message.contains("rate limit"));
        // Not found.
        FetchError nf;
        srv.extraHeaders.clear();
        QVERIFY(!gh.releases({"o", "missing"}, out, &nf));
        QVERIFY(nf.notFound);

        // No token: no header.
        GitHub anon("", {}, srv.base());
        QVERIFY(anon.releases({"simplysanatori", "BaijiVR"}, out, &err));
        QVERIFY(!srv.seen.last().headers.contains("authorization"));
    }
};
QTEST_GUILESS_MAIN(TestGitHub)
#include "tst_github.moc"
