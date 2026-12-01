//
// about_settings_page.cpp
//
// Editor Settings > About: what this editor is and what it is built on.
// Read-only.
//

#include "imgui.h"

#include "core/engine_version.h"
#include "core/utils/meteor_paths.h"
#include "editor/editorwindows/inspectordrawer/controls/inspector_field.h"
#include "editor/editorwindows/settings/settings_page.h"

class MAboutSettingsPage final : public ISettingsPage
{
public:
    [[nodiscard]] SString getTitle() const override { return "About"; }
    [[nodiscard]] int     getPriority() const override { return 1000; }   // last

    void onDraw() override
    {
        ImGui::TextUnformatted("Meteorite - the Meteor Engine editor");
        ImGui::TextDisabled("Version %s, built %s", ENGINE_VERSION, __DATE__);
        ImGui::Spacing();

        START_FIELD_DRAW("Engine folder")
            ImGui::TextUnformatted(ENGINE_PATH("").c_str());
        END_FIELD_DRAW()
        START_FIELD_DRAW("Project folder")
            ImGui::TextUnformatted(PROJECT_PATH("").c_str());
        END_FIELD_DRAW()

        ImGui::Spacing();
        if (!ImGui::CollapsingHeader("Third-party libraries", ImGuiTreeNodeFlags_DefaultOpen))
            return;

        struct SLibrary { const char* name; const char* licence; };
        static constexpr SLibrary libraries[] = {
            { "SFML",                       "zlib" },
            { "Dear ImGui",                 "MIT" },
            { "ImGui-SFML",                 "MIT" },
            { "ImGuizmo",                   "MIT" },
            { "ImGuiFileDialog",            "MIT" },
            { "RmlUi",                      "MIT" },
            { "FreeType",                   "FreeType License" },
            { "GLEW",                       "Modified BSD / MIT" },
            { "GLM",                        "MIT" },
            { "stb",                        "MIT / Public Domain" },
            { "Assimp",                     "BSD 3-Clause" },
            { "Jolt Physics",               "MIT" },
            { "miniaudio",                  "MIT No Attribution / Public Domain" },
            { "Lua",                        "MIT" },
            { "sol2",                       "MIT" },
            { "spdlog",                     "MIT" },
            { "pugixml",                    "MIT" },
            { "diff-match-patch (STL port)", "Apache-2.0" },
        };
        for (const auto& library : libraries)
        {
            START_FIELD_DRAW(library.name)
                ImGui::TextDisabled("%s", library.licence);
            END_FIELD_DRAW()
        }
    }
};

EDITOR_REGISTER_SETTINGS_PAGE(SETTINGS_GROUP_EDITOR, MAboutSettingsPage)
