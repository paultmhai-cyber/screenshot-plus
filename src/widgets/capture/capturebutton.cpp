// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "capturebutton.h"

#include <QGraphicsDropShadowEffect>

CaptureButton::CaptureButton(QWidget* parent)
  : QPushButton(parent)
{
    init();
}

CaptureButton::CaptureButton(const QString& text, QWidget* parent)
  : QPushButton(text, parent)
{
    init();
}

CaptureButton::CaptureButton(const QIcon& icon,
                             const QString& text,
                             QWidget* parent)
  : QPushButton(icon, text, parent)
{
    init();
}

void CaptureButton::init()
{
    setCursor(Qt::ArrowCursor);
    setFocusPolicy(Qt::NoFocus);

    auto* dsEffect = new QGraphicsDropShadowEffect(this);
    dsEffect->setBlurRadius(8);
    dsEffect->setOffset(0);
    dsEffect->setColor(QColor(0, 0, 0, 60));

    setGraphicsEffect(dsEffect);
}

QString CaptureButton::globalStyleSheet()
{
    return CaptureButton(nullptr).styleSheet();
}

QString CaptureButton::styleSheet() const
{
    // Screenshot+ Zalo theme: white rounded buttons, dark grey icons,
    // pale-blue hover, Zalo-blue (#0068FF by default) when selected.
    // m_mainColor is the accent colour, not the button background.
    const QColor accent =
      m_mainColor.isValid() ? m_mainColor : QColor(0, 104, 255);
    QString sheet =
      QStringLiteral(
        "CaptureButton { border: 1px solid #E1E4EA; border-radius: 8px;"
        " padding: 3px 8px; background-color: #FFFFFF; color: #333333; }"
        "CaptureToolButton { border-radius: 8px; padding: 0; }"
        "CaptureButton:hover { background-color: #E5F0FF;"
        " border-color: #B9D4FF; color: #333333; }"
        "CaptureButton:pressed { background-color: #CCE0FF;"
        " border-color: %1; color: #333333; }")
        .arg(accent.name());
    if (m_active) {
        sheet +=
          QStringLiteral(
            "CaptureButton { background-color: %1; border-color: %1;"
            " color: #FFFFFF; }"
            "CaptureButton:hover { background-color: %2;"
            " border-color: %2; color: #FFFFFF; }"
            "CaptureButton:pressed { background-color: %2;"
            " border-color: %2; color: #FFFFFF; }")
            .arg(accent.name(), accent.darker(115).name());
    }
    return sheet;
}

void CaptureButton::setColor(const QColor& c)
{
    m_mainColor = c;
    setStyleSheet(styleSheet());
}

void CaptureButton::setActive(bool active)
{
    m_active = active;
    setStyleSheet(styleSheet());
}

QColor CaptureButton::m_mainColor;
