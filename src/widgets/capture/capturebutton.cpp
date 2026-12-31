// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "capturebutton.h"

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
    // No per-button shadow: the black bar behind the buttons (see
    // ButtonHandler) carries the shadow for the whole bar.
}

QString CaptureButton::globalStyleSheet()
{
    return CaptureButton(nullptr).styleSheet();
}

QString CaptureButton::styleSheet() const
{
    // Screenshot+ compact black-bar layout: buttons sit on a black (#1A1A1A) bar, so
    // they are transparent with white glyphs, a pale wash on hover and
    // accent blue (#0068FF by default) for the selected tool.
    // m_mainColor is the accent colour, not the button background.
    const QColor accent =
      m_mainColor.isValid() ? m_mainColor : QColor(0, 104, 255);
    QString sheet = QStringLiteral(
      "CaptureButton { border: none; border-radius: 8px;"
      " padding: 3px 8px; background-color: transparent; color: #FFFFFF; }"
      "CaptureToolButton { border-radius: 8px; padding: 0; }"
      "CaptureButton:hover { background-color: rgba(255, 255, 255, 36);"
      " color: #FFFFFF; }"
      "CaptureButton:pressed { background-color: rgba(255, 255, 255, 64);"
      " color: #FFFFFF; }");
    if (m_active) {
        sheet +=
          QStringLiteral(
            "CaptureButton { background-color: %1; color: #FFFFFF; }"
            "CaptureButton:hover { background-color: %2; color: #FFFFFF; }"
            "CaptureButton:pressed { background-color: %2;"
            " color: #FFFFFF; }")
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
