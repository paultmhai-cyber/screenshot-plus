// SPDX-License-Identifier: GPL-3.0-or-later
// Screenshot+ addition: hotkey coexistence with other capture apps, Windows first.
//
// Policy (settled with the user):
//  - Never hook/block the other app's keyboard input.
//  - the other app not running, or running but clearly at the login screen:
//    Screenshot+ uses its hotkey normally.
//  - the other app running and likely logged in (or state unknown) while our hotkey
//    duplicates the other app's Ctrl+Alt+S / Ctrl+Alt+A: warn, suggest Ctrl+Alt+X,
//    and yield the key to the other app (capture stays available from the tray).
//  - the other app exits/logs out: Screenshot+ takes the hotkey back automatically.
//  - Process scanning happens ONLY while the configured hotkey duplicates
//    a conflicting hotkey. A non-conflicting hotkey never triggers a scan.
//
// Detection only inspects process image names and top-level window
// titles/sizes. It never reads chat content or account data. Logged-in
// detection is therefore a heuristic; "unknown" is treated as logged in
// (safe fallback: yield + warn) so the other app is never blocked.

#pragma once

#include <QString>

enum class OtherCaptureAppState
{
    NotRunning,
    RunningNotLoggedIn,
    RunningLikelyLoggedIn,
    RunningUnknown,
};

// Callers must only call this when shortcutConflictsWithOtherCaptureApp() is true for
// the configured hotkey; otherwise no process scan should happen at all.
OtherCaptureAppState detectOtherCaptureAppState();

// True when the configured shortcut duplicates the other app's capture shortcut.
bool shortcutConflictsWithOtherCaptureApp(const QString& shortcut);

// Validation for a global (system-wide) hotkey. A global key without a
// real modifier would swallow ordinary typing in every application, so:
//  - empty is allowed (hotkey disabled),
//  - F1-F12 may stand alone (Shift+F1-F12 is fine too),
//  - anything else needs Ctrl, Alt or Meta; Shift alone is NOT enough
//    (Shift+S would eat every capital S system-wide),
//  - a single letter/number/punctuation key is never allowed,
//  - multi-chord sequences are rejected (QHotkey registers one chord).
enum class GlobalShortcutError
{
    None,
    InvalidKey,    // unparseable, or a modifier key on its own
    MultipleChords,
    NeedsModifier, // no Ctrl/Alt/Meta and not F1-F12
};

GlobalShortcutError validateGlobalShortcut(const QString& shortcut);
