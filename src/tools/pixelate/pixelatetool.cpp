// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "pixelatetool.h"
#include "utils/confighandler.h"

#include <QApplication>
#include <QGraphicsBlurEffect>
#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QImage>
#include <QPainter>
#include <array>
#include <cmath>
#include <random>

PixelateTool::PixelateTool(QObject* parent)
  : AbstractTwoPointTool(parent)
{
    m_resizeMode = ResizeMode::Box;
}

QIcon PixelateTool::icon(const QColor& background, bool inEditor) const
{
    Q_UNUSED(inEditor)
    return QIcon(iconPath(background) + "pixelate.svg");
}

QString PixelateTool::name() const
{
    return tr("Pixelate");
}

CaptureTool::Type PixelateTool::type() const
{
    return CaptureTool::TYPE_PIXELATE;
}

QString PixelateTool::description() const
{
    return tr("Set Pixelate as the paint tool.");
}

QRect PixelateTool::boundingRect() const
{
    return QRect(points().first, points().second).normalized();
}

CaptureTool* PixelateTool::copy(QObject* parent)
{
    auto* tool = new PixelateTool(parent);
    copyParams(this, tool);
    return tool;
}

/**
 * Since pixelation does not protect the contents of the pixelated area
 * (see e.g. https://github.com/bishopfox/unredacter),
 * _pseudo-pixelation_ is used:
 *
 * Only colors from the fringe of the selected area are used to generate
 * a pixelation-like effect. The interior of the selected area is not used
 * as an input at all and hence can not be recovered.
 *
 */
void PixelateTool::process(QPainter& painter, const QPixmap& pixmap)
{
    bool useInsecurePixelate = ConfigHandler().insecurePixelate();

    QRect selection = boundingRect().intersected(pixmap.rect());
    if (pixmap.isNull() || selection.isEmpty()) {
        return;
    }
    const auto pixelRatio = pixmap.devicePixelRatio();
    // Scale origin and size separately: QRect(topLeft, bottomRight) is
    // inclusive, so scaling both corners undercounts the size by
    // (pixelRatio - 1) px and the scaled rect's bottom/right edge lands
    // inside the covered area -- fringe sampling then reads covered
    // pixels. Clamp to the pixmap so copy/fringe rects stay in bounds.
    // Floor the origin, ceil the far edge: the scaled rect must
    // cover every device pixel the logical selection touches, at
    // any DPR (125%/150% included). Rounding could leave the last
    // device row/column outside the scaled rect, and the fringe
    // sample below it would then read covered pixels.
    const int scaledLeft =
      static_cast<int>(std::floor(selection.x() * pixelRatio));
    const int scaledTop =
      static_cast<int>(std::floor(selection.y() * pixelRatio));
    const int scaledRight = static_cast<int>(
      std::ceil((selection.x() + selection.width()) * pixelRatio));
    const int scaledBottom = static_cast<int>(
      std::ceil((selection.y() + selection.height()) * pixelRatio));
    QRect selectionScaled(scaledLeft,
                          scaledTop,
                          qMax(1, scaledRight - scaledLeft),
                          qMax(1, scaledBottom - scaledTop));
    selectionScaled = selectionScaled.intersected(pixmap.rect());
    if (selectionScaled.isEmpty()) {
        return;
    }

    // Blur level stays on the old 1..8 scale even if a stored size
    // from the 1..30 stroke range (or an older config) reaches here:
    // beyond 8 the mosaic/noise only gets harsher, not clearer.
    const int level = qBound(1, size(), 8);
    // At least 1x1: a tiny selection must still produce a fully written
    // effect image. Previously width/height could be 0 while effectSize
    // was clamped to 1, so the fill loops below never ran and the
    // uninitialised QImage (garbage colours) was scaled up and drawn.
    const auto width = qMax(
      1, static_cast<int>(selection.width() * (0.5 / qMax(1, level + 1))));
    const auto height = qMax(
      1, static_cast<int>(selection.height() * (0.5 / qMax(1, level + 1))));
    const auto effectSize = QSize(width, height);

    if (useInsecurePixelate) {
        if (level <= 1) {
            auto* blur = new QGraphicsBlurEffect(this);
            blur->setBlurRadius(10);
            auto* item = new QGraphicsPixmapItem(pixmap.copy(selectionScaled));
            item->setGraphicsEffect(blur);

            QGraphicsScene scene;
            scene.addItem(item);

            scene.render(&painter, selection, QRectF());
            blur->setBlurRadius(12);
            // multiple repeat for make blur effect stronger
            scene.render(&painter, selection, QRectF());

        } else {
            auto pixmapPixelated = pixmap.copy(selectionScaled);
            if (!pixmapPixelated.isNull()) {
                pixmapPixelated = pixmapPixelated.scaled(
                  effectSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
                pixmapPixelated = pixmapPixelated.scaled(selection.width(),
                                                         selection.height());
                painter.drawImage(selection, pixmapPixelated.toImage());
            }
        }
    } else {
        // the PRNG is only used for visual effects and NOT part of the security
        // boundary
        std::mt19937 prng(42);

        // noise for the sampling process to avoid only sampling from a small
        // subset of the fringe
        std::normal_distribution<float> sampling_noise(0, 5 * level + 1);

        // additional noise that will be added on top of the effect to avoid
        // generating a monochromatic box when the fringe is monochromatic
        std::normal_distribution<float> noise(0, 0.1f);

        // Only values from the fringe will be used to compute the
        // pseudo-pixelation, and the fringe must lie strictly OUTSIDE the
        // covered area. When the selection touches a pixmap edge there is
        // no fringe on that side: leave it unavailable instead of stepping
        // back inside the selection (the old offset-0 fallback sampled the
        // covered pixels themselves, defeating the pseudo-pixelation).
        // Order: top, bottom, left, right.
        const std::array<QRect, 4> fringeRects = {
            QRect(selectionScaled.left(),
                  selectionScaled.top() - 1,
                  selectionScaled.width(),
                  1),
            QRect(selectionScaled.left(),
                  selectionScaled.bottom() + 1,
                  selectionScaled.width(),
                  1),
            QRect(selectionScaled.left() - 1,
                  selectionScaled.top(),
                  1,
                  selectionScaled.height()),
            QRect(selectionScaled.right() + 1,
                  selectionScaled.top(),
                  1,
                  selectionScaled.height())
        };
        // The painter clip is the capture selection: fringe must lie
        // inside it too. A frame touching the selection border has
        // no fringe on that side -- sampling beyond the border would
        // pull colours from outside the exported area into the
        // mosaic. Without a clip, the whole pixmap is the bound.
        QRect fringeBounds = pixmap.rect();
        if (painter.hasClipping()) {
            const QRect clip = painter.clipBoundingRect().toRect();
            const int clipLeft =
              static_cast<int>(std::floor(clip.x() * pixelRatio));
            const int clipTop =
              static_cast<int>(std::floor(clip.y() * pixelRatio));
            const int clipRight = static_cast<int>(
              std::ceil((clip.x() + clip.width()) * pixelRatio));
            const int clipBottom = static_cast<int>(
              std::ceil((clip.y() + clip.height()) * pixelRatio));
            fringeBounds =
              QRect(clipLeft,
                    clipTop,
                    qMax(0, clipRight - clipLeft),
                    qMax(0, clipBottom - clipTop))
                .intersected(pixmap.rect());
        }
        std::array<QImage, 4> fringe;
        std::array<bool, 4> fringeAvailable = { false, false, false, false };
        for (int i = 0; i < 4; ++i) {
            if (fringeBounds.contains(fringeRects[i])) {
                fringe[i] = pixmap.copy(fringeRects[i]).toImage();
                fringeAvailable[i] =
                  !fringe[i].isNull() && fringe[i].width() > 0 &&
                  fringe[i].height() > 0;
            }
        }

        // Image where the pseudo-pixelation is calculated.
        // This will later be scaled to cover the selected area. Filled
        // first so no pixel can ever be uninitialised, whatever the loops
        // below do.
        QImage pixelated = QImage(effectSize, QImage::Format_RGB32);
        pixelated.fill(Qt::gray);

        // For every pixel of the effect, we consider four projections
        // to the fringe and sample a pixel from there.
        // Then a horizontal and vertical interpolation are calculated.
        std::array<std::array<float, 3>, 4> samples;

        for (int x = 0; x < width; ++x) {
            for (int y = 0; y < height; ++y) {
                float n = noise(prng);

                // relative horizontal resp. vertical position
                float const horizontal = x / (float)width;
                float const vertical = y / (float)height;

                for (int i = 0; i < 4; ++i) {
                    if (!fringeAvailable[i]) {
                        samples[i] = { 0.5f, 0.5f, 0.5f };
                        continue;
                    }
                    QColor const c = fringe[i].pixelColor(
                      std::clamp(
                        static_cast<int>(horizontal * fringe[i].width() +
                                         sampling_noise(prng)),
                        0,
                        fringe[i].width() - 1),
                      std::clamp(
                        static_cast<int>(vertical * fringe[i].height() +
                                         sampling_noise(prng)),
                        0,
                        fringe[i].height() - 1));
                    samples[i][0] = c.redF();
                    samples[i][1] = c.greenF();
                    samples[i][2] = c.blueF();
                }

                // weights of the horizontal resp. vertical interpolation
                // (float division: integer division made both terms 0
                // and the weight a constant 0.5, so the fringe never
                // graded across the covered area)
                float const weight_h =
                  (static_cast<float>(qMin(x, width - x)) /
                   static_cast<float>(width)) -
                  (static_cast<float>(qMin(y, height - y)) /
                   static_cast<float>(height)) +
                  0.5f;

                float const weight_v = 1 - weight_h;

                const bool hasHorizontal = fringeAvailable[2] ||
                                           fringeAvailable[3];
                const bool hasVertical = fringeAvailable[0] ||
                                         fringeAvailable[1];

                // Compute the weighted sum of the vertical and horizontal
                // interpolations. A missing side falls back to the
                // opposite fringe; a missing axis drops out entirely; with
                // no fringe at all (selection covers the whole pixmap) the
                // neutral grey above is kept -- never a covered pixel.
                std::array<int, 3> rgb = { 0, 0, 0 };
                for (int i = 0; i < 3; ++i) {
                    const float horizontalSample =
                      fringeAvailable[2] && fringeAvailable[3]
                        ? (1 - horizontal) * samples[2][i] +
                            horizontal * samples[3][i]
                        : (fringeAvailable[2] ? samples[2][i]
                                              : samples[3][i]);
                    const float verticalSample =
                      fringeAvailable[0] && fringeAvailable[1]
                        ? (1 - vertical) * samples[0][i] +
                            vertical * samples[1][i]
                        : (fringeAvailable[0] ? samples[0][i]
                                              : samples[1][i]);
                    float c;
                    if (hasHorizontal && hasVertical) {
                        c = weight_h * horizontalSample +
                            weight_v * verticalSample;
                    } else if (hasHorizontal) {
                        c = horizontalSample;
                    } else if (hasVertical) {
                        c = verticalSample;
                    } else {
                        c = 0.5f;
                    }
                    c += n;

                    rgb[i] = static_cast<int>(0xff * c);
                    rgb[i] = std::clamp(rgb[i], 0, 0xff);
                }
                QRgb const value = qRgb(rgb[0], rgb[1], rgb[2]);
                pixelated.setPixel(x, y, value);
            }
        }

        pixelated = pixelated.scaled(selection.width(),
                                     selection.height(),
                                     Qt::IgnoreAspectRatio,
                                     Qt::FastTransformation);

        painter.drawImage(selection, pixelated);
    }
}

void PixelateTool::drawSearchArea(QPainter& painter, const QPixmap& pixmap)
{
    Q_UNUSED(pixmap)
    painter.fillRect(boundingRect(), QBrush(Qt::black));
}

void PixelateTool::paintMousePreview(QPainter& painter,
                                     const CaptureContext& context)
{
    Q_UNUSED(context)
    Q_UNUSED(painter)
}

void PixelateTool::pressed(CaptureContext& context)
{
    Q_UNUSED(context)
}
