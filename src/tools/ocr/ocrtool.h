// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Screenshot+ contributors

#pragma once

#include "tools/abstractactiontool.h"

// Screenshot+ OCR button: top of the Zalo vertical bar, like Zalo's
// "recognise text in the capture" button. The tool itself only asks
// the capture widget to run OCR on the current selection; the engine
// lives in utils/ocrrecognizer.
class OcrTool : public AbstractActionTool
{
    Q_OBJECT
public:
    explicit OcrTool(QObject* parent = nullptr);

    bool closeOnButtonPressed() const override;

    QIcon icon(const QColor& background, bool inEditor) const override;
    QString name() const override;
    QString description() const override;

    CaptureTool* copy(QObject* parent = nullptr) override;

protected:
    CaptureTool::Type type() const override;

public slots:
    void pressed(CaptureContext& context) override;
};
