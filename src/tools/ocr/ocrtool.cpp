// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Screenshot+ contributors

#include "ocrtool.h"

#include "utils/colorutils.h"

#include <QPainter>
#include <QPixmap>

OcrTool::OcrTool(QObject* parent)
  : AbstractActionTool(parent)
{}

bool OcrTool::closeOnButtonPressed() const
{
    return false;
}

QIcon OcrTool::icon(const QColor& background, bool inEditor) const
{
    Q_UNUSED(inEditor)
    // Self-drawn scan-text glyph (no external asset): four corner
    // brackets around three text lines, white on the black bar.
    const QColor glyph = ColorUtils::colorIsDark(background)
                           ? QColor(0xFF, 0xFF, 0xFF)
                           : QColor(0x1A, 0x1A, 0x1A);
    QPixmap pixmap(64, 64);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    QPen pen(glyph, 5);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter.setPen(pen);
    // Corner brackets.
    const qreal lo = 10;
    const qreal hi = 54;
    const qreal arm = 14;
    painter.drawLine(QPointF(lo, lo + arm), QPointF(lo, lo));
    painter.drawLine(QPointF(lo, lo), QPointF(lo + arm, lo));
    painter.drawLine(QPointF(hi - arm, lo), QPointF(hi, lo));
    painter.drawLine(QPointF(hi, lo), QPointF(hi, lo + arm));
    painter.drawLine(QPointF(hi, hi - arm), QPointF(hi, hi));
    painter.drawLine(QPointF(hi, hi), QPointF(hi - arm, hi));
    painter.drawLine(QPointF(lo + arm, hi), QPointF(lo, hi));
    painter.drawLine(QPointF(lo, hi), QPointF(lo, hi - arm));
    // Text lines inside.
    pen.setWidth(4);
    painter.setPen(pen);
    painter.drawLine(QPointF(22, 26), QPointF(42, 26));
    painter.drawLine(QPointF(22, 34), QPointF(42, 34));
    painter.drawLine(QPointF(22, 42), QPointF(34, 42));
    painter.end();
    return QIcon(pixmap);
}

QString OcrTool::name() const
{
    return QStringLiteral("Nhận diện chữ");
}

CaptureTool::Type OcrTool::type() const
{
    return CaptureTool::TYPE_OCR;
}

QString OcrTool::description() const
{
    return QStringLiteral("Nhận diện chữ trong vùng chụp");
}

CaptureTool* OcrTool::copy(QObject* parent)
{
    return new OcrTool(parent);
}

void OcrTool::pressed(CaptureContext& context)
{
    Q_UNUSED(context)
    emit requestAction(REQ_OCR_TEXT);
}
