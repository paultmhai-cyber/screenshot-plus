// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2021 Yurii Puchkov & Contributors

#include "capturetoolobjects.h"

#define SEARCH_RADIUS_NEAR 3
#define SEARCH_RADIUS_FAR 5
#define SEARCH_RADIUS_TEXT_HANDICAP 5

CaptureToolObjects::CaptureToolObjects(QObject* parent)
  : QObject(parent)
{}

void CaptureToolObjects::append(const QPointer<CaptureTool>& captureTool)
{
    if (!captureTool.isNull()) {
        m_captureToolObjects.append(captureTool->copy(captureTool->parent()));
    }
}

void CaptureToolObjects::insert(int index,
                                const QPointer<CaptureTool>& captureTool)
{
    if (!captureTool.isNull() && index >= 0 &&
        index <= m_captureToolObjects.size()) {
        m_captureToolObjects.insert(index,
                                    captureTool->copy(captureTool->parent()));
    }
}

QPointer<CaptureTool> CaptureToolObjects::at(int index)
{
    if (index >= 0 && index < m_captureToolObjects.size()) {
        return m_captureToolObjects[index];
    }
    return nullptr;
}

void CaptureToolObjects::clear()
{
    m_captureToolObjects.clear();
}

QList<QPointer<CaptureTool>> CaptureToolObjects::captureToolObjects()
{
    return m_captureToolObjects;
}

int CaptureToolObjects::size()
{
    return m_captureToolObjects.size();
}

void CaptureToolObjects::removeAt(int index)
{
    if (index >= 0 && index < m_captureToolObjects.size()) {
        m_captureToolObjects.removeAt(index);
    }
}

int CaptureToolObjects::find(const QPoint& pos, QSize captureSize)
{
    if (m_captureToolObjects.empty()) {
        return -1;
    }
    QPixmap pixmap(captureSize);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    // first attempt to find at exact position
    int radius = SEARCH_RADIUS_NEAR;
    int index = findWithRadius(painter, pixmap, pos, radius);
    if (-1 == index) {
        // second attempt to find at position with radius
        radius = SEARCH_RADIUS_FAR;
        pixmap.fill(Qt::transparent);
        index = findWithRadius(painter, pixmap, pos, radius);
    }
    return index;
}

int CaptureToolObjects::findWithRadius(QPainter& painter,
                                       QPixmap& pixmap,
                                       const QPoint& pos,
                                       int radius)
{
    for (int index = m_captureToolObjects.size() - 1; index >= 0; --index) {
        auto toolItem = m_captureToolObjects.at(index);
        if (!toolItem) {
            continue;
        }
        int currentRadius = radius;
        if (toolItem->type() == CaptureTool::TYPE_TEXT) {
            if (currentRadius > SEARCH_RADIUS_NEAR) {
                // Text was already searched with the wider handicap
                // radius in the near pass; skip it here WITHOUT
                // drawing it, so its pixels cannot contaminate the
                // object underneath in this far pass.
                continue;
            }
            // Text has spaces inside, so search it with a bigger radius.
            currentRadius += SEARCH_RADIUS_TEXT_HANDICAP;
        }
        // Isolate each object: clear the search pixmap and restore
        // painter state between objects, otherwise pixels (and pen /
        // clip state) from the object above leak into the search for
        // the object below and it matches where it was never drawn.
        pixmap.fill(Qt::transparent);
        painter.save();
        toolItem->drawSearchArea(painter, pixmap);
        painter.restore();
        const QImage image = pixmap.toImage();

        // Clamp the search window into the image: pos can sit on or
        // outside an edge (click at the capture border), and
        // QImage::pixel() outside the rect is undefined behaviour.
        const QRect searchRect =
          QRect(pos.x() - currentRadius,
                pos.y() - currentRadius,
                currentRadius * 2 + 1,
                currentRadius * 2 + 1)
            .intersected(image.rect());
        for (int x = searchRect.left(); x <= searchRect.right(); ++x) {
            for (int y = searchRect.top(); y <= searchRect.bottom(); ++y) {
                if (image.pixel(x, y) != 0) {
                    return index;
                }
            }
        }
    }
    return -1;
}

CaptureToolObjects& CaptureToolObjects::operator=(
  const CaptureToolObjects& other)
{
    // remove extra items for this if size is bigger
    while (this->m_captureToolObjects.size() >
           other.m_captureToolObjects.size()) {
        this->m_captureToolObjects.removeLast();
    }

    int count = 0;
    for (const auto& item : other.m_captureToolObjects) {
        QPointer<CaptureTool> itemCopy = item->copy(item->parent());
        if (count < this->m_captureToolObjects.size()) {
            this->m_captureToolObjects[count] = itemCopy;
        } else {
            this->m_captureToolObjects.append(itemCopy);
        }
        count++;
    }
    return *this;
}
