// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include <QRect>
#include <QTextEdit>

class QEvent;
class QKeyEvent;

class TextWidget : public QTextEdit
{
    Q_OBJECT
public:
    explicit TextWidget(QWidget* parent = nullptr);

    void adjustSize();
    void setFont(const QFont& f);
    // Parent-coordinate rect the editor must stay inside (the
    // capture selection). Empty = unbounded. Typing grows the
    // editor via adjustSize(); without bounds it spilled outside
    // the selection and the committed text then jumped when the
    // object clamp pulled it back in.
    void setBoundsRect(const QRect& bounds);
    // Selection width remaining from the editor position (0 =
    // unbounded): the wrap width shared with the committed object.
    int availableWidth() const;

protected:
    bool event(QEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    void showEvent(QShowEvent* e) override;
    void resizeEvent(QResizeEvent* e) override;

signals:
    void textUpdated(const QString& s);
    void editingFinished();

public slots:
    void setTextColor(const QColor& c);
    void setAlignment(Qt::AlignmentFlag alignment);

private slots:
    void emitTextUpdated();

private:
    QSize m_baseSize;
    QSize m_minSize;
    QRect m_boundsRect;
};
