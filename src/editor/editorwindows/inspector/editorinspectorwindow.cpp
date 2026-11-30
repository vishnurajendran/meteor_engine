#include "editorinspectorwindow.h"
#include "editor/editorwindows/registry/editor_subwindow_registry.h"

#include "asset_inspector.h"
#include "core/engine/assetmanagement/asset/asset.h"
#include "core/engine/assetmanagement/assetmanager/assetmanager.h"
#include "core/engine/entities/spatial/spatial.h"
#include "editor/app/editorapplication.h"
#include "editor/editorwindows/inspectordrawer/inspectordrawer.h"
#include "editor/editor_utils/editor_utility_subsystem.h"

EDITOR_REGISTER_SUBWINDOW("Inspector", "Window/Inspector", MEditorInspectorWindow)

MEditorInspectorWindow::MEditorInspectorWindow()
    : MEditorInspectorWindow(700, 300) {}

MEditorInspectorWindow::MEditorInspectorWindow(int x, int y)
    : MImGuiSubWindow(x, y)
{
    title = "Inspector";
    minSize  = { 820, FLT_MAX };
    MInspectorDrawer::initialise();
}

MEditorInspectorWindow::~MEditorInspectorWindow()
{
    if (auto* undo = MEngineSubsystemRegistry::getSubsystem<MEditorUtilitySubsystem>())
        undo->cancelEdit(this);
}

void MEditorInspectorWindow::onGui(float deltaTime)
{
    if (!MEditorApplication::SelectedObject)
    {
        endEdit();
        return;
    }

    if (auto* assetRef = dynamic_cast<MAsset*>(MEditorApplication::SelectedObject))
    {
        endEdit();
        MAssetInspector::draw(assetRef);
        return;
    }

    if (auto* spatial = dynamic_cast<MSpatialEntity*>(MEditorApplication::SelectedObject))
    {
        if (auto* drawer = MInspectorDrawer::getDrawer(spatial))
        {
            beginEditIfInteracting(spatial);
            drawer->onDraw(spatial);
            endEditIfIdle();
        }
        return;
    }

    endEdit();
    ImGui::TextDisabled("No inspector for this object type.");
}

// ---- Undo ------------------------------------------------------------------------

void MEditorInspectorWindow::beginEditIfInteracting(MSpatialEntity* entity)
{
    auto* undo = MEngineSubsystemRegistry::getSubsystem<MEditorUtilitySubsystem>();
    if (!undo || undo->isEditOpen(this) || !undo->isRecording())
        return;

    // Popups opened from the inspector (combos, menus) count as the inspector:
    // ChildWindows follows the popup hierarchy.
    const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows |
                                                ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    const bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);

    // Press starts a widget; release covers a drop from another window
    // (asset dragged onto a field), which is applied on release.
    bool mouseInput = false;
    for (int button = 0; button < ImGuiMouseButton_COUNT; ++button)
        mouseInput |= ImGui::IsMouseClicked(button) || ImGui::IsMouseReleased(button);

    bool keyInput = ImGui::GetIO().InputQueueCharacters.Size > 0;
    for (int key = ImGuiKey_NamedKey_BEGIN; !keyInput && key < ImGuiKey_NamedKey_END; ++key)
        keyInput = ImGui::IsKeyPressed(static_cast<ImGuiKey>(key), false);

    if ((hovered && mouseInput) || (focused && keyInput))
        undo->beginEdit(this, entity, SString("Edit ") + entity->getName());
}

void MEditorInspectorWindow::endEditIfIdle()
{
    // Still dragging / typing: the edit isn't finished.
    if (!ImGui::IsAnyItemActive())
        endEdit();
}

void MEditorInspectorWindow::endEdit()
{
    if (auto* undo = MEngineSubsystemRegistry::getSubsystem<MEditorUtilitySubsystem>())
        undo->endEdit(this);
}