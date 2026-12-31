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

#include <optional>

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

// Pure decision for the process snapshot, split out for tests:
// a failed snapshot (nullopt) is RunningUnknown -- yield the
// hotkey -- never NotRunning. Only a successful snapshot with
// zero matching processes proves the other app is not running.
OtherCaptureAppState otherCaptureAppStateForSnapshot(
  std::optional<int> matchingProcessCount);

// Classification of one visible top-level window of the other app, split
// out as a pure function so the heuristic is unit-testable off Windows.
// A large window is the logged-in main window even when its title
// contains "login"/"đăng nhập" (e.g. a chat title): it must never be
// read as the login screen, or Screenshot+ would take the hotkey back
// and block the other app. Only a small, login-sized window whose title
// tightly matches a login pattern counts as Login; anything else is
// Other, which the caller treats as "unknown" (yield), never as
// logged out.
enum class OtherAppWindowKind
{
    Login,
    Main,
    Other,
};

OtherAppWindowKind classifyOtherAppWindow(const QString& title,
                                          int width,
                                          int height);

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
