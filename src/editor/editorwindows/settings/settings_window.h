//
// settings_window.h
//
// What every settings window shares:
//
//   | [search      ] |  Page title                                  |
//   |  Physics *     |  ...page content...                          |
//   |  Engine        |                                              |
//   |  Product       |                                              |
//   |                |  restart note        [ Revert ] [  Save  ]   |
//
// The tab list holds the pages registered for getPageGroup() (see
// settings_page.h); "*" marks unsaved edits. Save / Revert act on the page
// shown. Pages whose changes need a restart say so; after saving one, the
// note stays until the editor restarts.
//
// Subclasses only name their page group: MProjectSettingsWindow,
// MEditorSettingsWindow.
//

#ifndef METEOR_ENGINE_SETTINGS_WINDOW_H
#define METEOR_ENGINE_SETTINGS_WINDOW_H

#include <memory>
#include <unordered_set>
#include <vector>

#include "settings_page.h"
#include "editor/window/imgui/imguisubwindow.h"

class MSettingsWindow : public MImGuiSubWindow
{
    DEFINE_OBJECT_SUBCLASS(MSettingsWindow)

public:
    MSettingsWindow(int x, int y);
    void onGui(float deltaTime) override;

protected:
    [[nodiscard]] virtual SString getPageGroup() const = 0;

private:
    void createPagesIfNeeded();
    void select(int index);
    void drawTabList();
    void drawPage();
    void drawFooter(ISettingsPage& page);

    std::vector<std::unique_ptr<ISettingsPage>> pages;
    bool                                        pagesCreated = false;
    int                                         selected     = -1;
    char                                        search[64]   = {};

    // Pages saved this session whose changes wait for a restart.
    std::unordered_set<const ISettingsPage*> restartPending;
};

#endif // METEOR_ENGINE_SETTINGS_WINDOW_H
