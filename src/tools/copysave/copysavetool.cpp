// SPDX-License-Identifier: GPL-3.0-or-later
// Screenshot+ addition, based on Flameshot's Copy/Save tools.

#include "copysavetool.h"
#include "utils/screenshotsaver.h"

#include <QPainter>
#include <QPixmap>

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
    // Distinct from the plain Save button (a lone floppy): the copy sheets
    // sit behind a smaller floppy in the corner, so Copy+Save reads as
    // both actions at toolbar size. Composed from the existing material
    // icons; the floppy gets a background-coloured halo so the two glyphs
    // do not merge into one blob.
    const QString path = iconPath(background);
    const QPixmap copyGlyph =
      QIcon(path + QStringLiteral("content-copy.svg")).pixmap(64, 64);
    const QPixmap saveGlyph =
      QIcon(path + QStringLiteral("content-save.svg")).pixmap(64, 64);

    QPixmap canvas(96, 96);
    canvas.fill(Qt::transparent);
    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawPixmap(QRect(0, 0, 68, 68), copyGlyph);
    // Halo behind the floppy, in the button's own background colour.
    painter.setPen(Qt::NoPen);
    painter.setBrush(background.isValid() ? background : Qt::transparent);
    painter.drawRoundedRect(QRect(30, 30, 66, 66), 10, 10);
    painter.drawPixmap(QRect(34, 34, 58, 58), saveGlyph);
    painter.end();
    return QIcon(canvas);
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
    // No selection, no export: never fall back to the full screen. The
    // capture widget guards its shortcuts/buttons the same way; this is
    // the second line of defence.
    if (context.selection.isEmpty()) {
        return;
    }
    emit requestAction(REQ_CLEAR_SELECTION);
    // The export runs SAVE first, then COPY. Arm the handshake so the
    // copy step knows the outcome: saved -> copy without saving again
    // (even when "save after copy" is on); save dialog cancelled ->
    // cancel the whole Copy+Save, no copy and no silent save.
    expectCopyAfterSave();
    context.request.addTask(CaptureRequest::COPY);
    context.request.addSaveTask();
    emit requestAction(REQ_CAPTURE_DONE_OK);
    emit requestAction(REQ_CLOSE_GUI);
}
