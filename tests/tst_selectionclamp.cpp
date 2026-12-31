// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Paul

#include "utils/inclusiveboundingrect.h"
#include "utils/selectionclamp.h"

#include <QTest>

using namespace SelectionClamp;

class TestSelectionClamp : public QObject
{
    Q_OBJECT

private slots:
    // QRect(x,y,w,h) covers x..x+w-1: the box of inclusive coords
    // must reach maxX/maxY (+offset), not stop one pixel short.
    void inclusiveBoundingRectCoversRightAndBottom()
    {
        const QRect box = inclusiveBoundingRect(10, 20, 30, 40, 2);
        QCOMPARE(box.left(), 8);
        QCOMPARE(box.top(), 18);
        QCOMPARE(box.right(), 32);
        QCOMPARE(box.bottom(), 42);
        QCOMPARE(inclusiveBoundingRect(5, 5, 5, 5), QRect(5, 5, 1, 1));
        QCOMPARE(inclusiveBoundingRect(30, 40, 10, 20),
                 QRect(10, 20, 21, 21));
    }

    void pointInsideUnchanged()
    {
        const QRect sel(100, 100, 200, 150);
        QCOMPARE(clampPoint(QPoint(150, 150), sel), QPoint(150, 150));
        QCOMPARE(clampPoint(QPoint(100, 100), sel), QPoint(100, 100));
        QCOMPARE(clampPoint(QPoint(299, 249), sel), QPoint(299, 249));
    }

    void pointOutsideClampedToBorder()
    {
        const QRect sel(100, 100, 200, 150);
        QCOMPARE(clampPoint(QPoint(0, 0), sel), QPoint(100, 100));
        QCOMPARE(clampPoint(QPoint(1000, 1000), sel), QPoint(299, 249));
        QCOMPARE(clampPoint(QPoint(50, 200), sel), QPoint(100, 200));
        QCOMPARE(clampPoint(QPoint(200, 500), sel), QPoint(200, 249));
    }

    void noSelectionLeavesPoint()
    {
        QCOMPARE(clampPoint(QPoint(5, 6), QRect()), QPoint(5, 6));
        QCOMPARE(deltaToFit(QRect(0, 0, 10, 10), QRect()), QPoint());
        QVERIFY(!intersects(QRect(0, 0, 10, 10), QRect()));
    }

    void boxInsideNeedsNoDelta()
    {
        const QRect sel(100, 100, 200, 150);
        QCOMPARE(deltaToFit(QRect(120, 120, 50, 40), sel), QPoint());
        QCOMPARE(deltaToFit(sel, sel), QPoint());
    }

    void boxOutsideMovedIn()
    {
        const QRect sel(100, 100, 200, 150);
        // Fully left of the selection.
        QCOMPARE(deltaToFit(QRect(0, 120, 50, 40), sel), QPoint(100, 0));
        // Sticking out bottom-right.
        QCOMPARE(deltaToFit(QRect(280, 230, 50, 40), sel), QPoint(-30, -20));
        // Sticking out top-left.
        QCOMPARE(deltaToFit(QRect(90, 80, 50, 40), sel), QPoint(10, 20));
    }

    void boxLargerThanSelectionCoversIt()
    {
        const QRect sel(100, 100, 200, 150);
        // Wider and taller, already covering: no move.
        QCOMPARE(deltaToFit(QRect(50, 50, 400, 300), sel), QPoint());
        // Wider, shifted right so it no longer covers the left edge:
        // pulled back until its left edge is the selection's left.
        QCOMPARE(deltaToFit(QRect(150, 120, 400, 40), sel), QPoint(-50, 0));
        // Taller, shifted down past the top edge.
        QCOMPARE(deltaToFit(QRect(120, 180, 40, 300), sel), QPoint(0, -80));
    }

    void intersectsSelection()
    {
        const QRect sel(100, 100, 200, 150);
        QVERIFY(intersects(QRect(90, 90, 20, 20), sel));
        QVERIFY(intersects(QRect(150, 150, 10, 10), sel));
        QVERIFY(!intersects(QRect(0, 0, 50, 50), sel));
        QVERIFY(!intersects(QRect(300, 100, 50, 50), sel));
    }
};

QTEST_MAIN(TestSelectionClamp)
#include "tst_selectionclamp.moc"
