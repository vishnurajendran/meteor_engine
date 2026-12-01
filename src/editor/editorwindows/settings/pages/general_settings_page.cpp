//
// general_settings_page.cpp
//
// Editor Settings > General: the ImGui theme colours. Edits are saved
// editor-wide (SEditorThemeColors) and applied on the next start - nothing
// changes on screen until then.
//

#include <cstring>
#include <string>

#include "imgui.h"

#include "editor/editorwindows/inspectordrawer/controls/inspector_field.h"
#include "editor/editorwindows/settings/settings_page.h"
#include "editor/themes/editor_theme_colors.h"
#include "editor/themes/editor_themes.h"

class MGeneralSettingsPage final : public ISettingsPage
{
public:
    MGeneralSettingsPage()
    {
        // The colours in use: the theme plus any saved edits.
        saved   = SEditorThemeColors::fromStyle(ImGui::GetStyle());
        working = saved;
    }

    [[nodiscard]] SString getTitle() const override { return "General"; }
    [[nodiscard]] int     getPriority() const override { return 10; }
    [[nodiscard]] bool    requiresRestart() const override { return true; }

    void onDraw() override
    {
        if (!ImGui::CollapsingHeader("Theme Colours", ImGuiTreeNodeFlags_DefaultOpen))
            return;

        if (ImGui::Button("Reset to Theme Defaults"))
            working = themeDefaults();
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##filter", "Filter colours", filter, sizeof(filter));
        ImGui::Spacing();

        for (int i = 0; i < ImGuiCol_COUNT; ++i)
        {
            const char* name = ImGui::GetStyleColorName(i);
            if (filter[0] && !containsIgnoreCase(name, filter))
                continue;
            ImGui::PushID(i);
            START_FIELD_DRAW(name)
                MInspectorField::ColorSwatch("##c", &working[i].x);
            END_FIELD_DRAW()
            ImGui::PopID();
        }
    }

    [[nodiscard]] bool isDirty() const override
    {
        return std::memcmp(working.data(), saved.data(), sizeof(working)) != 0;
    }

    bool save() override
    {
        if (!SEditorThemeColors::save(working))
            return false;
        saved = working;
        return true;
    }

    void revert() override { working = saved; }

private:
    // The base theme's colours, without the saved edits. Worked out by
    // applying the theme to the live style and putting it straight back.
    static SEditorThemeColors::Colors themeDefaults()
    {
        ImGuiStyle& style  = ImGui::GetStyle();
        const ImGuiStyle current = style;
        MEditorThemes::applyBaseTheme();
        SEditorThemeColors::Colors defaults = SEditorThemeColors::fromStyle(style);
        style = current;
        return defaults;
    }

    static bool containsIgnoreCase(const char* text, const char* query)
    {
        std::string a = text, b = query;
        for (auto& c : a) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        for (auto& c : b) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return a.find(b) != std::string::npos;
    }

    SEditorThemeColors::Colors working{};
    SEditorThemeColors::Colors saved{};
    char                       filter[64] = {};
};

EDITOR_REGISTER_SETTINGS_PAGE(SETTINGS_GROUP_EDITOR, MGeneralSettingsPage)
