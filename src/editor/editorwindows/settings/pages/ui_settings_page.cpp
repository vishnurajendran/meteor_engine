//
// ui_settings_page.cpp
//
// Project Settings > UI: how game UI scales with the screen. UI is designed
// at the reference resolution; RmlUi multiplies every `dp` value by the ratio
// the scale mode picks (screen / reference). `px` values never scale.
//
// Stored in the engine settings (uiScaleMode, uiReferenceWidth/Height), so a
// published build gets them from its manifest. Viewports re-read them every
// frame: edits show in the game view straight away, Save keeps them.
//

#include <algorithm>

#include "imgui.h"

#include "core/engine/engine_statics.h"
#include "core/engine/ui/viewport/viewport.h"
#include "editor/editorwindows/inspectordrawer/controls/inspector_field.h"
#include "editor/editorwindows/settings/serialized_settings_page.h"

class MUISettingsPage final : public TSerializedSettingsPage<MEngineSettings>
{
public:
    MUISettingsPage()
        : TSerializedSettingsPage("UI", 25, &MEngineStatics::getEngineSettings,
                                  &MEngineStatics::saveEngineSettings)
    {
    }

protected:
    // Everything is drawn by drawExtra.
    [[nodiscard]] bool showField(const FieldBase& /*field*/) const override { return false; }

    void drawExtra(MEngineSettings& settings) override
    {
        if (!ImGui::CollapsingHeader("Scaling", ImGuiTreeNodeFlags_DefaultOpen))
            return;

        static const char* modeNames[] = {
            "Constant Pixel Size", "Match Width", "Match Height", "Shrink (fit)", "Expand (fill)"
        };
        static const char* modeHelp[] = {
            "No scaling: 1dp is 1 screen pixel at every resolution.",
            "Scale by screen width / reference width.",
            "Scale by screen height / reference height.",
            "Scale by the smaller of the two ratios: the whole reference layout always fits.",
            "Scale by the larger of the two ratios: the layout fills the screen and may overflow.",
        };

        int mode = std::clamp(static_cast<int>(settings.uiScaleMode.get()), 0, IM_ARRAYSIZE(modeNames) - 1);
        START_FIELD_DRAW("Scale Mode")
            if (ImGui::Combo("##scaleMode", &mode, modeNames, IM_ARRAYSIZE(modeNames)))
            {
                settings.uiScaleMode.set(static_cast<EUIScaleMode>(mode));
                markEdited();
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", modeHelp[mode]);
        END_FIELD_DRAW()

        const bool scaling = settings.uiScaleMode.get() != EUIScaleMode::ConstantPixelSize;
        ImGui::BeginDisabled(!scaling);
        int reference[2] = { settings.uiReferenceWidth.get(), settings.uiReferenceHeight.get() };
        START_FIELD_DRAW("Reference Resolution")
            if (ImGui::InputInt2("##reference", reference))
            {
                settings.uiReferenceWidth.set(std::max(1, reference[0]));
                settings.uiReferenceHeight.set(std::max(1, reference[1]));
                markEdited();
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("The screen size the UI is designed at: 1dp is 1 pixel here.");
        END_FIELD_DRAW()
        ImGui::EndDisabled();

        // What the mode gives at a few common sizes.
        ImGui::Spacing();
        ImGui::TextDisabled("%s", modeHelp[mode]);
        if (scaling)
        {
            ImGui::TextDisabled("Values written in dp scale; px values do not.");
            ImGui::Spacing();
            const int sizes[][2] = { { 1280, 720 }, { 1920, 1080 }, { 2560, 1440 }, { 3840, 2160 }, { 2560, 1080 }, { 1280, 1024 } };
            if (ImGui::BeginTable("##preview", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingFixedFit))
            {
                ImGui::TableSetupColumn("Screen");
                ImGui::TableSetupColumn("1dp =");
                ImGui::TableHeadersRow();
                for (const auto& size : sizes)
                {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::Text("%d x %d", size[0], size[1]);
                    ImGui::TableSetColumnIndex(1);
                    ImGui::Text("%.2f px", MViewport::computeDpRatio(size[0], size[1]));
                }
                ImGui::EndTable();
            }
        }
    }
};

EDITOR_REGISTER_SETTINGS_PAGE(SETTINGS_GROUP_PROJECT, MUISettingsPage)
