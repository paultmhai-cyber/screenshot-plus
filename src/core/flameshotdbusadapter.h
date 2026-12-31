// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include <QtDBus/QDBusAbstractAdaptor>

class FlameshotDBusAdapter : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.screenshotplus.ScreenshotPlus")

public:
    explicit FlameshotDBusAdapter(QObject* parent = nullptr);
    virtual ~FlameshotDBusAdapter();

public slots:
    Q_NOREPLY void captureScreen();
    // These return the daemon-side result so a CLI caller can exit
    // non-zero when the copy/pin failed in the daemon instead of
    // reporting success for a message that was merely delivered.
    bool attachScreenshotToClipboard(const QByteArray& data);
    bool attachTextToClipboard(const QString& text,
                               const QString& notification);
    bool attachPin(const QByteArray& data);
};
