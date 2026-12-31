// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include <QImage>
#include <QPoint>
#include <QRect>
#include <QWidget>

// Screenshot+ Zalo-style magnifier: a small card beside the cursor
// while dragging the selection -- black header with "(x,y)", the
// frozen screen around the cursor magnified ~7x, blue crosshair
// through the centre. Only this small widget repaints, so dragging
// stays smooth. Hidden unless a selection drag is in progress.
class MagnifierWidget : public QWidget
{
    Q_OBJECT
public:
    explicit MagnifierWidget(const QPixmap& screenshot,
                             const QColor& color,
                             bool isSquare,
                             QWidget* parent = nullptr);

    // Show beside @p cursor (parent coordinates), flipping to the
    // other side when it would leave @p bounds or cover the cursor.
    void showAt(const QPoint& cursor, const QRect& bounds);

protected:
    void paintEvent(QPaintEvent*) override;

private:
    QImage m_screenshot; // device pixels, frozen at capture time
    qreal m_devicePixelRatio = 1.0;
    QPoint m_cursor; // parent (logical) coordinates
};
