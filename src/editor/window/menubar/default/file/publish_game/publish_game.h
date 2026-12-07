//
// publish_game.h
//
// File / Publish Game...
//
// Opens the Publish window (editor/publishing/publish_window.h): basic info,
// scenes, assets, packaging and a summary. Publishing there starts
// MGamePublisher; this item shows the modal progress popup that blocks the
// editor until the build finishes, fails or is cancelled.
//

#ifndef PUBLISH_GAME_MENUBAR_ITEM_H
#define PUBLISH_GAME_MENUBAR_ITEM_H

#include "editor/window/menubar/menubaritem.h"

class MPublishGameMenubarItem : public MMenubarItem
{
    DEFINE_OBJECT_SUBCLASS(MPublishGameMenubarItem)
public:
    // After Save Scene As, before Quit.
    [[nodiscard]] int     getPriority() const override { return MENU_PRIORITY_BASE_FILE + 10; }
    [[nodiscard]] SString getPath()     const override { return "File/Publish Game..."; }
    void onSelect()  override;
    void drawPopup() override;

private:
    void drawProgressPopup();

    static bool registered;
};

#endif // PUBLISH_GAME_MENUBAR_ITEM_H
