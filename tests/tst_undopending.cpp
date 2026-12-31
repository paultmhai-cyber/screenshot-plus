// SPDX-License-Identifier: GPL-3.0-or-later
// Screenshot+ addition: pending object-edit / undo-push decisions.

#include "utils/undopending.h"

#include <QtTest>

class TestUndoPending : public QObject
{
    Q_OBJECT
private slots:
    void flushOnlyWithBackup()
    {
        QVERIFY(UndoPending::shouldFlushPendingEdit(true, 3));
        QVERIFY(!UndoPending::shouldFlushPendingEdit(true, 0));
        QVERIFY(!UndoPending::shouldFlushPendingEdit(false, 3));
    }

    void phantomEmptyBackupNeverPushed()
    {
        // Pending edit flushed twice / backup cleared: undo must not
        // wipe every annotation.
        QVERIFY(!UndoPending::shouldPushUndoState(3, 0, false));
        QVERIFY(!UndoPending::shouldPushUndoState(1, 0, false));
    }

    void firstObjectCreationAllowed()
    {
        QVERIFY(UndoPending::shouldPushUndoState(1, 0, true));
    }

    void normalAndDeletionPushes()
    {
        QVERIFY(UndoPending::shouldPushUndoState(3, 3, false));
        QVERIFY(UndoPending::shouldPushUndoState(2, 3, false));
        QVERIFY(UndoPending::shouldPushUndoState(0, 1, false));
        QVERIFY(!UndoPending::shouldPushUndoState(0, 0, false));
        QVERIFY(!UndoPending::shouldPushUndoState(0, 0, true));
    }
};

QTEST_MAIN(TestUndoPending)
#include "tst_undopending.moc"
