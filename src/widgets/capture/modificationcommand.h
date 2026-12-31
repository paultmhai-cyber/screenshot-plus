// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include "capturetoolobjects.h"
#include <QRect>
#include <QUndoCommand>

class CaptureWidget;

class ModificationCommand : public QUndoCommand
{
public:
    ModificationCommand(CaptureWidget* captureWidget,
                        const CaptureToolObjects& captureToolObjects,
                        const CaptureToolObjects& captureToolObjectsBackup,
                        const QRect& selectionGeometry = QRect(),
                        const QRect& selectionGeometryBackup = QRect());

    virtual void undo() override;
    virtual void redo() override;

private:
    CaptureToolObjects m_captureToolObjects;
    CaptureToolObjects m_captureToolObjectsBackup;
    // Selection geometry after / before, when the step came from
    // moving or shrinking the selection: undo must restore the
    // frame too, or restored objects land outside it and get cropped.
    QRect m_selectionGeometry;
    QRect m_selectionGeometryBackup;
    CaptureWidget* m_captureWidget;
};
