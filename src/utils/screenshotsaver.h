// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include <QString>
#include <QWidget>

class QPixmap;

// Screenshot+ saves PNG only: every path below forces a ".png" suffix and
// writes PNG bytes, whatever extension the config or the user asked for,
// and the clipboard always carries PNG image data.
bool saveToFilesystem(const QPixmap& capture,
                      const QString& path,
                      const QString& messagePrefix = "");
QString ShowSaveFileDialog(const QString& title, const QString& directory);
// imageType is kept for call-site compatibility and ignored: always PNG.
void saveToClipboardMime(const QPixmap& capture, const QString& imageType);

// Arm the Copy+Save handshake before a save whose result the following
// copy must respect. The core export runs SAVE and then COPY as separate
// tasks, so the save outcome is remembered (bound to that exact capture)
// for the copy step:
//   - saved            -> copy, but do not auto-save a second time
//   - dialog cancelled -> do not copy at all (and never save silently)
//   - save failed      -> copy, but do not retry the save silently
// Call this from Copy+Save (and from the capture widget when a preset
// request carries both SAVE and COPY). A plain Save does not arm it, so
// cancelling a plain Save never blocks a later, unrelated copy.
void expectCopyAfterSave();

// Consume the armed Copy+Save outcome for this capture in THIS
// process. Returns false when the save dialog was cancelled: the
// caller must not copy at all (including via the daemon in
// another process, which cannot see this handshake). Otherwise
// returns true and clears allowAutoSave when the save already ran
// (saved or failed), so the file is never written twice.
bool takeCopySaveOutcome(const QPixmap& capture, bool& allowAutoSave);

// Copy the capture to the clipboard as PNG. When allowAutoSave is true
// the "save after copy" setting may also write the PNG file; pass false
// when the caller has already saved (or is about to) so the file is not
// written twice.
void saveToClipboard(const QPixmap& capture, bool allowAutoSave = true);
// GNOME Wayland: keeps the widget alive until clipboard data is fetched
bool saveToClipboardGnomeWorkaround(const QPixmap& pixmap, QWidget* keepAlive);
bool saveToFilesystemGUI(const QPixmap& capture);
