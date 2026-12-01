//
// physics_settings_page.cpp
//
// Project Settings > Physics: gravity (drawn from the fields), layer names,
// and which layers collide. Saved to PhysicsSettings.xml.
//
// Edits apply to the running physics straight away (the layer masks are read
// live; gravity is pushed to the engine), Save writes them to disk.
//
// The collision grid lists layer 0 and every layer that has been named
// (unnamed slots are hidden); a row's checkboxes are that layer against the
// layers from it onward, so each pair appears once.
//

#include <string>
#include <vector>

#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"

#include "core/engine/engine_statics.h"
#include "core/engine/physics/interface/physics_engine_interface.h"
#include "core/engine/subsystem/subsystem_registry.h"
#include "editor/editorwindows/inspectordrawer/controls/inspector_field.h"
#include "editor/editorwindows/settings/serialized_settings_page.h"

class MPhysicsSettingsPage final : public TSerializedSettingsPage<MPhysicsSettings>
{
public:
    MPhysicsSettingsPage()
        : TSerializedSettingsPage("Physics", 20, &MEngineStatics::getPhysicsSettings,
                                  &MEngineStatics::savePhysicsSettings)
    {
    }

    void onDraw() override
    {
        TSerializedSettingsPage::onDraw();
        syncGravity();   // after edits, and after a Revert
    }

protected:
    void drawExtra(MPhysicsSettings& settings) override
    {
        drawLayerNames(settings);
        drawCollisionMatrix(settings);
    }

private:
    static constexpr unsigned int LAYER_COUNT = 32;

    void syncGravity()
    {
        const MPhysicsSettings* settings = MEngineStatics::getPhysicsSettings();
        auto* physics = MEngineSubsystemRegistry::getSubsystem<IPhysicsEngineSubsystem>();
        if (!settings || !physics)
            return;
        const SVector3 gravity = settings->gravity.get();
        if (hasAppliedGravity && gravity == appliedGravity)
            return;
        physics->setGravity(gravity);
        appliedGravity    = gravity;
        hasAppliedGravity = true;
    }

    SVector3 appliedGravity{ 0.0f };
    bool     hasAppliedGravity = false;

    static bool isNamed(const MPhysicsSettings& settings, unsigned int index)
    {
        return index == 0 || !settings.getLayerName(index).startsWith("Unnamed_Layer_");
    }

    void drawLayerNames(MPhysicsSettings& settings)
    {
        ImGui::Spacing();
        if (!ImGui::CollapsingHeader("Layers", ImGuiTreeNodeFlags_DefaultOpen))
            return;

        for (unsigned int i = 0; i < LAYER_COUNT; ++i)
        {
            ImGui::PushID(static_cast<int>(i));
            START_FIELD_DRAW(SString::format("Layer {0}", SString::fromInt(static_cast<int>(i))).c_str())
                std::string name = settings.getLayerName(i).str();
                ImGui::BeginDisabled(i == 0);   // "Default" is built in
                if (ImGui::InputText("##name", &name, ImGuiInputTextFlags_EnterReturnsTrue) ||
                    (ImGui::IsItemDeactivatedAfterEdit()))
                {
                    settings.setLayerName(i, SString(name));
                    markEdited();
                }
                ImGui::EndDisabled();
            END_FIELD_DRAW()
            ImGui::PopID();
        }
    }

    void drawCollisionMatrix(MPhysicsSettings& settings)
    {
        ImGui::Spacing();
        if (!ImGui::CollapsingHeader("Layer Collisions", ImGuiTreeNodeFlags_DefaultOpen))
            return;

        std::vector<unsigned int> layers;
        for (unsigned int i = 0; i < LAYER_COUNT; ++i)
            if (isNamed(settings, i))
                layers.push_back(i);

        const int columns = static_cast<int>(layers.size()) + 1;
        const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_SizingFixedFit |
                                      ImGuiTableFlags_ScrollX | ImGuiTableFlags_NoHostExtendY;
        if (!ImGui::BeginTable("##collisions", columns, flags))
            return;

        // Column headers are layer numbers (names don't fit); hover for the name.
        ImGui::TableSetupColumn("Layer");
        for (const unsigned int layer : layers)
            ImGui::TableSetupColumn(std::to_string(layer).c_str());
        ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
        for (int column = 0; column < columns; ++column)
        {
            ImGui::TableSetColumnIndex(column);
            ImGui::TableHeader(ImGui::TableGetColumnName(column));
            if (column > 0 && ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", settings.getLayerName(layers[column - 1]).c_str());
        }

        for (size_t row = 0; row < layers.size(); ++row)
        {
            const unsigned int a = layers[row];
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::Text("%u  %s", a, settings.getLayerName(a).c_str());

            for (size_t column = row; column < layers.size(); ++column)
            {
                const unsigned int b = layers[column];
                ImGui::TableSetColumnIndex(static_cast<int>(column) + 1);
                ImGui::PushID(static_cast<int>(a * LAYER_COUNT + b));
                bool collide = settings.shouldLayersCollide(a, b);
                if (ImGui::Checkbox("##c", &collide))
                {
                    settings.setLayersCollide(a, b, collide);
                    markEdited();
                }
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s / %s", settings.getLayerName(a).c_str(), settings.getLayerName(b).c_str());
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }
};

EDITOR_REGISTER_SETTINGS_PAGE(SETTINGS_GROUP_PROJECT, MPhysicsSettingsPage)
