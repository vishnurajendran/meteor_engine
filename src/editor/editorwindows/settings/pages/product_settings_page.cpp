//
// product_settings_page.cpp
//
// Project Settings > Product: what a published build is called and where it
// goes. Stored in the project file (.mtproj, see SProjectDescriptor); the
// Publish Game dialog edits the same values and writes them back too.
//

#include <algorithm>
#include <string>

#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"

#include "core/application/application.h"
#include "editor/app/editorapplication.h"
#include "editor/editorwindows/inspectordrawer/controls/inspector_field.h"
#include "editor/editorwindows/settings/settings_page.h"

class MProductSettingsPage final : public ISettingsPage
{
public:
    MProductSettingsPage() { refresh(); }

    [[nodiscard]] SString getTitle() const override { return "Product"; }
    [[nodiscard]] int     getPriority() const override { return 10; }

    void onShow() override
    {
        if (!isDirty())
            refresh();
    }

    void onDraw() override
    {
        // Pick up changes made elsewhere (the Publish dialog) while not editing.
        if (!isDirty())
            refresh();

        START_FIELD_DRAW("Game Name")
            ImGui::InputText("##v", &working.gameName);
        END_FIELD_DRAW()
        START_FIELD_DRAW("Company Name")
            ImGui::InputText("##v", &working.companyName);
        END_FIELD_DRAW()
        START_FIELD_DRAW("Version", "Shown to players, e.g. 1.2.0")
            ImGui::InputText("##v", &working.version);
        END_FIELD_DRAW()
        START_FIELD_DRAW("Build Number")
            if (ImGui::InputInt("##v", &working.buildNumber))
                working.buildNumber = std::max(working.buildNumber, 0);
        END_FIELD_DRAW()
        START_FIELD_DRAW("Output Folder", "Where Publish Game writes the build. Relative paths are inside the project.")
            ImGui::InputTextWithHint("##v", "Builds", &working.outputDirectory);
        END_FIELD_DRAW()
        START_FIELD_DRAW("Max Package Size (MB)", "Assets are split into package files of at most this size.")
            if (ImGui::InputInt("##v", &working.maxPakSizeMB, 64, 256))
                working.maxPakSizeMB = std::clamp(working.maxPakSizeMB, 16, 4096);
        END_FIELD_DRAW()
    }

    [[nodiscard]] bool isDirty() const override { return working != saved; }

    bool save() override
    {
        MEditorApplication* app = editorApp();
        if (!app)
            return false;

        SProjectDescriptor& d    = app->getProjectManager().getMutableDescriptor();
        d.name                   = SString(working.gameName);
        d.publisher              = SString(working.companyName);
        d.version                = SString(working.version);
        d.buildNumber            = working.buildNumber;
        d.publishOutputDirectory = SString(working.outputDirectory);
        d.maxPakSizeMB           = working.maxPakSizeMB;
        if (!app->getProjectManager().saveDescriptor())
            return false;

        saved = working;
        return true;
    }

    void revert() override { working = saved; }

private:
    struct SValues
    {
        std::string gameName;
        std::string companyName;
        std::string version;
        int         buildNumber = 1;
        std::string outputDirectory;
        int         maxPakSizeMB = 512;

        bool operator==(const SValues&) const = default;
    };

    static MEditorApplication* editorApp()
    {
        return dynamic_cast<MEditorApplication*>(MApplication::getAppInstance());
    }

    void refresh()
    {
        MEditorApplication* app = editorApp();
        if (!app)
            return;
        const SProjectDescriptor& d = app->getProjectManager().getDescriptor();
        saved.gameName        = d.name.str();
        saved.companyName     = d.publisher.str();
        saved.version         = d.version.str();
        saved.buildNumber     = d.buildNumber;
        saved.outputDirectory = d.publishOutputDirectory.str();
        saved.maxPakSizeMB    = d.maxPakSizeMB > 0 ? d.maxPakSizeMB : 512;
        working               = saved;
    }

    SValues working;
    SValues saved;
};

EDITOR_REGISTER_SETTINGS_PAGE(SETTINGS_GROUP_PROJECT, MProductSettingsPage)
