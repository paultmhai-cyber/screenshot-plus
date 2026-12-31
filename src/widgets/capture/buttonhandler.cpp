// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "buttonhandler.h"
#include "capturebutton.h"

#include <QColor>
#include <QGraphicsDropShadowEffect>
#include <QSize>
#include <algorithm>
#include <QPoint>
#include <QPushButton>
#include <QWidget>

namespace {
// black bar metrics: big 56px buttons with ~32px icons, tight padding
// and a small gap so the bar reads as one piece. On a short screen
// the vertical bar shrinks its buttons (down to 36px) instead of
// overflowing; the default stays big.
constexpr int kButtonSize = 56;
constexpr int kMinButtonSize = 36;
constexpr int kBarPadding = 5;
constexpr int kButtonGap = 3;
constexpr int kSelectionGap = 8;
constexpr int kScreenMargin = 4;

QSize barSize(int items, bool vertical, int buttonSize)
{
    const int length =
      kBarPadding * 2 + items * buttonSize + (items - 1) * kButtonGap;
    const int thickness = kBarPadding * 2 + buttonSize;
    return vertical ? QSize(thickness, length) : QSize(length, thickness);
}

// Largest button size (<= kButtonSize, >= kMinButtonSize) whose bar
// of @p items fits in @p available pixels along its long axis.
int fittedButtonSize(int items, int available)
{
    if (items <= 0) {
        return kButtonSize;
    }
    const int room =
      available - kBarPadding * 2 - (items - 1) * kButtonGap;
    return qBound(kMinButtonSize, room / items, kButtonSize);
}

void placeItem(QWidget* item, const QRect& geometry)
{
    item->setGeometry(geometry);
    if (auto* button = qobject_cast<QPushButton*>(item)) {
        const int glyph =
          qMax(20, qRound(geometry.width() * 0.57));
        button->setIconSize(QSize(glyph, glyph));
    }
}

int clampTo(int value, int low, int high)
{
    return qBound(low, value, qMax(low, high));
}
} // namespace

ButtonHandler::ButtonHandler(const QVector<CaptureToolButton*>& v,
                             QObject* parent)
  : QObject(parent)
{
    setButtons(v);
}

ButtonHandler::ButtonHandler(QObject* parent)
  : QObject(parent)
{}

void ButtonHandler::hide()
{
    for (CaptureToolButton* b : m_vectorButtons) {
        b->hide();
    }
    if (m_colorButton) {
        m_colorButton->hide();
    }
    if (m_toolBar) {
        m_toolBar->hide();
    }
    if (m_actionBar) {
        m_actionBar->hide();
    }
}

void ButtonHandler::show()
{
    if (m_vectorButtons.isEmpty() || m_vectorButtons.first()->isVisible()) {
        return;
    }
    if (m_toolBar) {
        m_toolBar->show();
        m_toolBar->raise();
    }
    if (m_actionBar) {
        m_actionBar->show();
        m_actionBar->raise();
    }
    for (CaptureToolButton* b : m_vectorButtons) {
        b->animatedShow();
        b->raise();
    }
    if (m_colorButton) {
        m_colorButton->show();
        m_colorButton->raise();
    }
}

bool ButtonHandler::isVisible() const
{
    return !m_vectorButtons.isEmpty() &&
           m_vectorButtons.first()->isVisible();
}

bool ButtonHandler::buttonsAreInside() const
{
    return m_buttonsAreInside;
}

size_t ButtonHandler::size() const
{
    return m_vectorButtons.size();
}

QRect ButtonHandler::screenRectFor(const QRect& selection) const
{
    QRect best;
    for (const QRect& r : m_screenRegions) {
        const QRect overlap = selection.intersected(r);
        if (overlap.width() * overlap.height() >
            best.width() * best.height()) {
            best = r;
        }
    }
    if (!best.isValid() && !m_screenRegions.isEmpty()) {
        best = m_screenRegions.first();
    }
    return best;
}

// updatePosition places the two black bars around the selection:
// vertical tool bar right of the selection (left if no room, clamped
// inside the screen as a last resort), horizontal action bar under the
// selection right-aligned (above if no room below).
void ButtonHandler::updatePosition(const QRect& selection)
{
    if (m_vectorButtons.isEmpty()) {
        return;
    }
    rebuildBars();
    const QRect screen = screenRectFor(selection);
    if (!screen.isValid()) {
        return;
    }
    m_buttonsAreInside = false;

    // --- Vertical tool bar ---
    const int toolButtonSize = fittedButtonSize(
      static_cast<int>(m_toolItems.size()),
      screen.height() - kScreenMargin * 2);
    const QSize toolSize =
      barSize(static_cast<int>(m_toolItems.size()), true, toolButtonSize);
    int toolX;
    const int rightX = selection.right() + 1 + kSelectionGap;
    const int leftX = selection.left() - kSelectionGap - toolSize.width();
    if (rightX + toolSize.width() <= screen.right() + 1 - kScreenMargin) {
        toolX = rightX;
    } else if (leftX >= screen.left() + kScreenMargin) {
        toolX = leftX;
    } else {
        // Neither side fits: keep the bar on screen at the right edge;
        // it may overlap the selection, which buttonsAreInside reports
        // so the widget can hide the bars under the mouse.
        toolX = screen.right() + 1 - kScreenMargin - toolSize.width();
        m_buttonsAreInside = true;
    }
    const int toolY = clampTo(selection.top(),
                              screen.top() + kScreenMargin,
                              screen.bottom() + 1 - kScreenMargin -
                                toolSize.height());
    m_toolBarRect = QRect(QPoint(toolX, toolY), toolSize);

    // --- Horizontal action bar ---
    const int actionButtonSize = fittedButtonSize(
      static_cast<int>(m_actionItems.size()),
      screen.width() - kScreenMargin * 2);
    const QSize actionSize = barSize(
      static_cast<int>(m_actionItems.size()), false, actionButtonSize);
    const int actionX = clampTo(selection.right() + 1 - actionSize.width(),
                                screen.left() + kScreenMargin,
                                screen.right() + 1 - kScreenMargin -
                                  actionSize.width());
    int actionY = selection.bottom() + 1 + kSelectionGap;
    if (actionY + actionSize.height() >
        screen.bottom() + 1 - kScreenMargin) {
        actionY = selection.top() - kSelectionGap - actionSize.height();
    }
    if (actionY < screen.top() + kScreenMargin) {
        actionY = screen.bottom() + 1 - kScreenMargin - actionSize.height();
        m_buttonsAreInside = true;
    }
    m_actionBarRect = QRect(QPoint(actionX, actionY), actionSize);
    if (m_toolBarRect.intersects(selection) ||
        m_actionBarRect.intersects(selection)) {
        m_buttonsAreInside = true;
    }

    // --- Place backdrops and buttons ---
    if (m_toolBar) {
        m_toolBar->setGeometry(m_toolBarRect);
    }
    if (m_actionBar) {
        m_actionBar->setGeometry(m_actionBarRect);
    }
    int y = m_toolBarRect.top() + kBarPadding;
    for (QWidget* item : m_toolItems) {
        placeItem(item,
                  QRect(m_toolBarRect.left() + kBarPadding,
                        y,
                        toolButtonSize,
                        toolButtonSize));
        y += toolButtonSize + kButtonGap;
    }
    int x = m_actionBarRect.left() + kBarPadding;
    for (QWidget* item : m_actionItems) {
        placeItem(item,
                  QRect(x,
                        m_actionBarRect.top() + kBarPadding,
                        actionButtonSize,
                        actionButtonSize));
        x += actionButtonSize + kButtonGap;
    }
}

QWidget* ButtonHandler::makeBarBackdrop(QWidget* parent)
{
    auto* bar = new QWidget(parent);
    bar->setObjectName(QStringLiteral("captureBar"));
    bar->setStyleSheet(QStringLiteral(
      "QWidget#captureBar { background-color: #1A1A1A;"
      " border: 1px solid rgba(255, 255, 255, 26); border-radius: 8px; }"));
    // The backdrop swallows clicks in the gaps between buttons, so
    // a press on the black bar never falls through to the capture
    // area (which would start drawing/selection under the bar).
    bar->setAttribute(Qt::WA_NoMousePropagation);
    auto* shadow = new QGraphicsDropShadowEffect(bar);
    shadow->setBlurRadius(16);
    shadow->setOffset(0, 2);
    shadow->setColor(QColor(0, 0, 0, 110));
    bar->setGraphicsEffect(shadow);
    bar->hide();
    return bar;
}

void ButtonHandler::rebuildBars()
{
    if (m_toolBar || m_vectorButtons.isEmpty()) {
        return;
    }
    QWidget* parent = m_vectorButtons.first()->parentWidget();
    if (!parent) {
        return;
    }
    m_toolBar = makeBarBackdrop(parent);
    m_actionBar = makeBarBackdrop(parent);
}

// setButtons redefines the buttons of the button handler. Only the
// Screenshot+ visible set is laid out, in black bar order, whatever the
// caller passes in.
void ButtonHandler::setButtons(const QVector<CaptureToolButton*>& v)
{
    if (v.isEmpty()) {
        return;
    }
    for (CaptureToolButton* b : m_vectorButtons) {
        delete b;
    }
    m_vectorButtons = v;

    const QList<CaptureTool::Type> order =
      CaptureToolButton::visibleButtonTypes();
    QVector<CaptureToolButton*> sorted = v;
    std::sort(sorted.begin(),
              sorted.end(),
              [&order](CaptureToolButton* a, CaptureToolButton* b) {
                  return order.indexOf(a->buttonType()) <
                         order.indexOf(b->buttonType());
              });
    m_toolItems.clear();
    m_actionItems.clear();
    for (CaptureToolButton* b : sorted) {
        switch (b->buttonType()) {
            case CaptureTool::TYPE_OCR:
            case CaptureTool::TYPE_TEXT:
            case CaptureTool::TYPE_PENCIL:
            case CaptureTool::TYPE_RECTANGLE:
            case CaptureTool::TYPE_PIXELATE:
                m_toolItems.append(b);
                break;
            case CaptureTool::TYPE_UNDO:
                // Colour button sits right before Undo.
                if (m_colorButton) {
                    m_toolItems.append(m_colorButton);
                }
                m_toolItems.append(b);
                break;
            case CaptureTool::TYPE_EXIT:
            case CaptureTool::TYPE_SAVE:
            case CaptureTool::TYPE_COPYSAVE:
            case CaptureTool::TYPE_ACCEPT:
                m_actionItems.append(b);
                break;
            default:
                b->hide();
                break;
        }
    }
}

void ButtonHandler::setColorButton(CaptureButton* button)
{
    m_colorButton = button;
    if (!m_vectorButtons.isEmpty()) {
        // Rebuild the bar membership so the colour button lands between
        // Pixelate and Undo.
        const QVector<CaptureToolButton*> current = m_vectorButtons;
        m_vectorButtons.clear();
        setButtons(current);
    }
}

bool ButtonHandler::contains(const QPoint& p) const
{
    return m_toolBarRect.contains(p) || m_actionBarRect.contains(p);
}

void ButtonHandler::updateScreenRegions(const QVector<QRect>& rects)
{
    m_screenRegions = rects;
}

void ButtonHandler::updateScreenRegions(const QRect& rect)
{
    m_screenRegions = { rect };
}
