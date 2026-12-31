// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include "QtColorWidgets/color_wheel.hpp"
#include <QSpinBox>
#include <QWidget>

class QVBoxLayout;
class QPushButton;
class QLabel;
class QLineEdit;
class ColorGrabWidget;
class QColorPickingEventFilter;
class QSlider;
class QCheckBox;

// Stroke/text/rectangle size range is 1..30 (HAI: thin 1px to bold
// 30px). Pixelate keeps its own 1..8 blur scale, see CaptureWidget.
constexpr int maxToolSize = 30;
constexpr int maxPixelateSize = 8;
constexpr int minSliderWidth = 100;

class SidePanelWidget : public QWidget
{
    Q_OBJECT

    friend class QColorPickingEventFilter;

public:
    /// @param pixmapOrigin logical top-left of the area `p` was captured from
    /// @param displayScale the display's rendering scale
    /// Both are passed on to the colour grabber.
    explicit SidePanelWidget(QPixmap* p,
                             const QPoint& pixmapOrigin,
                             qreal displayScale,
                             QWidget* parent = nullptr);

signals:
    void colorChanged(const QColor& color);
    void toolSizeChanged(int size);
    void togglePanel();
    void showPanel();
    void hidePanel();
    void displayGridChanged(bool display);
    void gridSizeChanged(int size);

public slots:
    void onToolSizeChanged(int tool);
    // Slider/spin range follows the edited tool (Che mờ 1..8, else
    // 1..30); without this the side panel could emit sizes past the
    // blur scale.
    void setToolSizeRange(int maxSize);
    // Disabled while there is nothing to size (no tool / Move tool and
    // no selected object): dragging then would either snap back or
    // show a phantom size that belongs to no bucket.
    void setToolSizeEnabled(bool enabled);
    void onColorChanged(const QColor& color);
    void startColorGrab();

private slots:
    void onColorGrabFinished();
    void onColorGrabAborted();
    void onTemporaryColorUpdated(const QColor& color);

private:
    void finalizeGrab();
    void updateColorNoWheel(const QColor& color);

    bool eventFilter(QObject* obj, QEvent* event) override;
    void hideEvent(QHideEvent* event) override;

    QVBoxLayout* m_layout;
    QPushButton* m_colorGrabButton;
    ColorGrabWidget* m_colorGrabber{};
    color_widgets::ColorWheel* m_colorWheel;
    QLabel* m_colorLabel;
    QLineEdit* m_colorHex;
    QPixmap* m_pixmap;
    QPoint m_pixmapOrigin;
    qreal m_displayScale;
    QColor m_color;
    QColor m_revertColor;
    QSpinBox* m_toolSizeSpin;
    QSlider* m_toolSizeSlider;
    int m_toolSize{};
    int m_maxToolSize = maxToolSize;
    QCheckBox* m_gridCheck{ nullptr };
    QSpinBox* m_gridSizeSpin{ nullptr };
};
