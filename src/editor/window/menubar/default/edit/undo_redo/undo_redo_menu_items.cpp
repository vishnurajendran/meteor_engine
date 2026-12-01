//
// undo_redo_menu_items.cpp
//

#include "undo_redo_menu_items.h"

#include "imgui.h"

#include "editor/editor_utils/editor_utility_subsystem.h"
#include "editor/window/menubar/menubartree.h"
#include "core/memory/mnew.h"

// A text field (rename box, inspector input, search) has its own undo for
// what is being typed.
static bool textFieldActive()
{
    return ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput;
}

static MEditorUtilitySubsystem* undoSubsystem()
{
    return MEngineSubsystemRegistry::getSubsystem<MEditorUtilitySubsystem>();
}

// "Undo" + " Delete Cube", shortened so a long entity name can't stretch the menu.
static SString actionTitle(const char* verb, const SString& description)
{
    static constexpr size_t MAX_DESCRIPTION = 48;
    if (description.empty())
        return SString(verb);
    std::string text = description.str();
    if (text.size() > MAX_DESCRIPTION)
        text = text.substr(0, MAX_DESCRIPTION - 3) + "...";
    return SString(verb) + " " + text;
}

bool MUndoMenubarItem::registered = []()
{
    MMenubarTreeNode::registerItem(mnew<MUndoMenubarItem>());
    return true;
}();

SString MUndoMenubarItem::getTitle() const
{
    const auto* undo = undoSubsystem();
    return actionTitle("Undo", undo && undo->canUndo() ? undo->getTopUndoDescription() : SString(""));
}

bool MUndoMenubarItem::isEnabled() const
{
    const auto* undo = undoSubsystem();
    return undo && undo->canUndo();
}

void MUndoMenubarItem::onSelect()
{
    if (textFieldActive()) return;
    if (auto* undo = MEngineSubsystemRegistry::getSubsystem<MEditorUtilitySubsystem>())
        undo->undo();
}

bool MRedoMenubarItem::registered = []()
{
    MMenubarTreeNode::registerItem(mnew<MRedoMenubarItem>());
    return true;
}();

SString MRedoMenubarItem::getTitle() const
{
    const auto* undo = undoSubsystem();
    return actionTitle("Redo", undo && undo->canRedo() ? undo->getTopRedoDescription() : SString(""));
}

bool MRedoMenubarItem::isEnabled() const
{
    const auto* undo = undoSubsystem();
    return undo && undo->canRedo();
}

void MRedoMenubarItem::onSelect()
{
    if (textFieldActive()) return;
    if (auto* undo = MEngineSubsystemRegistry::getSubsystem<MEditorUtilitySubsystem>())
        undo->redo();
}
