// GitLab and Forgejo: links, release mapping, finding the kind of a host, installs. Fake servers only.
#include "cli/cli.h"
#include "core/core.h"
#include "core/engine.h"
#include "core/jsonio.h"
#include "core/picker.h"
#include "core/sources/source.h"
#include "fakehttp.h"
#include "testutil.h"
#include <QSignalSpy>
#include <QtTest>
using namespace ftp;

static QByteArray tarGz(const QList<Member>& m) {
    QTemporaryDir d;
    makeArchive(d.path() + "/a.tar.gz", m);
    return readBytes(d.path() + "/a.tar.gz");
}

static QByteArray libApp(const QString& top) { return tarGz({{top + "/bin/tool", fakeAarch64Elf(), true}}); }

// A Forgejo/Gitea release (no digests), assets under /dl/ on the fake server.
static QJsonObject forgejoRelease(const QString& base, const QString& tag, const QList<FakeAsset>& assets) {
    QJsonArray as;
    for (const auto& a : assets)
        as.append(QJsonObject{{"name", a.name}, {"size", double(a.data.size())}, {"browser_download_url", base + "/dl/" + tag + "/" + a.name}});
    return QJsonObject{{"tag_name", tag}, {"name", "Tool " + tag}, {"draft", false}, {"prerelease", false},
                       {"created_at", "2026-12-01T10:00:00+02:00"}, {"published_at", "2026-12-01T10:00:00+02:00"},
                       {"body", "notes for " + tag}, {"assets", as}};
}

// A GitLab release: asset links plus the source archives it always lists.
static QJsonObject gitlabRelease(const QString& base, const QString& tag, const QList<FakeAsset>& assets, bool upcoming = false) {
    QJsonArray links;
    for (const auto& a : assets) {
        const QString u = base + "/dl/" + tag + "/" + a.name;
        links.append(QJsonObject{{"name", a.name}, {"url", u}, {"direct_asset_url", u}, {"link_type", "package"}});
    }
    QJsonArray src{QJsonObject{{"format", "zip"}, {"url", base + "/archive/tool-" + tag + ".zip"}},
                   QJsonObject{{"format", "tar.gz"}, {"url", base + "/archive/tool-" + tag + ".tar.gz"}}};
    return QJsonObject{{"tag_name", tag}, {"name", tag}, {"released_at", "2026-12-01T10:00:00.123Z"},
                       {"created_at", "2026-12-01T10:00:00.123Z"}, {"upcoming_release", upcoming},
                       {"description", "notes for " + tag}, {"assets", QJsonObject{{"count", links.size() + 2}, {"sources", src}, {"links", links}}}};
}

static void serve(FakeHttp& srv, const QByteArray& path, const QJsonArray& rels, const QString& tag, const QList<FakeAsset>& assets) {
    for (const auto& a : assets) srv.route(("/dl/" + tag + "/" + a.name).toUtf8(), a.data);
    srv.route(path, QJsonDocument(rels).toJson());
}

static int count(const FakeHttp& srv, const QByteArray& path) {
    int n = 0;
    for (const auto& r : srv.seen) n += r.path == path ? 1 : 0;
    return n;
}

static QPair<bool, QString> finish(JobId job, QSignalSpy& spy) {
    for (int i = 0; i < 200; ++i) {
        for (const auto& args : spy)
            if (args[0].value<JobId>() == job) return {args[1].toBool(), args[2].toString()};
        spy.wait(100);
    }
    return {false, "timeout"};
}

class TestSources : public QObject { Q_OBJECT
    QScopedPointer<TempHome> home;
    QScopedPointer<FakeHttp> srv;
    QScopedPointer<Engine> eng;

    QString H(const QString& rel) const { return home->path() + "/" + rel; }
    // Every request the fake saw: none may carry the GitHub token.
    void noToken(const FakeHttp& s) {
        for (const auto& r : s.seen) QVERIFY2(!r.headers.contains("authorization"), r.path.constData());
    }
    // Resolves a link and adds it the way Add App does (no Steam).
    AppConfig add(const QString& link) {
        const Result<ResolvedApp> r = eng->resolve(link, {});
        if (!r.ok()) qWarning() << r.error;
        AppConfig c = r.ok() ? r.value->config : AppConfig{};
        c.options.addToSteam = false;
        if (r.ok()) eng->store().putApp(c);
        return c;
    }

private slots:
    void init() {
        home.reset(new TempHome);
        srv.reset(new FakeHttp);
        qputenv("FTPLUS_HOST_BASE", ("codeberg.org=" + srv->base() + ",gitlab.com=" + srv->base() + ",*=http://127.0.0.1:1").toUtf8());
        qputenv("FTPLUS_GITHUB_TOKEN", "secret-token");
        eng.reset(new Engine(Paths::fromEnvironment()));
    }
    void cleanup() {
        eng.reset();
        srv.reset();
        home.reset();
        qunsetenv("FTPLUS_GITHUB_TOKEN");
        qputenv("FTPLUS_HOST_BASE", "*=http://127.0.0.1:1");
    }

    void parseLinks() {
        RepoRef r = sources::parse("https://codeberg.org/o/tool");
        QCOMPARE(r.kind, SourceKind::Forgejo);
        QCOMPARE(r.host, QString("codeberg.org"));
        QCOMPARE(r.slug(), QString("o/tool"));
        QCOMPARE(r.key(), QString("codeberg.org/o/tool"));
        QCOMPARE(r.url(), QString("https://codeberg.org/o/tool"));
        QCOMPARE(sources::parse("codeberg.org/o/tool/releases/tag/v1.0").slug(), QString("o/tool"));
        r = sources::parse("https://git.eden-emu.dev/eden-emu/eden.git");
        QCOMPARE(r.kind, SourceKind::Forgejo);
        QCOMPARE(r.slug(), QString("eden-emu/eden"));

        r = sources::parse("https://gitlab.com/grp/sub/tool/-/releases");
        QCOMPARE(r.kind, SourceKind::GitLab);
        QCOMPARE(r.owner, QString("grp/sub"));
        QCOMPARE(r.name, QString("tool"));
        QCOMPARE(r.url(), QString("https://gitlab.com/grp/sub/tool"));
        QCOMPARE(sources::parse("gitlab.com/g/p.git").slug(), QString("g/p"));
        QCOMPARE(sources::parse("https://gitlab.com/g/p?tab=readme#top").slug(), QString("g/p"));

        // A host it doesn't know: the whole path until the kind is known.
        r = sources::parse("https://forge.example/a/b/c");
        QCOMPARE(r.kind, SourceKind::Unknown);
        QCOMPARE(r.slug(), QString("a/b/c"));
        QCOMPARE(sources::withKind(r, SourceKind::Forgejo).slug(), QString("a/b"));
        QCOMPARE(sources::withKind(r, SourceKind::GitLab).slug(), QString("a/b/c"));
        AppConfig c;
        c.url = "https://forge.example/a/b";
        c.source = "forgejo";
        QCOMPARE(sources::repoOf(c).kind, SourceKind::Forgejo);
        // A known host keeps its kind; no other host becomes GitHub.
        QCOMPARE(sources::withKind(sources::parse("https://codeberg.org/o/r"), SourceKind::GitLab).kind, SourceKind::Forgejo);
        QCOMPARE(sources::withKind(r, SourceKind::GitHub).kind, SourceKind::Unknown);
        c.url = "https://codeberg.org/o/r";
        c.source = "github";
        QCOMPARE(sources::repoOf(c).key(), QString("codeberg.org/o/r"));

        // GitHub as before.
        r = sources::parse("https://github.com/o/r/releases");
        QCOMPARE(r.kind, SourceKind::GitHub);
        QCOMPARE(r.key(), QString("o/r"));
        QCOMPARE(sources::parse("o/r").url(), QString("https://github.com/o/r"));
        QCOMPARE(sources::parse("www.github.com/o/r").slug(), QString("o/r"));

        QVERIFY(!sources::parse("https://codeberg.org/o").valid());
        QVERIFY(!sources::parse("https://gitlab.com/a/../b").valid());
        QVERIFY(!sources::parse("a/b/c").valid());
        QVERIFY(!sources::parse("just words").valid());

        QCOMPARE(sources::baseUrl("codeberg.org"), srv->base());
        QCOMPARE(sources::baseUrl("other.example"), QString("http://127.0.0.1:1"));
        qputenv("FTPLUS_HOST_BASE", "");
        QCOMPARE(sources::baseUrl("codeberg.org"), QString("https://codeberg.org"));
    }

    // Recorded from git.eden-emu.dev (Forgejo): external assets, size 0, no digests, two aarch64 AppImages.
    void forgejoFixture() {
        const QList<Release> rels = sources::parseForgejo(fixture("forgejo/eden-emu__eden.releases.json"));
        QCOMPARE(rels.size(), 2);
        QCOMPARE(rels[0].tag, QString("v0.2.1"));
        QCOMPARE(rels[0].title, QString("Eden v0.2.1"));
        QVERIFY(rels[0].date.isValid());
        QCOMPARE(rels[0].date.toUTC().time().hour(), 17);   // +02:00
        QVERIFY(!rels[0].prerelease);
        QVERIFY(rels[0].assets.size() > 10);
        for (const auto& a : rels[0].assets) { QVERIFY(a.sha256.isEmpty()); QVERIFY(a.url.startsWith("https://")); }
        const picker::Pick p = picker::pick(rels, {});
        QVERIFY(p.release.has_value());
        QVERIFY(p.ambiguous);
        QCOMPARE(p.candidates.size(), 2);
        for (const auto& a : p.candidates) QVERIFY(a.name.contains("aarch64") && a.name.endsWith(".AppImage"));
    }

    // Recorded from gitlab.com (glab): asset links, source archives left out, one arm64 Linux tarball.
    void gitlabFixture() {
        const QList<Release> rels = sources::parseGitLab(fixture("gitlab/gitlab-org__cli.releases.json"));
        QCOMPARE(rels.size(), 2);
        QVERIFY(rels[0].tag.startsWith("v1."));
        QVERIFY(rels[0].date.isValid());
        QVERIFY(!rels[0].notes.isEmpty());
        for (const auto& a : rels[0].assets) {
            QVERIFY(!a.url.contains("/-/archive/"));
            QVERIFY(a.sha256.isEmpty());
        }
        const picker::Pick p = picker::pick(rels, {});
        QVERIFY(p.release.has_value());
        QVERIFY(!p.ambiguous);
        QVERIFY(p.asset()->name.endsWith("_linux_arm64.tar.gz"));
        QVERIFY(p.asset()->url.contains("/-/releases/"));   // direct_asset_url first
    }

    void gitlabMapping() {
        // Free-text link names take the file name from the URL; upcoming releases are not out yet.
        QJsonObject next = gitlabRelease("http://x", "v3", {{"t-linux-arm64.tar.gz", "x"}}, true);
        QJsonObject cur = gitlabRelease("http://x", "v2", {});
        QJsonObject links = cur["assets"].toObject();
        links["links"] = QJsonArray{QJsonObject{{"name", "Linux arm64 build"}, {"url", "http://x/files/t-2-linux-arm64.tar.gz"}},
                                    QJsonObject{{"name", "t-2-linux-arm64.AppImage"}, {"url", "http://x/jobs/5/artifacts/download"}}};
        cur["assets"] = links;
        const QList<Release> rels = sources::parseGitLab(QJsonDocument(QJsonArray{next, cur}).toJson());
        QCOMPARE(rels.size(), 1);
        QCOMPARE(rels[0].tag, QString("v2"));
        QCOMPARE(rels[0].assets.size(), 2);
        QCOMPARE(rels[0].assets[0].name, QString("t-2-linux-arm64.tar.gz"));
        QCOMPARE(rels[0].assets[0].url, QString("http://x/files/t-2-linux-arm64.tar.gz"));
        QCOMPARE(rels[0].assets[1].name, QString("t-2-linux-arm64.AppImage"));
    }

    void forgejoInstall() {
        const QList<FakeAsset> v1{{"tool-1.0.0-linux-arm64.tar.gz", libApp("tool-1.0.0")}, {"tool-1.0.0-windows-x64.zip", "x"}};
        serve(*srv, "/api/v1/repos/o/tool/releases?limit=20", {forgejoRelease(srv->base(), "v1.0.0", v1)}, "v1.0.0", v1);
        const Result<ResolvedApp> r = eng->resolve("https://codeberg.org/o/tool/releases", {});
        QVERIFY2(r.ok(), qPrintable(r.error));
        QCOMPARE(r.value->config.url, QString("https://codeberg.org/o/tool"));
        QCOMPARE(r.value->config.source, QString("forgejo"));
        QCOMPARE(r.value->config.author, QString("o"));
        QCOMPARE(r.value->latestVersion, QString("1.0.0"));
        QCOMPARE(r.value->assetName, QString("tool-1.0.0-linux-arm64.tar.gz"));
        QVERIFY(r.value->installable);
        add("https://codeberg.org/o/tool");
        QCOMPARE(eng->resolve("codeberg.org/o/tool", {}).error, QString("tool is already in the list"));

        const Outcome o = eng->install("tool", {}, {});
        QVERIFY2(o.ok, qPrintable(o.message));
        QVERIFY(o.message.contains("not verified"));
        const AppState st = eng->store().state("tool");
        QCOMPARE(st.installedVersion, QString("1.0.0"));
        QCOMPARE(st.kind, InstallKind::LibraryApp);
        QVERIFY(!st.verified);
        QVERIFY(QFileInfo(H("Applications/tool/current/bin/tool")).isExecutable());

        // A new release: the check finds it.
        const QList<FakeAsset> v2{{"tool-1.1.0-linux-arm64.tar.gz", libApp("tool-1.1.0")}};
        serve(*srv, "/api/v1/repos/o/tool/releases?limit=20",
              {forgejoRelease(srv->base(), "v1.1.0", v2), forgejoRelease(srv->base(), "v1.0.0", v1)}, "v1.1.0", v2);
        QVERIFY(eng->check("tool", {}).ok);
        QVERIFY(eng->store().state("tool").updateAvailable);
        QCOMPARE(eng->releases("tool").value->size(), 2);
        noToken(*srv);
    }

    void gitlabSubgroupInstall() {
        const QList<FakeAsset> v2{{"tool-2.0-linux-arm64.tar.gz", libApp("tool")}, {"tool-2.0-linux-amd64.tar.gz", "x"}};
        serve(*srv, "/api/v4/projects/grp%2Fsub%2Ftool/releases?per_page=20", {gitlabRelease(srv->base(), "v2.0", v2)}, "v2.0", v2);
        const AppConfig c = add("https://gitlab.com/grp/sub/tool/-/releases");
        QCOMPARE(c.id, QString("tool"));
        QCOMPARE(c.url, QString("https://gitlab.com/grp/sub/tool"));
        QCOMPARE(c.author, QString("grp/sub"));
        QCOMPARE(c.source, QString("gitlab"));
        QCOMPARE(count(*srv, "/api/v4/projects/grp%2Fsub%2Ftool/releases?per_page=20"), 1);
        const Outcome o = eng->install("tool", {}, {});
        QVERIFY2(o.ok, qPrintable(o.message));
        QCOMPARE(eng->store().state("tool").installedVersion, QString("2.0"));
        QCOMPARE(eng->store().state("tool").assetName, QString("tool-2.0-linux-arm64.tar.gz"));
        QVERIFY(QFileInfo(H("Applications/tool/current/bin/tool")).isExecutable());
        QCOMPARE(count(*srv, "/archive/tool-v2.0.zip") + count(*srv, "/archive/tool-v2.0.tar.gz"), 0);
        noToken(*srv);
    }

    void unknownHosts() {
        FakeHttp forge, lab, other;
        qputenv("FTPLUS_HOST_BASE", ("forge.example=" + forge.base() + ",lab.example=" + lab.base() + ",other.example=" + other.base() +
                                     ",codeberg.org=" + srv->base() + ",*=http://127.0.0.1:1").toUtf8());
        forge.route("/api/v1/version", "{\"version\":\"11.0.0+gitea-1.22.0\"}");
        const QList<FakeAsset> a{{"tool-1-linux-arm64.tar.gz", libApp("tool")}};
        serve(forge, "/api/v1/repos/o/tool/releases?limit=20", {forgejoRelease(forge.base(), "v1", a)}, "v1", a);
        AppConfig c = add("https://forge.example/o/tool/src/branch/main");
        QCOMPARE(c.url, QString("https://forge.example/o/tool"));
        QCOMPARE(c.source, QString("forgejo"));
        // Kept in the config: checks don't ask again.
        QCOMPARE(json::configFrom(json::toJson(c)).source, QString("forgejo"));
        QVERIFY(eng->check(c.id, {}).ok);
        QCOMPARE(count(forge, "/api/v1/version"), 1);

        // GitLab: /api/v1/version isn't Forgejo's (a sign-in page here), the project API answers.
        lab.route("/api/v1/version", "<html>sign in</html>");
        lab.route("/api/v4/projects/grp%2Fapp/releases?per_page=1", "[]");
        lab.route("/api/v4/projects/grp%2Fapp/releases?per_page=20", "[]");
        const Result<ResolvedApp> g = eng->resolve("https://lab.example/grp/app", {});
        QVERIFY2(g.ok(), qPrintable(g.error));
        QCOMPARE(g.value->config.source, QString("gitlab"));
        QVERIFY(!g.value->installable);
        lab.route("/api/v4/projects/grp%2Fnope/releases?per_page=1", FakeRoute{404, "{\"message\":\"404 Project Not Found\"}", {}, {}, false});
        QCOMPARE(eng->resolve("https://lab.example/grp/nope", {}).error, QString("there is no such repository on lab.example"));

        QCOMPARE(eng->resolve("https://codeberg.org/o/missing", {}).error, QString("there is no such repository on codeberg.org"));
        QCOMPARE(eng->resolve("https://other.example/o/r", {}).error, QString("other.example is not a GitHub, GitLab or Forgejo site"));
        QCOMPARE(eng->resolve("https://codeberg.org/o", {}).error, QString("not a GitHub, GitLab or Forgejo link"));
        noToken(forge);
        noToken(lab);
        noToken(*srv);
    }

    // Trust is per host: a trusted GitHub o/inst says nothing about codeberg.org/o/inst.
    void trustIsPerHost() {
        const QByteArray inst = tarGz({{"install.sh", "#!/bin/bash\nexit 0\n", true}});
        const QList<FakeAsset> a{{"inst-linux-arm64.tar.gz", inst}};
        serve(*srv, "/api/v1/repos/o/inst/releases?limit=20", {forgejoRelease(srv->base(), "v1", a)}, "v1", a);
        add("https://codeberg.org/o/inst");
        eng->store().setTrusted("o/inst", true);
        QList<QVariantMap> asked;
        JobContext ctx;
        ctx.confirm = [&](ConfirmKind k, const QVariantMap& d) { if (k == ConfirmKind::TrustInstaller) asked << d; return QString("no"); };
        const Outcome o = eng->install("inst", {}, ctx);
        QVERIFY(o.skipped);
        QCOMPARE(asked.size(), 1);
        QCOMPARE(asked[0]["repo"].toString(), QString("codeberg.org/o/inst"));
    }

    void cliAndExport() {
        const QList<FakeAsset> a{{"tool-1-linux-arm64.tar.gz", libApp("tool")}};
        serve(*srv, "/api/v1/repos/o/tool/releases?limit=20", {forgejoRelease(srv->base(), "v1", a)}, "v1", a);
        // A GitHub o/tool is another app.
        srv->route("/repos/o/tool/releases?per_page=20", "[]");
        qputenv("FTPLUS_GITHUB_API", srv->base().toUtf8());
        Core core;
        QCOMPARE(runCli(core, {"--add", "o/tool"}), 0);
        QCOMPARE(core.apps().size(), 1);
        QCOMPARE(runCli(core, {"--add", "https://codeberg.org/o/tool"}), 0);
        QCOMPARE(core.apps().size(), 2);
        QCOMPARE(core.apps()[1].id, QString("tool-2"));
        QCOMPARE(core.apps()[1].source, QString("forgejo"));
        QCOMPARE(runCli(core, {"--add", "codeberg.org/o/tool/releases"}), 0);   // already there
        QCOMPARE(runCli(core, {"--add", "https://github.com/o/tool"}), 0);      // already there
        QCOMPARE(core.apps().size(), 2);
        QCOMPARE(runCli(core, {"--install", "https://codeberg.org/o/tool"}), 0);
        QCOMPARE(core.state("tool-2").installedVersion, QString("1"));
        QVERIFY(core.state("tool").installedVersion.isEmpty());
        const QByteArray exported = core.exportJson();
        QVERIFY(exported.contains("\"source\": \"forgejo\""));
        core.waitForIdle();
        Engine other(Paths::fromEnvironment());
        QCOMPARE(other.importJson(exported).updated, 2);
        // The token went to the fake GitHub API only.
        for (const auto& r : srv->seen)
            QVERIFY2(r.path.startsWith("/repos/") || !r.headers.contains("authorization"), r.path.constData());
        qputenv("FTPLUS_GITHUB_API", "http://127.0.0.1:1");
    }
};

QTEST_GUILESS_MAIN(TestSources)
#include "tst_sources.moc"
