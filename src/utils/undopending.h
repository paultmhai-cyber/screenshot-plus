// SPDX-License-Identifier: GPL-3.0-or-later
// Screenshot+ addition: pending object-edit / undo-push decisions,
// kept pure so they can be unit-tested without a GUI.

#pragma once

namespace UndoPending {

// A pending colour/size edit of a selected object must be flushed as
// its own undo step before another operation overwrites the shared
// backup, and before undo/redo themselves.
inline bool shouldFlushPendingEdit(bool pendingEdit, int backupSize)
{
    return pendingEdit && backupSize > 0;
}

// Never push a phantom command whose backup is empty while objects
// exist: undoing it would delete every annotation. The one legitimate
// empty backup is creating the very first object, which the caller
// flags explicitly. An empty-to-empty command is never useful.
inline bool shouldPushUndoState(int currentSize,
                                int backupSize,
                                bool allowEmptyBackup)
{
    if (currentSize == 0 && backupSize == 0) {
        return false;
    }
    if (backupSize == 0 && currentSize > 0 && !allowEmptyBackup) {
        return false;
    }
    return true;
}

} // namespace UndoPending
