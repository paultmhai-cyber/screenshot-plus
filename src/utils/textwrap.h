// SPDX-License-Identifier: GPL-3.0-or-later
// Screenshot+: shared text wrapping for the editor and the committed
// object, so what is typed is exactly what commits (no overflow, no
// clipping, no jump on commit).

#pragma once

#include <QFont>
#include <QFontMetrics>
#include <QSize>
#include <QString>
#include <QTextLayout>
#include <QTextOption>
#include <QtGlobal>

#include <climits>

namespace TextWrap {

// Padding inside the text area on every side. The editor document
// margin uses the same value.
constexpr int kPadding = 5;

// Lay `text` out wrapped to `maxWidth` (the whole text-area width,
// padding included; <= 0 means unbounded). Returns the text-area
// size: width is the longest wrapped line (capped at maxWidth),
// height is the full wrapped height -- never clipped to a selection
// height, so long text grows instead of disappearing.
inline QSize layoutSize(const QFont& font,
                        const QString& text,
                        int maxWidth,
                        Qt::AlignmentFlag alignment = Qt::AlignLeft)
{
    const QFontMetrics fm(font);
    const int contentMax =
      maxWidth > 0 ? qMax(1, maxWidth - 2 * kPadding) : INT_MAX;
    qreal widest = 0;
    qreal height = 0;
    for (const QString& paragraph : text.split('\n')) {
        QTextLayout layout(paragraph, font);
        QTextOption option;
        option.setAlignment(alignment);
        option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        layout.setTextOption(option);
        layout.beginLayout();
        int lines = 0;
        while (true) {
            QTextLine line = layout.createLine();
            if (!line.isValid()) {
                break;
            }
            line.setLineWidth(contentMax);
            widest = qMax(widest, line.naturalTextWidth());
            height += line.height();
            ++lines;
        }
        layout.endLayout();
        if (lines == 0) {
            height += fm.lineSpacing();
        }
    }
    const int width =
      qMin(contentMax, qCeil(widest)) + 2 * kPadding;
    return { qMax(width, 2 * kPadding + 1),
             qCeil(height) + 2 * kPadding };
}

} // namespace TextWrap
