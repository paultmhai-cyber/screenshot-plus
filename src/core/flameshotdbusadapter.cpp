// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "flameshotdbusadapter.h"
#include "core/flameshot.h"
#include "core/flameshotdaemon.h"

FlameshotDBusAdapter::FlameshotDBusAdapter(QObject* parent)
  : QDBusAbstractAdaptor(parent)
{}

FlameshotDBusAdapter::~FlameshotDBusAdapter() = default;

void FlameshotDBusAdapter::captureScreen()
{
    Flameshot::instance()->gui(CaptureRequest(CaptureRequest::GRAPHICAL_MODE));
}

bool FlameshotDBusAdapter::attachScreenshotToClipboard(const QByteArray& data)
{
    return FlameshotDaemon::instance()->attachScreenshotToClipboard(data);
}

bool FlameshotDBusAdapter::attachTextToClipboard(const QString& text,
                                                 const QString& notification)
{
    return FlameshotDaemon::instance()->attachTextToClipboard(text,
                                                              notification);
}

bool FlameshotDBusAdapter::attachPin(const QByteArray& data)
{
    return FlameshotDaemon::instance()->attachPin(data);
}
