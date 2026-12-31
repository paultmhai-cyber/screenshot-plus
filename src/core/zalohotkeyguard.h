// SPDX-License-Identifier: GPL-3.0-or-later
// Screenshot+ addition: Zalo hotkey coexistence, Windows first.
//
// Policy (settled with the user):
//  - Never hook/block Zalo's keyboard input.
//  - Zalo not running, or running but clearly at the login screen:
//    Screenshot+ uses its hotkey normally.
//  - Zalo running and likely logged in (or state unknown) while our hotkey
//    duplicates Zalo's Ctrl+Alt+S / Ctrl+Alt+A: warn, suggest Ctrl+Alt+X,
//    and yield the key to Zalo (capture stays available from the tray).
//  - Zalo exits/logs out: Screenshot+ takes the hotkey back automatically.
//
// Detection only inspects process image names and top-level window
// titles/sizes. It never reads chat content or account data. Logged-in
// detection is therefore a heuristic; "unknown" is treated as logged in
// (safe fallback: yield + warn) so Zalo is never blocked.

#pragma once

#include <QString>

enum class ZaloState
{
    NotRunning,
    RunningNotLoggedIn,
    RunningLikelyLoggedIn,
    RunningUnknown,
};

ZaloState detectZaloState();

// True when the configured shortcut duplicates a Zalo capture shortcut.
bool shortcutConflictsWithZalo(const QString& shortcut);
