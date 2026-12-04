#include "core/fileutil.h"
#include "core/paths.h"
#include "core/store.h"
#include "testutil.h"
#include <QtTest>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
using namespace ftp;

class TestStore : public QObject { Q_OBJECT
private slots:
    void pathsFollowFtplusHome() {
        TempHome h;
        const Paths p = Paths::fromEnvironment();
        QCOMPARE(p.configDir, h.path() + "/.config/frametanium-plus");
        QCOMPARE(p.stateFile(), h.path() + "/.local/share/frametanium-plus/state.json");
        QCOMPARE(p.lockFile(), h.path() + "/.local/share/frametanium-plus/lock");
        QCOMPARE(p.expand("~/Games/x"), h.path() + "/Games/x");
        QCOMPARE(p.contract(h.path() + "/a"), QString("~/a"));
    }
    void atomicWriteReplaces() {
        QTemporaryDir d;
        const QString f = d.path() + "/sub/a.json";
        QVERIFY(atomicWrite(f, "one"));
        QVERIFY(atomicWrite(f, "two"));
        QByteArray b;
        QVERIFY(readFile(f, b));
        QCOMPARE(b, QByteArray("two"));
        QCOMPARE(QDir(d.path() + "/sub").entryList(QDir::Files | QDir::Hidden).size(), 1);   // no temp left
    }
    void appsAndSettings() {
        TempHome h;
        Store s(Paths::fromEnvironment());
        AppConfig a;
        a.id = "kartframe";
        a.name = "KartFrame";
        a.url = "https://github.com/simplysanatori/KartFrame";
        a.options.processes = {"kartframe"};
        a.options.kind = InstallKind::Installer;
        QVERIFY(s.putApp(a));
        a.name = "KartFrame 2";
        QVERIFY(s.putApp(a));
        QCOMPARE(s.apps().size(), 1);
        QCOMPARE(s.app("kartframe")->name, QString("KartFrame 2"));
        QCOMPARE(s.app("kartframe")->options.kind, InstallKind::Installer);
        QCOMPARE(s.uniqueId("KartFrame"), QString("kartframe-2"));
        QCOMPARE(s.uniqueId("Moon Light!"), QString("moon-light"));
        QVERIFY(s.removeApp("kartframe"));
        QVERIFY(s.apps().isEmpty());

        Settings st = s.settings();
        QVERIFY(!st.hasGithubToken);
        st.textScale = 1.25;
        st.theme = "light";
        QVERIFY(s.putSettings(st));
        QCOMPARE(s.settings().textScale, 1.25);
        QCOMPARE(s.settings().theme, QString("light"));
    }
    void secretsAreMode600() {
        TempHome h;
        Store s(Paths::fromEnvironment());
        QVERIFY(s.setGithubToken("github_pat_x"));
        QCOMPARE(s.githubToken(), QString("github_pat_x"));
        QVERIFY(s.settings().hasGithubToken);
        struct stat sb;
        QCOMPARE(::stat(QFile::encodeName(s.paths().githubTokenFile()).constData(), &sb), 0);
        QCOMPARE(int(sb.st_mode & 0777), 0600);
        QVERIFY(!QFile(s.paths().settingsFile()).exists() || !readAll(s.paths().settingsFile()).contains("github_pat_x"));
        QVERIFY(s.setGithubToken(""));
        QVERIFY(s.githubToken().isEmpty());
        // SteamGridDB key falls back to ~/.config/steamgriddb/api_key
        writeText(h.path() + "/.config/steamgriddb/api_key", "sgdbkey\n");
        QCOMPARE(s.steamGridDbKey(), QString("sgdbkey"));
        QVERIFY(s.setSteamGridDbKey("own"));
        QCOMPARE(s.steamGridDbKey(), QString("own"));
    }
    void stateAndTrust() {
        TempHome h;
        Store s(Paths::fromEnvironment());
        QVERIFY(s.updateState("a", [](AppState& st) { st.installedVersion = "1.0"; st.steamAppId = 3079992794u; }));
        QVERIFY(s.updateState("b", [](AppState& st) { st.installedVersion = "2.0"; }));
        QCOMPARE(s.state("a").installedVersion, QString("1.0"));
        QCOMPARE(*s.state("a").steamAppId, 3079992794u);   // above 2^31 survives JSON
        QCOMPARE(s.states().size(), 2);
        QVERIFY(s.updateExtra("a", [](QJsonObject& e) { e["mtime"] = 5.0; }));
        QCOMPARE(s.extra("a")["mtime"].toDouble(), 5.0);
        QCOMPARE(s.state("b").installedVersion, QString("2.0"));   // other entries untouched
        for (InstallKind k : {InstallKind::Android, InstallKind::Windows}) {
            QVERIFY(s.updateState("b", [k](AppState& st) { st.kind = k; }));
            QCOMPARE(Store(Paths::fromEnvironment()).state("b").kind, k);   // read back from the file
        }
        QVERIFY(!s.isTrusted("Owner/Repo"));
        QVERIFY(s.setTrusted("Owner/Repo", true));
        QVERIFY(s.isTrusted("owner/repo"));
        QVERIFY(s.removeState("a"));
        QVERIFY(s.state("a").installedVersion.isEmpty());
        QVERIFY(s.extra("a").isEmpty());
    }
    void lockBlocksOtherHolders() {
        TempHome h;
        const QString lock = Paths::fromEnvironment().lockFile();
        {
            StoreLock::Hold hold(lock);
            QVERIFY(hold.ok());
            // A second open file description (another process would have one) cannot take it.
            int fd = ::open(QFile::encodeName(lock).constData(), O_RDWR);
            QVERIFY(fd >= 0);
            QCOMPARE(::flock(fd, LOCK_EX | LOCK_NB), -1);
            // Nested sections in this process still work.
            { StoreLock::Section sec(lock); }
            ::close(fd);
        }
        int fd = ::open(QFile::encodeName(lock).constData(), O_RDWR);
        QCOMPARE(::flock(fd, LOCK_EX | LOCK_NB), 0);
        // Now we hold it like another process would: acquire gives up when asked to.
        bool waited = false;
        QVERIFY(!StoreLock::acquire(lock, [] { return false; }, [&] { waited = true; }));
        QVERIFY(waited);
        ::close(fd);
    }

private:
    static QByteArray readAll(const QString& p) { QByteArray b; readFile(p, b); return b; }
};
QTEST_GUILESS_MAIN(TestStore)
#include "tst_store.moc"
