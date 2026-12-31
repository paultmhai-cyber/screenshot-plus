// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Paul

#pragma once

#include <QtGlobal>

// Copy+Save handshake timing. Arming and the save step belong to the
// same export, seconds apart at most (widget close, then export). An
// arm whose save never arrived within this window is stale: it must
// not gate a later, unrelated plain Save/Copy (a cancelled plain Save
// would otherwise block the next copy). The window only bounds
// arm -> save-start; sitting in the save dialog itself is unbounded.
namespace CopySaveHandshake {

inline constexpr qint64 kArmExpiryMs = 30000;

inline bool armExpired(bool copyExpected, qint64 armAgeMs)
{
    return copyExpected && armAgeMs > kArmExpiryMs;
}

} // namespace CopySaveHandshake
