//
// undo_redo_menu_items.h
//
// Edit/Undo (Ctrl+Z) and Edit/Redo (Ctrl+Y). See MEditorUtilitySubsystem.
//

#ifndef UNDO_REDO_MENU_ITEMS_H
#define UNDO_REDO_MENU_ITEMS_H
#include "core/engine/input/input.h"
#include "editor/window/menubar/menubaritem.h"

class MUndoMenubarItem : public MMenubarItem
{
    DEFINE_OBJECT_SUBCLASS(MUndoMenubarItem)
public:
    [[nodiscard]] int     getPriority() const override { return MMenubarItem::MENU_PRIORITY_BASE_EDIT - 16; }
    [[nodiscard]] SString getPath()     const override { return "Edit/Undo"; }
    [[nodiscard]] MShortcutBinding getShortcut() const override { return {EKeyCode::Z, true}; }
    // Undo itself must not run inside an undo scope.
    [[nodiscard]] bool recordsUndo() const override { return false; }
    // "Undo Delete Cube"; greyed out when there is nothing to undo.
    [[nodiscard]] SString getTitle() const override;
    [[nodiscard]] bool    isEnabled() const override;
    void onSelect() override;
private:
    static bool registered;
};

class MRedoMenubarItem : public MMenubarItem
{
    DEFINE_OBJECT_SUBCLASS(MRedoMenubarItem)
public:
    [[nodiscard]] int     getPriority() const override { return MMenubarItem::MENU_PRIORITY_BASE_EDIT - 15; }
    [[nodiscard]] SString getPath()     const override { return "Edit/Redo"; }
    [[nodiscard]] MShortcutBinding getShortcut() const override { return {EKeyCode::Y, true}; }
    [[nodiscard]] bool recordsUndo() const override { return false; }
    [[nodiscard]] SString getTitle() const override;
    [[nodiscard]] bool    isEnabled() const override;
    void onSelect() override;
private:
    static bool registered;
};

#endif // UNDO_REDO_MENU_ITEMS_H
