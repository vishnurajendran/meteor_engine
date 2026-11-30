//
// Created by ssj5v on 21-01-2025.
//

#include "menubaritem.h"

#include "editor/editor_utils/editor_utility_subsystem.h"

void MMenubarItem::select()
{
    if (!recordsUndo())
    {
        onSelect();
        return;
    }

    // "Edit/Delete" -> "Delete": the menu path's last part names the step.
    const std::string path  = getPath().str();
    const size_t      slash = path.find_last_of('/');
    UNDO_SCOPE(SString(slash == std::string::npos ? path : path.substr(slash + 1)));
    onSelect();
}
