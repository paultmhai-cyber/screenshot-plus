// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "capturetoolbutton.h"
#include "tools/capturetool.h"
#include "tools/toolfactory.h"
#include "utils/confighandler.h"

#include <QApplication>
#include <QIcon>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QPropertyAnimation>
#include <QToolTip>

// Button represents a single button of the capture widget, it can enable
// multiple functionality.

CaptureToolButton::CaptureToolButton(const CaptureTool::Type t, QWidget* parent)
  : CaptureButton(parent)
  , m_buttonType(t)
  , m_tool(nullptr)
  , m_emergeAnimation(nullptr)
{
    initButton();
    updateIcon();
}

CaptureToolButton::~CaptureToolButton()
{
    delete m_tool;
    delete m_emergeAnimation;
}

void CaptureToolButton::initButton()
{
    if (m_tool) {
        delete m_tool;
        m_tool = nullptr;
    }
    m_tool = ToolFactory().CreateTool(m_buttonType, this);

    // Zalo-size touch target on the black bars: big 56px buttons so
    // the icons read clearly, not tiny like the first builds.
    resize(56, 56);
    setMask(QRegion(QRect(0, 0, 56, 56)));

    // Set a tooltip showing a shortcut in parentheses (if there is a shortcut)
    QString tooltip = m_tool->description();
    // Screenshot+ visible buttons get plain Vietnamese tooltips.
    switch (m_buttonType) {
        case CaptureTool::TYPE_OCR:
            tooltip = QStringLiteral("Nhận diện chữ");
            break;
        case CaptureTool::TYPE_TEXT:
            tooltip = QStringLiteral("Chữ");
            break;
        case CaptureTool::TYPE_PENCIL:
            tooltip = QStringLiteral("Bút vẽ");
            break;
        case CaptureTool::TYPE_RECTANGLE:
            tooltip = QStringLiteral("Hình");
            break;
        case CaptureTool::TYPE_PIXELATE:
            tooltip = QStringLiteral("Che mờ");
            break;
        case CaptureTool::TYPE_UNDO:
            tooltip = QStringLiteral("Hoàn tác");
            break;
        case CaptureTool::TYPE_EXIT:
            tooltip = QStringLiteral("Hủy");
            break;
        case CaptureTool::TYPE_SAVE:
            tooltip = QStringLiteral("Lưu PNG");
            break;
        case CaptureTool::TYPE_COPYSAVE:
            tooltip = QStringLiteral("Copy + Lưu PNG");
            break;
        case CaptureTool::TYPE_ACCEPT:
            tooltip = QStringLiteral("Copy / Hoàn tất");
            break;
        default:
            break;
    }
    QString shortcut =
      ConfigHandler().shortcut(QVariant::fromValue(m_buttonType).toString());
    if (m_buttonType == CaptureTool::TYPE_COPY &&
        ConfigHandler().copyOnDoubleClick()) {
        tooltip += QStringLiteral(" (%1Left Double-Click)")
                     .arg(shortcut.isEmpty() ? QString() : shortcut + " or ");
    } else if (!shortcut.isEmpty()) {
        tooltip += QStringLiteral(" (%1)").arg(shortcut);
    }
    tooltip.replace("Return", "Enter");
    setToolTip(tooltip);

    m_emergeAnimation = new QPropertyAnimation(this, "size", this);
    m_emergeAnimation->setEasingCurve(QEasingCurve::InOutQuad);
    m_emergeAnimation->setDuration(80);
    m_emergeAnimation->setStartValue(QSize(0, 0));
    m_emergeAnimation->setEndValue(QSize(56, 56));
}

void CaptureToolButton::updateIcon()
{
    setIcon(icon());
    // ~32px glyph on the 56px button (scales down with the button
    // when ButtonHandler shrinks the bar to fit a short screen).
    const int glyph = qMax(20, qRound(qMin(width(), height()) * 0.57));
    setIconSize(QSize(glyph, glyph));
}

const QList<CaptureTool::Type>& CaptureToolButton::getIterableButtonTypes()
{
    return iterableButtonTypes;
}

// get icon returns the icon for the type of button
void CaptureToolButton::setIconOverride(const QIcon& icon)
{
    m_iconOverride = icon;
    updateIcon();
}

QIcon CaptureToolButton::icon() const
{
    if (!m_iconOverride.isNull()) {
        return m_iconOverride;
    }
    // Buttons sit on the black Zalo bars: pass a dark background so the
    // tool returns its white glyph set (data/img/material/white). The
    // selected tool keeps a white glyph on the accent background.
    QIcon icon = m_tool->icon(QColor(0x1A, 0x1A, 0x1A), true);
    if (m_buttonType == CaptureTool::TYPE_ACCEPT) {
        // Zalo's green tick: recolour the white glyph, keep its alpha.
        QPixmap glyph = icon.pixmap(64, 64);
        QPixmap green(glyph.size());
        green.fill(Qt::transparent);
        QPainter painter(&green);
        painter.drawPixmap(0, 0, glyph);
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(green.rect(), QColor(0x00, 0xC8, 0x53));
        painter.end();
        icon = QIcon(green);
    }
    return icon;
}

QList<CaptureTool::Type> CaptureToolButton::visibleButtonTypes()
{
    // Vertical tool bar first (the colour button sits between Pixelate
    // and Undo, added by CaptureWidget), then the action bar.
    return { CaptureTool::TYPE_OCR,       CaptureTool::TYPE_TEXT,
             CaptureTool::TYPE_PENCIL,    CaptureTool::TYPE_RECTANGLE,
             CaptureTool::TYPE_PIXELATE,  CaptureTool::TYPE_UNDO,
             CaptureTool::TYPE_EXIT,      CaptureTool::TYPE_SAVE,
             CaptureTool::TYPE_COPYSAVE,  CaptureTool::TYPE_ACCEPT };
}

void CaptureToolButton::mousePressEvent(QMouseEvent* e)
{
    // Focus workaround (#1958). On Wayland the click already focuses the
    // window, and activateWindow() requests an activation token; the Copy
    // button closes the window before it is used, leaving GNOME's busy cursor
    // up until its 15 s timeout.
    if (QGuiApplication::platformName() != QLatin1String("wayland")) {
        activateWindow();
    }
    if (e->button() == Qt::LeftButton) {
        emit pressedButtonLeftClick(this);
        emit pressed();
    } else if (e->button() == Qt::RightButton) {
        emit pressedButtonRightClick(this);
        emit pressed();
    }
}

void CaptureToolButton::animatedShow()
{
    if (!isVisible()) {
        show();
        // End at the size ButtonHandler laid out (56px normally,
        // smaller when the bar shrank to fit a short screen).
        m_emergeAnimation->setEndValue(size());
        m_emergeAnimation->start();
        connect(m_emergeAnimation,
                &QPropertyAnimation::finished,
                this,
                [this]() { updateIcon(); });
    }
}

CaptureTool* CaptureToolButton::tool() const
{
    return m_tool;
}

void CaptureToolButton::setColor(const QColor& c)
{
    CaptureButton::setColor(c);
    updateIcon();
}

void CaptureToolButton::setActive(bool active)
{
    CaptureButton::setActive(active);
    updateIcon();
}

static std::map<CaptureTool::Type, int> buttonTypeOrder{
    // Screenshot+ visible buttons first, in Zalo bar order.
    { CaptureTool::TYPE_OCR, 0 },
    { CaptureTool::TYPE_TEXT, 1 },
    { CaptureTool::TYPE_PENCIL, 2 },
    { CaptureTool::TYPE_RECTANGLE, 3 },
    { CaptureTool::TYPE_PIXELATE, 4 },
    { CaptureTool::TYPE_UNDO, 5 },
    { CaptureTool::TYPE_EXIT, 6 },
    { CaptureTool::TYPE_SAVE, 7 },
    { CaptureTool::TYPE_COPYSAVE, 8 },
    { CaptureTool::TYPE_ACCEPT, 9 },
    // Hidden tools keep a stable order for settings/shortcuts only.
    { CaptureTool::TYPE_DRAWER, 10 },
    { CaptureTool::TYPE_ARROW, 11 },
    { CaptureTool::TYPE_SELECTION, 12 },
    { CaptureTool::TYPE_CIRCLE, 13 },
    { CaptureTool::TYPE_MARKER, 14 },
    { CaptureTool::TYPE_INVERT, 15 },
    { CaptureTool::TYPE_CIRCLECOUNT, 16 },
    { CaptureTool::TYPE_MOVESELECTION, 17 },
    { CaptureTool::TYPE_REDO, 18 },
    { CaptureTool::TYPE_COPY, 19 },
#if !defined(Q_OS_MACOS)
    { CaptureTool::TYPE_OPEN_APP, 20 },
    { CaptureTool::TYPE_PIN, 21 },
#else
    { CaptureTool::TYPE_PIN, 20 },
#endif
    { CaptureTool::TYPE_SIZEINCREASE, 22 },
    { CaptureTool::TYPE_SIZEDECREASE, 23 },
};

int CaptureToolButton::getPriorityByButton(CaptureTool::Type b)
{
    auto it = buttonTypeOrder.find(b);
    return it == buttonTypeOrder.cend() ? (int)buttonTypeOrder.size()
                                        : it->second;
}

QList<CaptureTool::Type> CaptureToolButton::iterableButtonTypes = {
    CaptureTool::TYPE_PENCIL,        CaptureTool::TYPE_DRAWER,
    CaptureTool::TYPE_ARROW,         CaptureTool::TYPE_SELECTION,
    CaptureTool::TYPE_RECTANGLE,     CaptureTool::TYPE_CIRCLE,
    CaptureTool::TYPE_MARKER,        CaptureTool::TYPE_TEXT,
    CaptureTool::TYPE_CIRCLECOUNT,   CaptureTool::TYPE_PIXELATE,
    CaptureTool::TYPE_INVERT,        CaptureTool::TYPE_MOVESELECTION,
    CaptureTool::TYPE_UNDO,          CaptureTool::TYPE_REDO,
    CaptureTool::TYPE_COPY,          CaptureTool::TYPE_SAVE,
    CaptureTool::TYPE_COPYSAVE,
    CaptureTool::TYPE_EXIT,
#if !defined(Q_OS_MACOS)
    CaptureTool::TYPE_OPEN_APP,
#endif
    CaptureTool::TYPE_PIN,           CaptureTool::TYPE_SIZEINCREASE,
    CaptureTool::TYPE_SIZEDECREASE,  CaptureTool::TYPE_ACCEPT,
    CaptureTool::TYPE_OCR,
};
