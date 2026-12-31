// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "magnifierwidget.h"

#include <QPainter>
#include <QPen>
#include <QPixmap>
#include <QtMath>

namespace {
// Card metrics: 168px square view at 7x over a 24px logical patch,
// 32px black coordinate header on top, in the same compact style.
constexpr int kViewSize = 168;
constexpr int kHeaderHeight = 32;
constexpr int kSourceLogical = 24; // 168 / 24 = 7x
constexpr int kCursorGap = 26;
} // namespace

MagnifierWidget::MagnifierWidget(const QPixmap& screenshot,
                                 const QColor& color,
                                 bool isSquare,
                                 QWidget* parent)
  : QWidget(parent)
  , m_screenshot(screenshot.toImage())
  , m_devicePixelRatio(screenshot.devicePixelRatio())
{
    Q_UNUSED(color)
    Q_UNUSED(isSquare)
    setFixedSize(kViewSize, kHeaderHeight + kViewSize);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    hide();
}

void MagnifierWidget::showAt(const QPoint& cursor, const QRect& bounds)
{
    m_cursor = cursor;
    int x = cursor.x() + kCursorGap;
    if (x + width() > bounds.right() + 1) {
        x = cursor.x() - kCursorGap - width();
    }
    int y = cursor.y() + kCursorGap;
    if (y + height() > bounds.bottom() + 1) {
        y = cursor.y() - kCursorGap - height();
    }
    x = qBound(bounds.left(),
               x,
               qMax(bounds.left(), bounds.right() + 1 - width()));
    y = qBound(bounds.top(),
               y,
               qMax(bounds.top(), bounds.bottom() + 1 - height()));
    move(x, y);
    raise();
    show();
    update();
}

void MagnifierWidget::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    if (!painter.isActive()) {
        return;
    }
    // Header: black bar, magnifier glyph + "(x,y)".
    painter.fillRect(0, 0, width(), kHeaderHeight, QColor(0x1A, 0x1A, 0x1A));
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(Qt::white, 2));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(QRectF(12, 8, 13, 13));
    painter.drawLine(QPointF(22, 19), QPointF(28, 25));
    painter.drawLine(QPointF(15, 14), QPointF(22, 14));
    painter.drawLine(QPointF(18, 11), QPointF(18, 18));
    QFont font = painter.font();
    font.setPixelSize(16);
    font.setBold(true);
    painter.setFont(font);
    painter.setPen(Qt::white);
    painter.drawText(QRect(38, 0, width() - 42, kHeaderHeight),
                     Qt::AlignVCenter | Qt::AlignLeft,
                     QStringLiteral("(%1,%2)")
                       .arg(m_cursor.x())
                       .arg(m_cursor.y()));

    // Magnified patch from the frozen screenshot. The source patch is
    // centred on the cursor in device pixels; outside the screen it
    // pads black so the crosshair always marks the cursor pixel.
    const int sourceDevice =
      qMax(1, qRound(kSourceLogical * m_devicePixelRatio));
    // The device pixel containing the centre of the cursor's
    // logical pixel. qRound(cursor * dpr) picks the wrong pixel at
    // fractional ratios (125%/150%), shifting the whole patch.
    const QPoint centreDevice(
      qFloor((m_cursor.x() + 0.5) * m_devicePixelRatio),
      qFloor((m_cursor.y() + 0.5) * m_devicePixelRatio));
    const QRect sourceRect(centreDevice.x() - sourceDevice / 2,
                           centreDevice.y() - sourceDevice / 2,
                           sourceDevice,
                           sourceDevice);
    QImage patch(sourceDevice, sourceDevice, QImage::Format_ARGB32);
    patch.fill(Qt::black);
    const QRect inside = sourceRect.intersected(m_screenshot.rect());
    if (!inside.isEmpty()) {
        QPainter patchPainter(&patch);
        patchPainter.drawImage(inside.topLeft() - sourceRect.topLeft(),
                               m_screenshot,
                               inside);
    }
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
    painter.drawImage(QRect(0, kHeaderHeight, kViewSize, kViewSize),
                      patch,
                      patch.rect());

    // Blue crosshair through the centre of the cursor pixel's cell
    // (not the view centre, which is the cell boundary when the
    // source patch has an even pixel count) + border.
    const qreal cell = qreal(kViewSize) / sourceDevice;
    // The view pixel containing the centre of the cursor cell.
    // qRound(...) - 1 landed one pixel left of the cell centre at
    // fractional DPRs (cell 4.67px at 150%, 4px at 175%).
    const int centreX = qFloor((sourceDevice / 2 + 0.5) * cell);
    const int centreY = kHeaderHeight + centreX;
    painter.setPen(QPen(QColor(0x1E, 0x6F, 0xE8), 1));
    painter.drawLine(centreX, kHeaderHeight, centreX, height() - 1);
    painter.drawLine(0, centreY, width() - 1, centreY);
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(0, kHeaderHeight, width() - 1, kViewSize - 1);
    painter.drawRect(0, 0, width() - 1, height() - 1);
}
