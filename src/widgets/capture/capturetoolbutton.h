// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include "capturebutton.h"
#include "tools/capturetool.h"

#include <QMap>
#include <QVector>

class QWidget;
class QPropertyAnimation;

class CaptureToolButton : public CaptureButton
{
    Q_OBJECT

public:
    explicit CaptureToolButton(const CaptureTool::Type,
                               QWidget* parent = nullptr);
    ~CaptureToolButton();

    static const QList<CaptureTool::Type>& getIterableButtonTypes();
    // Screenshot+ compact black-bar layout: the only buttons shown on the capture
    // screen, in display order (vertical tool bar, then action bar).
    // Every other Flameshot tool stays in code (and keeps its shortcut)
    // but is never shown; a legacy "buttons" config cannot resurrect it.
    static QList<CaptureTool::Type> visibleButtonTypes();
    CaptureTool::Type buttonType() const { return m_buttonType; }
    static int getPriorityByButton(CaptureTool::Type);

    QString name() const;
    QString description() const;
    QIcon icon() const;
    CaptureTool* tool() const;

    void setColor(const QColor& c);
    void setActive(bool active) override;
    // Screenshot+ shape button: show the currently chosen shape's
    // glyph (rectangle/arrow/circle/line) instead of its own.
    void setIconOverride(const QIcon& icon);
    void animatedShow();

protected:
    void mousePressEvent(QMouseEvent* e) override;
    static QList<CaptureTool::Type> iterableButtonTypes;

    CaptureTool* m_tool;

signals:
    void pressedButtonLeftClick(CaptureToolButton*);
    void pressedButtonRightClick(CaptureToolButton*);

private:
    CaptureToolButton(QWidget* parent = nullptr);
    CaptureTool::Type m_buttonType;
    QIcon m_iconOverride;

    QPropertyAnimation* m_emergeAnimation;

    void initButton();
    void updateIcon();
};
