//
// menubaritem.h
//
#ifndef MENUBARITEM_H
#define MENUBARITEM_H
#include "core/object/object.h"
#include "editor/app/shortcut_listener.h"

class MMenubarItem : public MObject
{
public:
    [[nodiscard]] virtual int     getPriority() const = 0;
    [[nodiscard]] virtual SString getPath()     const = 0;
    virtual void onSelect() = 0;

    // Override to draw any popup/dialog that belongs to this item.
    // Called every frame from MImGuiWindow::drawGUI via drawAllPopups().
    // Default is a no-op so items that have no popup need not override.
    virtual void drawPopup() {}

    // Override to declare a keyboard shortcut for this item.
    // Return a binding with key == EKeyCode::Unknown (the default) to
    // indicate that no shortcut is assigned.
    [[nodiscard]] virtual MShortcutBinding getShortcut() const { return {}; }

    // Override to show a check mark next to the item (e.g. an open window).
    [[nodiscard]] virtual bool isChecked() const { return false; }

    // Override to label the item with something that changes (e.g. "Undo
    // Delete Cube"). Empty (the default) uses the last part of getPath().
    [[nodiscard]] virtual SString getTitle() const { return SString(""); }

    // Override to grey the item out when it can't do anything. Only affects
    // the menu: a shortcut still calls onSelect, which should cope.
    [[nodiscard]] virtual bool isEnabled() const { return true; }

    // Runs onSelect inside an undo scope named after the item, so whatever it
    // changes is one undo step and entities it creates are recorded. The menu
    // bar, context menus and the shortcut listener call this, not onSelect.
    void select();

    // False for items that must not run inside an undo scope (Undo, Redo).
    [[nodiscard]] virtual bool recordsUndo() const { return true; }

public:
    static constexpr int PRIORITY_HIGHEST = -999;
    static constexpr int PRIORITY_REGULAR = 0;
    static constexpr int PRIORITY_LOWEST  = 999;

    static constexpr int MENU_PRIORITY_BASE_FILE = -5000;
    static constexpr int MENU_PRIORITY_BASE_EDIT = -3000;
    static constexpr int MENU_PRIORITY_BASE_WINDOW = 3000;
    static constexpr int MENU_PRIORITY_BASE_HELP = 5000;
};

#endif // MENUBARITEM_H