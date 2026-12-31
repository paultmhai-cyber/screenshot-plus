// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "modificationcommand.h"
#include "capturewidget.h"

ModificationCommand::ModificationCommand(
  CaptureWidget* captureWidget,
  const CaptureToolObjects& captureToolObjects,
  const CaptureToolObjects& captureToolObjectsBackup,
  const QRect& selectionGeometry,
  const QRect& selectionGeometryBackup)
  : m_selectionGeometry(selectionGeometry)
  , m_selectionGeometryBackup(selectionGeometryBackup)
  , m_captureWidget(captureWidget)
{
    m_captureToolObjects = captureToolObjects;
    m_captureToolObjectsBackup = captureToolObjectsBackup;
}

void ModificationCommand::undo()
{
    m_captureWidget->setCaptureToolObjects(m_captureToolObjectsBackup,
                                           m_selectionGeometryBackup);
}

void ModificationCommand::redo()
{
    m_captureWidget->setCaptureToolObjects(m_captureToolObjects,
                                           m_selectionGeometry);
}
