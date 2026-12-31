// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Paul

#pragma once

#include <QString>

// Canonical shortcut text: no whitespace anywhere. Portable key-sequence
// text ("Ctrl+Alt+S", "Ctrl+X,Ctrl+Y") never contains a space -- the
// space key is spelled "Space" -- so whitespace in a hand-edited config
// (" Ctrl + Alt + S ", or an all-whitespace value) is noise to strip,
// not a different shortcut and not a config error. An all-whitespace
// value normalises to empty, i.e. the shortcut is disabled.
inline QString normalizeShortcutText(const QString& shortcut)
{
    QString normalized;
    normalized.reserve(shortcut.size());
    for (const QChar c : shortcut) {
        if (!c.isSpace()) {
            normalized.append(c);
        }
    }
    return normalized;
}
