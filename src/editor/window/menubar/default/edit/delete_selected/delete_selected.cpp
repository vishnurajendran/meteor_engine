//
// delete_selected.cpp
//

#include "delete_selected.h"

#include "imgui.h"

#include "editor/app/editorapplication.h"
#include "editor/editor_utils/editor_utility_subsystem.h"
#include "editor/window/menubar/menubartree.h"
#include "core/memory/mnew.h"

bool MDeleteSelectedMenubarItem::registered = []()
{
    MMenubarTreeNode::registerItem(mnew<MDeleteSelectedMenubarItem>());
    return true;
}();

void MDeleteSelectedMenubarItem::onSelect()
{
    // The shortcut listener doesn't know about ImGui focus: Del in a text
    // field (rename box, inspector input, search) deletes characters.
    if (ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput)
        return;

    DELETE_OBJECT(MEditorApplication::SelectedObject);
}
