// SPDX-License-Identifier: GPL-3.0-or-later
// Screenshot+ addition.

#include "core/zalohotkeyguard.h"

#include <QtTest>

class TestZaloHotkeyGuard : public QObject
{
    Q_OBJECT
private slots:
    void conflictsWithZaloShortcuts()
    {
        QVERIFY(shortcutConflictsWithZalo(QStringLiteral("Ctrl+Alt+S")));
        QVERIFY(shortcutConflictsWithZalo(QStringLiteral("Ctrl+Alt+A")));
    }

    void suggestedReplacementDoesNotConflict()
    {
        QVERIFY(!shortcutConflictsWithZalo(QStringLiteral("Ctrl+Alt+X")));
        QVERIFY(!shortcutConflictsWithZalo(QStringLiteral("Ctrl+Shift+S")));
        QVERIFY(!shortcutConflictsWithZalo(QString()));
    }
};

QTEST_MAIN(TestZaloHotkeyGuard)
#include "tst_zalohotkeyguard.moc"
