// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Paul

#include "utils/dragrouting.h"

#include <QTest>

using DragRouting::Route;
using DragRouting::route;

class TestDragRouting : public QObject
{
    Q_OBJECT

private slots:
    // Regression: bubble 1 placed and still selected, press on empty
    // space starts bubble 2. The drag must draw bubble 2, not move
    // bubble 1.
    void newNumberDrawsWhilePreviousSelected()
    {
        QCOMPARE(route(false, // no resize handle
                       true,  // drawing the new bubble
                       false, // not edit mode
                       true,  // previous bubble still selected
                       true,  // editable with the active tool
                       true), // number tool active
                 Route::DrawNew);
    }

    void selectedNumberMovesWhenNotDrawing()
    {
        QCOMPARE(route(false, false, false, true, true, true),
                 Route::MoveObject);
    }

    void handleDragWinsOverDrawing()
    {
        QCOMPARE(route(true, true, false, true, true, true),
                 Route::ResizeHandle);
    }

    void editModeObjectStillMovesWithNoToolActive()
    {
        QCOMPARE(route(false, true, true, true, false, false),
                 Route::MoveObject);
    }

    void selectedObjectMovesWithNoToolActive()
    {
        QCOMPARE(route(false, false, false, true, false, false),
                 Route::MoveObject);
    }

    // No existing selection: a sub-threshold drag creates the tiny
    // region instead of being swallowed by the jitter threshold.
    void tinySelectionWithoutExistingNotBlocked()
    {
        QVERIFY(!DragRouting::selectionDragBlockedByThreshold(
          false, true, false, 2, 4));
    }

    // Existing selection + press outside + jitter: still blocked, so
    // a click outside does not replace it with a tiny region.
    void jitterOutsideExistingBlocked()
    {
        QVERIFY(DragRouting::selectionDragBlockedByThreshold(
          true, true, false, 2, 4));
        QVERIFY(DragRouting::selectionDragBlockedByThreshold(
          true, true, false, 4, 4));
        // Past the threshold, or already dragging the new selection
        // (drag out and back to tiny), is allowed.
        QVERIFY(!DragRouting::selectionDragBlockedByThreshold(
          true, true, false, 5, 4));
        QVERIFY(!DragRouting::selectionDragBlockedByThreshold(
          true, true, true, 1, 4));
        // Press inside/on the existing selection is a resize/move,
        // never blocked.
        QVERIFY(!DragRouting::selectionDragBlockedByThreshold(
          true, false, false, 1, 4));
    }

    void nothingToDrag()
    {
        QCOMPARE(route(false, false, false, false, false, true),
                 Route::None);
    }
};

QTEST_MAIN(TestDragRouting)
#include "tst_dragrouting.moc"
