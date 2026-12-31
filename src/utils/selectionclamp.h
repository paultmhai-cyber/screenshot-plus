// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Paul

#pragma once

#include <QPoint>
#include <QRect>

// Pure geometry helpers for keeping annotations inside the capture
// selection. All coordinates are logical pixels in CaptureWidget space;
// the selection rect is the only area that ends up in the exported
// image, so drawing outside it must be impossible.
namespace SelectionClamp {

// Clamp a point into the (inclusive) selection rect. An empty/invalid
// selection leaves the point unchanged (no selection yet).
inline QPoint clampPoint(const QPoint& pos, const QRect& selection)
{
    if (!selection.isValid() || selection.isEmpty()) {
        return pos;
    }
    const QRect sel = selection.normalized();
    return QPoint(qBound(sel.left(), pos.x(), sel.right()),
                  qBound(sel.top(), pos.y(), sel.bottom()));
}

// Delta that moves @p box fully inside @p selection. When the box is
// larger than the selection on an axis it cannot fit; the delta then
// aligns it so the selection is covered as much as possible (box edge
// clamped between the two extremes) instead of pushing it out.
inline QPoint deltaToFit(const QRect& box, const QRect& selection)
{
    if (!selection.isValid() || selection.isEmpty() || box.isNull()) {
        return QPoint();
    }
    const QRect sel = selection.normalized();
    const QRect b = box.normalized();
    int dx = 0;
    int dy = 0;
    if (b.width() <= sel.width()) {
        if (b.left() < sel.left()) {
            dx = sel.left() - b.left();
        } else if (b.right() > sel.right()) {
            dx = sel.right() - b.right();
        }
    } else {
        // Wider than the selection: keep the left edge within
        // [sel.right - width + 1, sel.left] so the box always covers
        // the selection horizontally.
        const int targetLeft =
          qBound(sel.right() - b.width() + 1, b.left(), sel.left());
        dx = targetLeft - b.left();
    }
    if (b.height() <= sel.height()) {
        if (b.top() < sel.top()) {
            dy = sel.top() - b.top();
        } else if (b.bottom() > sel.bottom()) {
            dy = sel.bottom() - b.bottom();
        }
    } else {
        const int targetTop =
          qBound(sel.bottom() - b.height() + 1, b.top(), sel.top());
        dy = targetTop - b.top();
    }
    return QPoint(dx, dy);
}

// True when the box shares at least one pixel with the selection.
inline bool intersects(const QRect& box, const QRect& selection)
{
    if (!selection.isValid() || selection.isEmpty() || box.isNull()) {
        return false;
    }
    return box.normalized().intersects(selection.normalized());
}

} // namespace SelectionClamp
