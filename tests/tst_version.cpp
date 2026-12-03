#include "core/version.h"
#include <QtTest>
using namespace ftp;

class TestVersion : public QObject { Q_OBJECT
private slots:
    void ordered_data() {
        QTest::addColumn<QString>("a");
        QTest::addColumn<QString>("b");
        QTest::addColumn<int>("cmp");
        QTest::newRow("patch") << "v1.4.2" << "1.4.1" << 1;
        QTest::newRow("minor-num") << "1.10.0" << "1.9.9" << 1;
        QTest::newRow("same-v") << "v1.0" << "1.0.0" << 0;
        QTest::newRow("release-beats-pre") << "1.0.0" << "1.0.0-beta.1" << 1;
        QTest::newRow("beta-order") << "1.0.0-beta.2" << "1.0.0-beta.10" << -1;
        QTest::newRow("alpha-beta") << "0.6.0-alpha.6" << "0.7.0-beta.1" << -1;
        QTest::newRow("frame-suffix") << "1.6.0-frame.10" << "1.6.0-frame.9" << 1;
        QTest::newRow("build-meta") << "1.2.3+abc" << "1.2.3" << 0;
        QTest::newRow("long-number") << "0.1.202611032013" << "0.1.202610050210" << 1;
        QTest::newRow("dev-vs-base") << "1.4.2-115-gaad5eb6e5" << "1.4.2" << 0;
        QTest::newRow("dev-vs-newer") << "1.4.2-115-gaad5eb6e5" << "1.4.3" << -1;
        QTest::newRow("dev-pre-base") << "0.9.2-beta-3-gabcdef1" << "0.9.2-beta" << 0;
    }
    void ordered() {
        QFETCH(QString, a);
        QFETCH(QString, b);
        QFETCH(int, cmp);
        QCOMPARE(version::compare(a, b), cmp);
        QCOMPARE(version::compare(b, a), -cmp);
    }
    void dev() {
        QVERIFY(version::isDevBuild("1.4.2-115-gaad5eb6e5"));
        QVERIFY(version::isDevBuild("v1.3.0-356-gcc1cfa263"));
        QVERIFY(!version::isDevBuild("1.4.2"));
        QVERIFY(!version::isDevBuild("1.0.0-beta.1"));
        QCOMPARE(version::devBase("0.9.2-beta-3-gabcdef1"), QString("0.9.2-beta"));
        QCOMPARE(version::normalize(" v2.0.1 "), QString("2.0.1"));
    }
};
QTEST_GUILESS_MAIN(TestVersion)
#include "tst_version.moc"
