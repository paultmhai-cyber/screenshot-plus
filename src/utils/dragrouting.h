// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Paul

#pragma once

// Which drag a left-button mouse move belongs to in the capture widget.
//
// A freshly placed blur frame / number bubble stays selected while its
// own tool is active, so the next press on empty space both starts a
// new object (m_activeTool) and still has the previous object selected.
// Drawing the new object must win over moving the selected one,
// otherwise the previous bubble is dragged along and the new one's
// pointer never follows the mouse.
namespace DragRouting {

enum class Route
{
    None,
    ResizeHandle,
    MoveObject,
    DrawNew,
};

inline Route route(bool hasResizeHandle,
                   bool hasActiveTool,
                   bool activeToolEditMode,
                   bool hasSelectedObject,
                   bool selectedEditableWithActiveTool,
                   bool hasActiveButton)
{
    if (hasResizeHandle) {
        return Route::ResizeHandle;
    }
    if (hasActiveTool && !activeToolEditMode) {
        return Route::DrawNew;
    }
    if (hasSelectedObject &&
        (!hasActiveButton || selectedEditableWithActiveTool)) {
        return Route::MoveObject;
    }
    if (hasActiveTool) {
        return Route::DrawNew;
    }
    return Route::None;
}

// Whether a new-selection drag is still inside the click-jitter
// threshold and must not replace the existing selection yet. With no
// existing selection nothing is protected, so even a sub-threshold
// drag creates the (tiny) region immediately.
inline bool selectionDragBlockedByThreshold(bool hasExistingSelection,
                                            bool pressOutsideExisting,
                                            bool geometryAlreadyReset,
                                            int manhattanDistance,
                                            int dragThreshold)
{
    return !geometryAlreadyReset && hasExistingSelection &&
           pressOutsideExisting && manhattanDistance <= dragThreshold;
}

} // namespace DragRouting
