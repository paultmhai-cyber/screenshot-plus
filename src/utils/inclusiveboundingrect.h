// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Paul

#pragma once

#include <QRect>
#include <algorithm>

// Bounding rect of inclusive pixel coordinates [minX..maxX] x
// [minY..maxY], grown by @p offset on every side. QRect(x, y, w, h)
// covers x..x+w-1, so the width must be maxX-minX+1 (+2*offset);
// omitting the +1 shaves one pixel off the right and bottom edges.
inline QRect inclusiveBoundingRect(int minX,
                                   int minY,
                                   int maxX,
                                   int maxY,
                                   int offset = 0)
{
    if (maxX < minX) {
        std::swap(minX, maxX);
    }
    if (maxY < minY) {
        std::swap(minY, maxY);
    }
    return QRect(minX - offset,
                 minY - offset,
                 maxX - minX + 1 + offset * 2,
                 maxY - minY + 1 + offset * 2);
}
