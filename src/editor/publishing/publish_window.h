//
// publish_window.h
//
// File > Publish Game... - two panes, like the settings windows:
//
//   | Basic      |  Basic                                         |
//   | Scenes     |  game name, version, build, company, output    |
//   | Assets     |                                                |
//   | Packaging  |                                                |
//   | Summary ⚠  |  status ...            [ Save ] [ Publish ]    |
//
//   Basic      game name, version, build number, company, output folder
//   Scenes     every scene with a Pack checkbox; one is the startup scene
//   Assets     the always-pack ("resources") folders to include; the engine's
//              meteor_assets and the always-included types for reference
//   Packaging  pak size, save the open scene first, pack everything
//   Summary    what will be packed and why, and problems found before building
//
// What gets packed is the publish plan (publish_plan.h): ticked scenes and
// everything they reference, ticked resources folders, types found by name.
// The form is read from the .mtproj when the window opens and written back on
// Save or Publish. The progress popup stays with the File menu item.
//

#ifndef PUBLISH_WINDOW_H
#define PUBLISH_WINDOW_H

#include <cstdint>
#include <set>
#include <unordered_map>
#include <vector>

#include "publish_plan.h"
#include "editor/editorwindows/inspectordrawer/controls/inspector_field.h"
#include "editor/window/imgui/imguisubwindow.h"

class MEditorAssetManager;

class MPublishWindow : public MImGuiSubWindow
{
    DEFINE_OBJECT_SUBCLASS(MPublishWindow)

public:
    MPublishWindow();
    MPublishWindow(int x, int y);

    // Reloads the form from the project and shows the window.
    void openFromProject();

    void onGui(float deltaTime) override;

private:
    enum class EPage { Basic, Scenes, Assets, Packaging, Summary, Count };

    struct SProblem
    {
        EInspectorStatus     level = EInspectorStatus::Warning;
        SString              text;
        std::vector<SString> details;   // listed under the problem
    };

    struct SFolderStats { size_t files = 0; bool exists = false; };

    // -- Form <-> project ------------------------------------------------------
    void loadFromProject();
    void saveToProject();
    void markEdited() { dirty = true; planDirty = true; }

    // -- Plan and checks -------------------------------------------------------
    void refreshProject(MEditorAssetManager& assets);   // files, scenes, folders
    void refreshPlan(MEditorAssetManager& assets);
    void validate(const MEditorAssetManager& assets);
    [[nodiscard]] size_t errorCount() const;
    [[nodiscard]] SPublishPlanInput makeInput() const;

    // -- Drawing ---------------------------------------------------------------
    void drawPageList();
    void drawPage(MEditorAssetManager& assets);
    void drawFooter(MEditorAssetManager& assets);
    void drawBasic();
    void drawScenes();
    void drawAssets();
    void drawPackaging();
    void drawSummary();
    void drawFolderDialog();

    bool startPublish(MEditorAssetManager& assets);

    // -- Form ------------------------------------------------------------------
    char outputBuffer[1024]    = {};
    char nameBuffer[256]       = {};
    char versionBuffer[64]     = {};
    char publisherBuffer[256]  = {};
    int  buildNumber           = 1;
    int  maxPakSizeMB          = 512;
    bool saveSceneFirst        = true;
    bool packEverything        = false;

    std::vector<SString> scenes;            // every scene in the project
    std::set<SString>    tickedScenes;
    SString              startupScene;
    char                 sceneFilter[128] = {};

    std::vector<SString> resourceFolders;   // found + configured
    std::set<SString>    tickedFolders;
    char                 newFolderBuffer[256] = {};

    // -- Derived ---------------------------------------------------------------
    SPublishProject                         project;
    SPublishPlan                            plan;
    std::unordered_map<SString, size_t>     sceneAssetCounts;   // assets each scene pulls in
    std::unordered_map<SString, SFolderStats> folderStats;
    std::vector<SProblem>                   problems;
    std::vector<const SString*>             excludedFiles;      // into project.files
    char                                    fileFilter[128] = {};
    bool                                    projectDirty    = true;
    bool                                    planDirty       = true;
    uint64_t                                builtGeneration = 0;

    EPage   page  = EPage::Basic;
    bool    dirty = false;
    SString publishError;
};

#endif // PUBLISH_WINDOW_H
