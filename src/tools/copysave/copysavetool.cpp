// SPDX-License-Identifier: GPL-3.0-or-later
// Screenshot+ addition, based on Flameshot's Copy/Save tools.

#include "copysavetool.h"

CopySaveTool::CopySaveTool(QObject* parent)
  : AbstractActionTool(parent)
{}

bool CopySaveTool::closeOnButtonPressed() const
{
    return true;
}

QIcon CopySaveTool::icon(const QColor& background, bool inEditor) const
{
    Q_UNUSED(inEditor)
    return QIcon(iconPath(background) + "content-save.svg");
}

QString CopySaveTool::name() const
{
    return tr("Copy+Save");
}

CaptureTool::Type CopySaveTool::type() const
{
    return CaptureTool::TYPE_COPYSAVE;
}

QString CopySaveTool::description() const
{
    return tr("Copy image to clipboard and save PNG file");
}

CaptureTool* CopySaveTool::copy(QObject* parent)
{
    return new CopySaveTool(parent);
}

void CopySaveTool::pressed(CaptureContext& context)
{
    emit requestAction(REQ_CLEAR_SELECTION);
    context.request.addTask(CaptureRequest::COPY);
    context.request.addSaveTask();
    emit requestAction(REQ_CAPTURE_DONE_OK);
    emit requestAction(REQ_CLOSE_GUI);
}
