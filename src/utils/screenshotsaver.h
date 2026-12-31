// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include <QString>
#include <QWidget>

class QPixmap;

// Screenshot+ saves PNG only: every path below forces a ".png" suffix and
// writes PNG bytes, whatever extension the config or the user asked for,
// and the clipboard always carries PNG image data.
// hardFailure (optional out): true when the PNG could not be written
// (open/write/close error) -- CLI exit codes need the difference from
// a user cancel, which this function never sees.
bool saveToFilesystem(const QPixmap& capture,
                      const QString& path,
                      const QString& messagePrefix = "",
                      bool* hardFailure = nullptr);
QString ShowSaveFileDialog(const QString& title, const QString& directory);
// imageType is kept for call-site compatibility and ignored: always PNG.
// Returns false when PNG encoding failed and nothing was copied; the
// caller must tell the user instead of reporting a successful copy.
bool saveToClipboardMime(const QPixmap& capture, const QString& imageType);

// Arm the Copy+Save handshake before a save whose result the following
// copy must respect. The core export runs SAVE and then COPY as separate
// tasks, so the save outcome is remembered (bound to that exact capture)
// for the copy step:
//   - saved            -> copy, but do not auto-save a second time
//   - dialog cancelled -> do not copy at all (and never save silently)
//   - save failed      -> copy, but do not retry the save silently
// Call this before any export carrying both SAVE and COPY (Copy+Save,
// preset requests, CLI full/screen -p -c). A plain Save does not arm
// it, so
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
// Returns false only when the PNG encode/copy itself failed
// (already reported to the user); a cancelled Copy+Save handshake
// is not a failure. When autoSaveFailed is given it reports a
// failed "save after copy" write separately: the clipboard still
// holds the image (so clipboard hosting must continue), but the
// export as a whole failed and a CLI caller must exit non-zero.
bool saveToClipboard(const QPixmap& capture,
                     bool allowAutoSave = true,
                     bool* autoSaveFailed = nullptr);
// GNOME Wayland: keeps the widget alive until clipboard data is fetched
bool saveToClipboardGnomeWorkaround(const QPixmap& pixmap, QWidget* keepAlive);
// hardFailure (optional out): true only for a real failure (write
// error, copy-path failure), false for success and for the user
// cancelling the save dialog -- CLI exit codes need the difference.
bool saveToFilesystemGUI(const QPixmap& capture,
                         bool* hardFailure = nullptr);
