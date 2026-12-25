// Discover (our catalog + awesome-steam-frame) and SteamGridDB art.
#include "core/art/sgdb.h"
#include "core/catalog/catalog.h"
#include "core/engine.h"
#include "core/steam/cefsteam.h"
#include "fakecef.h"
#include "fakehttp.h"
#include "testutil.h"
#include <QtTest>
using namespace ftp;

static const QByteArray kPng("\x89PNG\r\n\x1a\nimg", 11);

class TestCatalog : public QObject { Q_OBJECT
private slots:
    void builtInCatalog() {
        const auto own = catalog::builtIn();
        QCOMPARE(own.size(), 28);
        QVERIFY(catalog::trustedByCatalog("simplysanatori/AzaharVR"));
        QVERIFY(catalog::trustedByCatalog("simplysanatori/BaijiVRPlus"));
        QVERIFY(catalog::trustedByCatalog("simplysanatori/BaijiVR"));   // its old name
        // Every one of ours has a line for Discover; nothing is track only for "updates itself".
        for (const auto& e : own) {
            if (e.entry.config.author == "simplysanatori") QVERIFY2(!e.entry.description.isEmpty(), qPrintable(e.entry.config.id));
            QVERIFY2(!e.entry.config.options.note.contains("itself"), qPrintable(e.entry.config.id));
        }
        QVERIFY(catalog::hiddenByCatalog().contains("ajbeavers/moonlight-android-xr-steam-frame"));
        QVERIFY(catalog::trustedByCatalog("SimplySanatori/kartframe"));
        QVERIFY(!catalog::trustedByCatalog("DaVarga/bs-manager"));
        for (const auto& e : own) {
            QVERIFY(!e.entry.config.id.isEmpty());
            QVERIFY(!e.entry.section.isEmpty());
            QVERIFY(e.entry.config.options.installerPath.isEmpty());   // nothing from one person's machine
        }
    }

    void parseAwesome() {
        const auto list = catalog::parseAwesome(fixture("awesome/README.md"));
        QHash<QString, CatalogEntry> by;
        for (const auto& e : list) by.insert(e.config.url, e);
        QVERIFY(list.size() > 30);
        QVERIFY(by.contains("https://github.com/FEX-Emu/FEX"));
        QCOMPARE(by["https://github.com/FEX-Emu/FEX"].section, QString("Emulation Layers"));
        QCOMPARE(by["https://github.com/RxVreality/UTMTFTM"].section, QString("Calibration"));
        QVERIFY(by.contains("https://github.com/hyblocker/OpenVR-SpaceCalibrator"));   // store link with a [Source]
        QCOMPARE(by["https://github.com/hyblocker/OpenVR-SpaceCalibrator"].config.name, QString("Space Calibrator"));
        QCOMPARE(by["https://github.com/baketnk/frame-yap"].section, QString("Voice Control"));
        QVERIFY(!by["https://github.com/baketnk/frame-yap"].description.isEmpty());
        for (const auto& e : list) {
            QVERIFY2(!e.config.url.contains("SteamVR-for-Linux"), "guides are skipped");
            QVERIFY(e.section != "Cases" && e.section != "Prescription Lenses");
            QVERIFY(!e.description.contains("]("));
            QCOMPARE(e.origin, QString("awesome-steam-frame"));
        }
    }

    void mergedCatalog() {
        TempHome home;
        FakeHttp srv;
        qputenv("FTPLUS_AWESOME_URL", (srv.base() + "/README.md").toUtf8());
        qputenv("FTPLUS_GITHUB_API", srv.base().toUtf8());
        srv.route("/README.md", fixture("awesome/README.md"), "\"r1\"");
        Engine eng(Paths::fromEnvironment());
        auto r = eng.catalog(false);
        QVERIFY2(r.ok(), qPrintable(r.error));
        QHash<QString, CatalogEntry> by;
        for (const auto& e : *r.value) by.insert(e.config.id, e);
        // Ours first, and the README's text fills our empty descriptions (Azahar through its old name).
        QCOMPARE(r.value->first().origin, QString("catalog"));
        QVERIFY(by["azahar"].description.contains("3DS"));
        QVERIFY(by["frameyap"].description.contains("voice"));
        QCOMPARE(by["frameyap"].origin, QString("catalog"));
        QVERIFY(by["openframe"].description.contains("Halo"));
        QVERIFY(by.contains("psxr"));
        QVERIFY(by.contains("botovr") && !by.contains("baiji"));   // replaced: only shown to people who have it
        QVERIFY(by["fex"].origin == "awesome-steam-frame" && !by["fex"].checked);
        // A superseded build never shows.
        for (const auto& e : *r.value) QVERIFY(!e.config.url.contains("moonlight-android-xr-steam-frame"));
        QCOMPARE(by["moonlight"].description, QString("Stream games and your desktop from your PC to a virtual screen"));
        // Ids stay unique (two FrameTop forks).
        QSet<QString> ids;
        for (const auto& e : *r.value) { QVERIFY2(!ids.contains(e.config.id), qPrintable(e.config.id)); ids.insert(e.config.id); }
        // Cached: no request without refresh; refresh is conditional.
        const int n = srv.seen.size();
        QVERIFY(eng.catalog(false).ok());
        QCOMPARE(srv.seen.size(), n);
        QVERIFY(eng.catalog(true).ok());
        QCOMPARE(srv.seen.last().headers.value("if-none-match"), QByteArray("\"r1\""));
        // A resolve records whether it has a Frame download; "added" follows the list.
        srv.route("/repos/FEX-Emu/FEX/releases?per_page=20", QJsonDocument(QJsonArray{releaseJson(srv.base(), "v1", {{"fex-x86_64.tar.gz", "x"}})}).toJson());
        QVERIFY(eng.resolve("https://github.com/FEX-Emu/FEX", AppOptions{}).ok());
        AppConfig kart;
        kart.id = "kartframe";
        kart.url = "https://github.com/simplysanatori/KartFrame";
        eng.store().putApp(kart);
        r = eng.catalog(false);
        for (const auto& e : *r.value) by.insert(e.config.id, e);
        QVERIFY(by["fex"].checked);
        QVERIFY(!by["fex"].installable);
        QVERIFY(by["kartframe"].added);
        // Added as track only, then the repo gets a Frame download: a check records it for Discover.
        AppConfig fex;
        fex.id = "fex";
        fex.url = "https://github.com/FEX-Emu/FEX";
        fex.options.trackOnly = true;
        fex.options.kind = InstallKind::TrackOnly;
        eng.store().putApp(fex);
        srv.route("/repos/FEX-Emu/FEX/releases?per_page=20",
                  QJsonDocument(QJsonArray{releaseJson(srv.base(), "v2", {{"fex-linux-arm64.tar.gz", "x"}})}).toJson());
        QVERIFY(eng.check("fex", {}).ok);
        r = eng.catalog(false);
        for (const auto& e : *r.value) by.insert(e.config.id, e);
        QVERIFY(by["fex"].checked);
        QVERIFY(by["fex"].installable);
        QVERIFY(by["fex"].added);
        qunsetenv("FTPLUS_AWESOME_URL");
    }

    void githubFinds() {
        TempHome home;
        FakeHttp srv;
        qputenv("FTPLUS_AWESOME_URL", (srv.base() + "/README.md").toUtf8());
        qputenv("FTPLUS_GITHUB_API", srv.base().toUtf8());
        srv.route("/README.md", "# Awesome\n");
        Engine eng(Paths::fromEnvironment());
        // Out of requests (no token): nothing lost, nothing found, the list still loads.
        eng.discoverMore(false);
        QVERIFY(!srv.seen.isEmpty());
        QVERIFY(eng.catalog(false).ok());

        const auto repo = [](const QString& slug, int stars, bool fork = false) {
            return QJsonObject{{"full_name", slug}, {"description", "About " + slug}, {"stargazers_count", stars}, {"fork", fork},
                               {"archived", false}, {"private", false}, {"pushed_at", "2026-12-01T10:00:00Z"}};
        };
        const QJsonArray items{repo("a/good", 9), repo("a/nofile", 50), repo("a/pcmod", 40), repo("a/fork", 99, true)};
        const QByteArray body = QJsonDocument(QJsonObject{{"total_count", 4}, {"items", items}}).toJson();
        // Whatever the five searches ask: answer them all the same.
        srv.seen.clear();
        eng.discoverMore(true);
        QVERIFY(!srv.seen.isEmpty());
        for (int i = 0; i < 6; ++i) {
            const QByteArray last = srv.seen.last().path;
            if (!last.startsWith("/search/repositories")) break;
            srv.route(last, body);
            if (i == 0) {
                srv.route("/repos/a/good/releases?per_page=20", QJsonDocument(QJsonArray{releaseJson(srv.base(), "v1", {{"good-linux-arm64.tar.gz", "x"}})}).toJson());
                srv.route("/repos/a/pcmod/releases?per_page=20", QJsonDocument(QJsonArray{releaseJson(srv.base(), "v1", {{"pcmod.zip", "x"}})}).toJson());
                srv.route("/repos/a/nofile/releases?per_page=20", "[]");
            }
            eng.discoverMore(true);
        }
        const auto r = eng.catalog(false);
        QVERIFY(r.ok());
        QStringList github;
        for (const auto& e : *r.value) if (e.origin == "github") {
            github << e.config.url;
            QVERIFY(e.installable);
            QCOMPARE(e.stars, 9);
        }
        QCOMPARE(github, QStringList{"https://github.com/a/good"});   // not the fork, the empty one or the one that doesn't name the Frame
        qunsetenv("FTPLUS_AWESOME_URL");
    }

    void awesomeListIsRefetched() {
        TempHome home;
        FakeHttp srv;
        qputenv("FTPLUS_AWESOME_URL", (srv.base() + "/README.md").toUtf8());
        srv.route("/README.md", fixture("awesome/README.md"), "\"r1\"");
        Engine eng(Paths::fromEnvironment());
        QVERIFY(eng.catalog(false).ok());
        const int n = srv.seen.size();
        const QString marker = eng.paths().cacheDir + "/awesome-steam-frame.md.checked";
        QVERIFY(QFile::exists(marker));
        QFile f(marker);
        QVERIFY(f.open(QIODevice::ReadWrite));
        QVERIFY(f.setFileTime(QDateTime::currentDateTime().addDays(-1), QFileDevice::FileModificationTime));
        f.close();
        QVERIFY(eng.catalog(false).ok());
        QCOMPARE(srv.seen.size(), n + 1);
        QVERIFY(eng.catalog(false).ok());
        QCOMPARE(srv.seen.size(), n + 1);
        qunsetenv("FTPLUS_AWESOME_URL");
    }

    void sureArtMatch() {
        QVERIFY(SteamGridDb::sureMatch("chromium-webxr-steam-frame", "Chromium"));
        QVERIFY(!SteamGridDb::sureMatch("chromium-webxr-steam-frame", "Chromium Man Clicker"));
        QVERIFY(SteamGridDb::sureMatch("Chromium WebXR", "Chromium (browser)"));
        QVERIFY(!SteamGridDb::sureMatch("Chromium WebXR", "Ungoogled Chromium (Program)"));
        QVERIFY(SteamGridDb::sureMatch("Super Mario Galaxy VR", "Super Mario Galaxy"));
        QVERIFY(!SteamGridDb::sureMatch("Moonlight XR for Frame", "VR"));
        QVERIFY(SteamGridDb::sureMatch("BSManager", "BSManager"));
    }

    void sgdbSearchAndAutoArt() {
        TempHome home;
        FakeHttp srv;
        qputenv("FTPLUS_SGDB_API", srv.base().toUtf8());
        qputenv("FTPLUS_GITHUB_API", srv.base().toUtf8());
        writeText(home.path() + "/.config/steamgriddb/api_key", "sgkey\n");
        srv.route("/search/autocomplete/Tool", R"({"success":true,"data":[{"id":42,"name":"Tool"}]})");
        auto artJson = [&](const QString& name) {
            return QStringLiteral(R"({"success":true,"data":[
                {"id":1,"url":"%1/art/%2.webp","thumb":"t","mime":"image/webp","nsfw":false,"humor":false},
                {"id":2,"url":"%1/art/%2-nsfw.png","mime":"image/png","nsfw":true,"humor":false},
                {"id":3,"url":"%1/art/%2.png","thumb":"%1/art/%2-thumb.png","mime":"image/png","nsfw":false,"humor":false,"author":{"name":"someone"}}]})")
                .arg(srv.base(), name).toUtf8();
        };
        for (ArtKind k : {ArtKind::Portrait, ArtKind::Wide, ArtKind::Hero, ArtKind::Logo, ArtKind::Icon}) {
            const QString n = QString::number(int(k));
            srv.route(SteamGridDb::pathFor(42, k).toUtf8(), artJson(n));
            srv.route(("/art/" + n + ".png").toUtf8(), kPng);
        }
        QVERIFY(SteamGridDb::pathFor(42, ArtKind::Hero).contains("nsfw=false&humor=false"));

        FakeCef fake;
        CefSteam steam(fake.port, 0);
        Engine eng(Paths::fromEnvironment());
        eng.setSteam(&steam);
        QTemporaryDir d;
        makeArchive(d.path() + "/a.tar.gz", {{"tool/bin/tool", fakeAarch64Elf(), true}});
        const QByteArray tar = readBytes(d.path() + "/a.tar.gz");
        srv.route("/repos/o/tool/releases?per_page=20", QJsonDocument(QJsonArray{releaseJson(srv.base(), "v1", {{"tool-linux-arm64.tar.gz", tar}})}).toJson());
        srv.route("/dl/v1/tool-linux-arm64.tar.gz", tar);
        AppConfig c;
        c.id = "tool";
        c.name = "Tool";
        c.url = "https://github.com/o/tool";
        eng.store().putApp(c);

        // Search filters to PNG/JPEG without nsfw.
        const auto found = eng.searchArt("tool", ArtKind::Hero);
        QVERIFY2(found.ok(), qPrintable(found.error));
        QCOMPARE(found.value->size(), 1);
        QCOMPARE(found.value->first().id, QString("3"));
        QCOMPARE(found.value->first().author, QString("someone"));
        QCOMPARE(eng.store().extra("tool")["sgdbGame"].toInt(), 42);
        for (const auto& s : srv.seen)
            if (s.path.startsWith("/search") || s.path.startsWith("/heroes")) QCOMPARE(s.headers.value("authorization"), QByteArray("Bearer sgkey"));

        // Install: Steam entry, then the top art of each kind.
        const Outcome o = eng.install("tool", {}, JobContext{});
        QVERIFY2(o.ok, qPrintable(o.message));
        for (const auto& s : srv.seen)
            if (s.path.startsWith("/art/")) QVERIFY(!s.headers.contains("authorization"));
        const SteamAppId id = *eng.store().state("tool").steamAppId;
        {
            QMutexLocker l(&fake.m);
            QCOMPARE(fake.art[id].size(), 4);
            QCOMPARE(fake.shortcuts[id].icon, eng.paths().iconsDir() + "/tool.png");
        }
        QVERIFY(eng.store().extra("tool")["artDone"].toBool());
        qunsetenv("FTPLUS_SGDB_API");
    }
};

QTEST_GUILESS_MAIN(TestCatalog)
#include "tst_catalog.moc"
