#include "core/engine.h"
#include "core/http.h"
#include "core/picker.h"
#include "core/sources/github.h"
#include "fakehttp.h"
#include "testutil.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QtTest>
using namespace ftp;

static QList<Release> rel(const char* slug) {
    QString f = QString(slug).replace('/', "__") + ".releases.json";
    return GitHub::parseReleases(fixture("github/" + f));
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
        QVERIFY(e.store().app("mkw")->options.trackOnly);
        QCOMPARE(e.store().app("framecorder")->options.note, QString("updates itself (its framecorder-update timer)"));
        QCOMPARE(e.store().app("frameplayerx")->options.installerPath, QString("~/.local/share/frameplayerx-art/frametanium-install.sh"));
        QCOMPARE(e.store().app("frameyap")->options.versionFile, QString("~/.local/share/frameyap/current"));
        QVERIFY(!e.store().app("azahar")->options.addToSteam);
        QVERIFY(e.store().isTrusted("simplysanatori/AzaharVR"));
        QCOMPARE(e.store().state("kartframe").installedVersion, QString("1.0.0"));
        QCOMPARE(e.store().state("savagewind").installPath, h.path() + "/Applications/SavageWind/Savage_Wind-aarch64.AppImage");
        QCOMPARE(qint64(e.store().extra("savagewind")["mtime"].toDouble()), qint64(1764500000500));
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
