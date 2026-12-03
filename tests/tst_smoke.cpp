#include <QtTest>
#include "core/types.h"
class Smoke : public QObject { Q_OBJECT
private slots:
    void appIdFitsAboveTwoToThe31() { ftp::SteamAppId id = 3079992794u; QCOMPARE(id, 3079992794u); }
};
QTEST_MAIN(Smoke)
#include "tst_smoke.moc"
