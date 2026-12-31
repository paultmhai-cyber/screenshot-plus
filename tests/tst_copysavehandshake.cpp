// SPDX-License-Identifier: GPL-3.0-or-later
// Screenshot+: Copy+Save arm expiry.

#include "utils/copysavehandshake.h"

#include <QTest>

using namespace CopySaveHandshake;

class TestCopySaveHandshake : public QObject
{
    Q_OBJECT
private slots:
    void freshArmNotExpired()
    {
        QVERIFY(!armExpired(true, 0));
        QVERIFY(!armExpired(true, kArmExpiryMs));
    }

    void staleArmExpired()
    {
        QVERIFY(armExpired(true, kArmExpiryMs + 1));
        QVERIFY(armExpired(true, 10 * kArmExpiryMs));
    }

    void noArmNeverExpired()
    {
        QVERIFY(!armExpired(false, 10 * kArmExpiryMs));
    }
};

QTEST_MAIN(TestCopySaveHandshake)
#include "tst_copysavehandshake.moc"
