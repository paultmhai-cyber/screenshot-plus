// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "textwidget.h"

#include "utils/textwrap.h"

#include <QTextDocument>
#include <QTextOption>

#include <QEvent>
#include <QKeyEvent>
#include <QKeySequence>

TextWidget::TextWidget(QWidget* parent)
  : QTextEdit(parent)
{
    setStyleSheet(QStringLiteral("TextWidget { background: transparent; }"));
    connect(this, &TextWidget::textChanged, this, &TextWidget::adjustSize);
    connect(this, &TextWidget::textChanged, this, &TextWidget::emitTextUpdated);
    setFrameStyle(QFrame::NoFrame);
    document()->setDocumentMargin(TextWrap::kPadding);
    QTextOption option = document()->defaultTextOption();
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    document()->setDefaultTextOption(option);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setContextMenuPolicy(Qt::NoContextMenu);
}

bool TextWidget::event(QEvent* e)
{
    if (e->type() == QEvent::ShortcutOverride) {
        auto* keyEvent = static_cast<QKeyEvent*>(e);
        // QTextEdit doesn't claim the word and line deletion keys here, so
        // without this Ctrl+Backspace triggers the "Cancel current
        // selection" shortcut instead of deleting the previous word.
        if (keyEvent->key() == Qt::Key_Escape ||
            keyEvent->matches(QKeySequence::DeleteStartOfWord) ||
            keyEvent->matches(QKeySequence::DeleteEndOfWord) ||
            keyEvent->matches(QKeySequence::DeleteEndOfLine) ||
            keyEvent->matches(QKeySequence::DeleteCompleteLine)) {
            keyEvent->accept();
            return true;
        }
    }

    return QTextEdit::event(e);
}

void TextWidget::keyPressEvent(QKeyEvent* e)
{
    if (e->key() == Qt::Key_Escape) {
        emit editingFinished();
        e->accept();
        return;
    }

    QTextEdit::keyPressEvent(e);
}

void TextWidget::showEvent(QShowEvent* e)
{
    QFont font;
    QFontMetrics fm(font);
    setFixedWidth(fm.lineSpacing() * 6);
    setFixedHeight(fm.lineSpacing() * 2.5);
    m_baseSize = size();
    m_minSize = m_baseSize;
    QTextEdit::showEvent(e);
    adjustSize();
}

void TextWidget::resizeEvent(QResizeEvent* e)
{
    // m_minSize stays the base size: shrinking it to whatever a
    // narrow selection forced once meant the editor never regained
    // its minimum width/height when the selection widened again.
    QTextEdit::resizeEvent(e);
}

void TextWidget::setFont(const QFont& f)
{
    QTextEdit::setFont(f);
    adjustSize();
}

void TextWidget::setAlignment(Qt::AlignmentFlag alignment)
{
    QTextEdit::setAlignment(alignment);
    adjustSize();
}
void TextWidget::setTextColor(const QColor& c)
{
    QString s(
      QStringLiteral("TextWidget { background: transparent; color: %1; }"));
    setStyleSheet(s.arg(c.name()));
}

void TextWidget::setBoundsRect(const QRect& bounds)
{
    m_boundsRect = bounds;
    adjustSize();
}

int TextWidget::availableWidth() const
{
    if (m_boundsRect.isEmpty()) {
        return 0;
    }
    return qMax(1, m_boundsRect.right() + 1 - pos().x());
}

void TextWidget::adjustSize()
{
    // Same wrapped layout the committed object draws with, capped at
    // the selection width remaining from the editor's position.
    // Height is the full wrapped height (never clipped to the
    // selection), so text is neither hidden while typing nor jumps
    // when it commits.
    if (!m_boundsRect.isEmpty()) {
        // Minimum width first: clicked near the right border, the
        // editor shifts left to keep its minimum width (or the
        // whole selection width when that is narrower) instead of
        // wrapping into a sliver a few pixels wide.
        const int minWidth = qMin(m_minSize.width(), m_boundsRect.width());
        if (minWidth > 0) {
            QPoint p = pos();
            p.setX(qBound(m_boundsRect.left(),
                          qMin(p.x(), m_boundsRect.right() + 1 - minWidth),
                          qMax(m_boundsRect.left(),
                               m_boundsRect.right() + 1 - minWidth)));
            if (p.x() != pos().x()) {
                move(p);
            }
        }
    }
    QSize size = TextWrap::layoutSize(font(), toPlainText(), availableWidth());
    size.setWidth(qMax(size.width(), m_minSize.width()));
    if (!m_boundsRect.isEmpty()) {
        size.setWidth(qMin(size.width(), availableWidth()));
    }
    size.setHeight(qMax(size.height(), m_minSize.height()));
    setFixedSize(size);
    if (!m_boundsRect.isEmpty()) {
        QPoint p = pos();
        p.setX(qBound(m_boundsRect.left(),
                      p.x(),
                      qMax(m_boundsRect.left(),
                           m_boundsRect.right() + 1 - width())));
        if (height() <= m_boundsRect.height()) {
            p.setY(qBound(m_boundsRect.top(),
                          p.y(),
                          qMax(m_boundsRect.top(),
                               m_boundsRect.bottom() + 1 - height())));
        } else {
            // Taller than the selection: anchor the top at the
            // selection top so as much text as possible stays
            // inside the exported area, instead of keeping the
            // click point and spilling further below the border.
            p.setY(m_boundsRect.top());
        }
        move(p);
    }
}

void TextWidget::emitTextUpdated()
{
    emit textUpdated(this->toPlainText());
}
