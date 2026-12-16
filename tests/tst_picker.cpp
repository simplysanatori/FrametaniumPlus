// The default pick on real release lists (names, tags and dates only), plus the rules they led to.
#include "core/picker.h"
#include "core/version.h"
#include "testutil.h"
#include <QtTest>
using namespace ftp;

static Release rel(const QString& tag, const QStringList& files, bool pre = false) {
    Release r;
    r.tag = tag;
    r.prerelease = pre;
    for (const auto& f : files) { Asset a; a.name = f; r.assets << a; }
    return r;
}
static QString picked(const picker::Pick& p) { return p.asset() ? p.asset()->name : p.ambiguous ? QString("ask") : QString("none"); }

class TestPicker : public QObject { Q_OBJECT
private slots:
    void realReleases_data() {
        QTest::addColumn<QJsonObject>("repo");
        for (const auto& v : QJsonDocument::fromJson(fixture("github/real-picks.json")).array())
            QTest::newRow(qPrintable(v.toObject()["repo"].toString())) << v.toObject();
    }
    void realReleases() {
        QFETCH(QJsonObject, repo);
        QList<Release> rels;
        for (const auto& v : repo["releases"].toArray()) {
            const QJsonObject o = v.toObject();
            QStringList files;
            for (const auto& a : o["assets"].toArray()) files << a.toObject()["name"].toString();
            rels << rel(o["tag_name"].toString(), files, o["prerelease"].toBool());
        }
        AppOptions any;   // pre-releases only where a repo has nothing else, like the lookup does
        any.includePrereleases = std::all_of(rels.begin(), rels.end(), [](const Release& r) { return r.prerelease; });
        const picker::Pick p = picker::pick(rels, any);
        QStringList want, got;
        for (const auto& f : repo["files"].toArray()) want << f.toString();
        const QString expect = repo["expect"].toString();
        if (expect == "none") { QVERIFY2(!p.release, qPrintable(picked(p))); return; }
        QVERIFY(p.release);
        QCOMPARE(p.ambiguous, expect == "ask");
        if (expect == "pick") got << p.asset()->name;
        else for (const Asset& a : p.candidates) if (want.contains(a.name)) got << a.name;
        want.sort(); got.sort();
        QCOMPARE(got, want);
    }

    void neverForTheFrame_data() {
        QTest::addColumn<QString>("name");
        for (const char* n : {"app-winarm64.zip", "app-quest-arm64.zip", "app-PCVR.zip", "ThirdPartySources.tar.gz", "app-guide.zip",
                              "app-linux-x86_64.tar.gz", "app-macos-arm64.dmg"})
            QTest::newRow(n) << QString(n);
    }
    void neverForTheFrame() { QFETCH(QString, name); QVERIFY(picker::assetScore(name) < 0); }

    void sameBuildTwiceIsNoQuestion() {
        const auto p = picker::pick({rel("v1.2.0", {"App-1.2.0-aarch64.AppImage", "App-1.2.0-aarch64.tar.gz"})}, AppOptions{});
        QCOMPARE(picked(p), QString("App-1.2.0-aarch64.AppImage"));
    }
    void updateKeepsTheBuild() {
        const auto r = rel("v2", {"tool-fast-aarch64.tar.gz", "tool-small-aarch64.tar.gz"});
        QCOMPARE(picked(picker::pick({r}, AppOptions{})), QString("ask"));
        QCOMPARE(picked(picker::pick({r}, AppOptions{}, {}, true, "tool-small-aarch64.tar.gz")), QString("tool-small-aarch64.tar.gz"));
    }
    void numberedTags_data() {
        QTest::addColumn<QString>("newer");
        QTest::addColumn<QString>("older");
        QTest::newRow("prefix") << "frame-v0.1.10" << "frame-v0.1.9";
        QTest::newRow("build") << "build-325" << "build-99";
        QTest::newRow("letter") << "r39" << "r8";
    }
    void numberedTags() {
        QFETCH(QString, newer);
        QFETCH(QString, older);
        QVERIFY(version::newer(newer, older));
        QVERIFY(!version::newer(older, newer));
        QVERIFY(!version::newer(newer, newer));
    }
};
QTEST_GUILESS_MAIN(TestPicker)
#include "tst_picker.moc"
