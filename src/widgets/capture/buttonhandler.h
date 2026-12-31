// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include "capturetoolbutton.h"
#include <QObject>
#include <QRect>
#include <QVector>

class CaptureButton;
class CaptureToolButton;
class QPoint;
class QWidget;

// Screenshot+ compact black-bar layout: the capture buttons live on two black bars --
// a vertical tool bar hugging the right of the selection (left when the
// right side has no room) and a horizontal action bar under the
// selection, right-aligned in the same compact style (above when below has no room).
// ButtonHandler owns the two bar backdrops and positions every button.
class ButtonHandler : public QObject
{
    Q_OBJECT
public:
    ButtonHandler(const QVector<CaptureToolButton*>&,
                  QObject* parent = nullptr);
    explicit ButtonHandler(QObject* parent = nullptr);

    bool isVisible() const;
    bool buttonsAreInside() const;
    size_t size() const;

    void setButtons(const QVector<CaptureToolButton*>&);
    // The colour-dot button is not a CaptureTool; CaptureWidget owns it
    // and hands it over so it can sit in the tool bar between Pixelate
    // and Undo.
    void setColorButton(CaptureButton* button);
    bool contains(const QPoint& p) const;
    void updateScreenRegions(const QVector<QRect>& rects);
    void updateScreenRegions(const QRect& rect);

    // Current bar geometry, for placing the detail panel beside the
    // tool bar instead of on top of it. Empty before first placement.
    QRect toolBarRect() const { return m_toolBarRect; }
    QRect actionBarRect() const { return m_actionBarRect; }

public slots:
    void updatePosition(const QRect& selection);
    void hide();
    void show();

private:
    QRect screenRectFor(const QRect& selection) const;
    QWidget* makeBarBackdrop(QWidget* parent);
    void rebuildBars();

    QVector<CaptureToolButton*> m_vectorButtons;
    CaptureButton* m_colorButton = nullptr;
    // Ordered widgets of each bar (tool bar includes the colour button).
    QVector<QWidget*> m_toolItems;
    QVector<QWidget*> m_actionItems;
    QWidget* m_toolBar = nullptr;
    QWidget* m_actionBar = nullptr;
    QRect m_toolBarRect;
    QRect m_actionBarRect;
    bool m_buttonsAreInside = false;

    QVector<QRect> m_screenRegions;
};
