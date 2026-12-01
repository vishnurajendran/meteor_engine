//
// delete_selected.h
//
// Edit/Delete (Del): deletes the selected entity and its children.
//

#ifndef DELETE_SELECTED_MENUBAR_ITEM_H
#define DELETE_SELECTED_MENUBAR_ITEM_H
#include "core/engine/input/input.h"
#include "editor/window/menubar/menubaritem.h"

class MDeleteSelectedMenubarItem : public MMenubarItem
{
    DEFINE_OBJECT_SUBCLASS(MDeleteSelectedMenubarItem)
public:
    [[nodiscard]] int     getPriority() const override { return MMenubarItem::MENU_PRIORITY_BASE_EDIT - 9; }
    [[nodiscard]] SString getPath()     const override { return "Edit/Delete"; }
    void onSelect() override;

    [[nodiscard]] MShortcutBinding getShortcut() const override
    {
        return {EKeyCode::Delete};
    }

private:
    static bool registered;
};

#endif // DELETE_SELECTED_MENUBAR_ITEM_H
