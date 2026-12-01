#include "editorhierarchywindow.h"
#include "editor/editorwindows/registry/editor_subwindow_registry.h"
#include "imgui.h" // must precede ImGuizmo.h and any header that pulls it in
#include "imgui-SFML.h"
#include <algorithm>
#include <filesystem>
#include "../../../default_engine_icon_paths.h"
#include "core/engine/3d/staticmesh/staticmesh.h"
#include "core/engine/3d/skeletal/skeletal_mesh_entity.h"
#include "core/engine/audio/audio_entity/audio_listener_entity.h"
#include "core/engine/audio/audio_entity/audio_source_entity.h"
#include "core/engine/camera/camera_spatial_entity.h"
#include "core/engine/composition/composition_utility.h"
#include "core/engine/entities/spatial/spatial.h"
#include "core/engine/lighting/ambient/ambient_light.h"
#include "core/engine/lighting/directional/directional_light.h"
#include "core/engine/lighting/dynamiclights/point_light/point_light.h"
#include "core/engine/lighting/dynamiclights/spot_light/spot_light.h"
#include "core/engine/physics/entities/box_collision_body_entity.h"
#include "core/engine/physics/entities/capsule_collision_body_entity.h"
#include "core/engine/physics/entities/convexhull_collision_body_entity.h"
#include "core/engine/physics/entities/cylinder_collision_body_entity.h"
#include "core/engine/physics/entities/mesh_collision_body_entity.h"
#include "core/engine/physics/entities/sphere_collision_body_entity.h"
#include "core/engine/skybox/procedural_sky/procedural_sky.h"
#include "core/engine/skybox/skybox.h"
#include "editor/app/editorapplication.h"
#include "editor/editor_utils/engine_textures.h"
#include "editor/editor_utils/entity_duplicator.h"
#include "editor/editor_utils/editor_utility_subsystem.h"
#include "editor/editor_utils/asset_drop_spawner.h"
#include "editor/editorwindows/inspectordrawer/controls/asset_reference_controls.h"
#include "editor/window/menubar/menubartree.h"

EDITOR_REGISTER_SUBWINDOW("Hierarchy", "Window/Hierarchy", MEditorHierarchyWindow)

// --- Palette ------------------------------------------------------------------
static constexpr ImVec4 COL_SELECTED     = {0.172f, 0.365f, 0.808f, 0.70f};
static constexpr ImVec4 COL_SEL_HOVER    = {0.216f, 0.431f, 0.902f, 0.80f};
static constexpr ImVec4 COL_SEL_ACTIVE   = {0.216f, 0.431f, 0.902f, 0.90f};
static constexpr ImVec4 COL_HOVER        = {1.000f, 1.000f, 1.000f, 0.07f};
static constexpr ImVec4 COL_TRANSPARENT  = {0.000f, 0.000f, 0.000f, 0.00f};
static constexpr ImU32  COL_DROP_OUTLINE = IM_COL32(82, 130, 255, 255);
static constexpr ImU32  COL_INSERT_LINE  = IM_COL32(82, 160, 255, 255);
static constexpr ImU32  COL_SCENE_HEADER = IM_COL32(50, 50, 55, 255);
static constexpr ImU32  COL_TOOLBAR_BG   = IM_COL32(45, 45, 45, 255);
static constexpr ImU32  COL_SEPARATOR    = IM_COL32(55, 55, 55, 255);
static constexpr ImVec4 COL_TEXT_MATCH   = {1.0f, 0.85f, 0.3f, 1.0f};
static constexpr ImU32  COL_TREE_LINE    = IM_COL32(70, 70, 70, 140);

// --- Composition (prefab) instance tint ----------------------------------------
// Same hue as the selection blue, much fainter — reads as "linked", not "selected".
static constexpr ImVec4 COL_TEXT_COMPOSITION = {0.55f, 0.72f, 1.00f, 1.00f};
static constexpr ImU32  ROW_COMPOSITION_BG   = IM_COL32(55, 110, 230, 24);

// --- Console-style row colours ------------------------------------------------
static constexpr ImU32  ROW_SELECTED_BG  = IM_COL32(60,  90,  160, 80);
static constexpr ImU32  ROW_HOVER_BG     = IM_COL32(255, 255, 255, 12);
static constexpr ImU32  ROW_ALT_BG       = IM_COL32(255, 255, 255, 4);
static constexpr float  BORDER_STRIP_W   = 3.0f;

// --- Entity type border-strip colours -----------------------------------------
static constexpr ImU32  STRIP_SPATIAL    = IM_COL32(60,  140, 220, 160);  // blue
static constexpr ImU32  STRIP_LIGHT      = IM_COL32(220, 180,  40, 180);  // amber
static constexpr ImU32  STRIP_CAMERA     = IM_COL32(100, 200, 100, 160);  // green
static constexpr ImU32  STRIP_MESH       = IM_COL32(60,  160, 200, 160);  // teal
static constexpr ImU32  STRIP_AUDIO      = IM_COL32(180,  80, 180, 160);  // purple
static constexpr ImU32  STRIP_SKYBOX     = IM_COL32(100, 160, 220, 160);  // sky
static constexpr ImU32  STRIP_COLLISION  = IM_COL32(210,  90,  60, 160);  // red-orange

MEditorHierarchyWindow::MEditorHierarchyWindow() : MEditorHierarchyWindow(300, 600) {}

MEditorHierarchyWindow::MEditorHierarchyWindow(int x, int y) : MImGuiSubWindow(x, y)
{
    title = "Hierarchy";
    // Toolbar, tree and status bar are edge-to-edge bands; each pads itself.
    windowPadding = ImVec2(0.0f, 0.0f);

    // mesh
    typeToIcon[MStaticMeshEntity::staticTypeInfo()] = loadEngineTexture(SEngineAssetIconPaths::LOWRES_TEX_STATICMESH);
    typeToIcon[MSkeletalMeshEntity::staticTypeInfo()] = loadEngineTexture(SEngineAssetIconPaths::LOWRES_TEX_STATICMESH);

    // lights
    typeToIcon[MDirectionalLight::staticTypeInfo()] = loadEngineTexture(SEngineAssetIconPaths::LOWRES_TEX_DIRECTIONAL_LIGHT);
    typeToIcon[MPointLight::staticTypeInfo()] = loadEngineTexture(SEngineAssetIconPaths::LOWRES_TEX_POINT_LIGHT);
    typeToIcon[MSpotLight::staticTypeInfo()] = loadEngineTexture(SEngineAssetIconPaths::LOWRES_TEX_SPOT_LIGHT);
    typeToIcon[MAmbientLightEntity::staticTypeInfo()] = loadEngineTexture(SEngineAssetIconPaths::LOWRES_TEX_AMBIENT_LIGHT);

    // audio
    typeToIcon[MAudioListener::staticTypeInfo()] = loadEngineTexture(SEngineAssetIconPaths::LOWRES_TEX_AUDIO_LISTENER);
    typeToIcon[MAudioSource::staticTypeInfo()] = loadEngineTexture(SEngineAssetIconPaths::LOWRES_TEX_AUDIO_SOURCE);

    // skybox
    typeToIcon[MSkyboxEntity::staticTypeInfo()] = loadEngineTexture(SEngineAssetIconPaths::LOWRES_TEX_SKY);
    typeToIcon[MProceduralSkyboxEntity::staticTypeInfo()] = loadEngineTexture(SEngineAssetIconPaths::LOWRES_TEX_PROC_SKY);

    // camera
    typeToIcon[MCameraEntity::staticTypeInfo()] = loadEngineTexture(SEngineAssetIconPaths::LOWRES_TEX_CAMERA);

    // collision
    typeToIcon[MBoxCollisionBody::staticTypeInfo()] = loadEngineTexture(SEngineAssetIconPaths::LOWRES_TEX_COLLISION_BOX);
    typeToIcon[MSphereCollisionBody::staticTypeInfo()] = loadEngineTexture(SEngineAssetIconPaths::LOWRES_TEX_COLLISION_SPHERE);
    typeToIcon[MCylinderCollisionBody::staticTypeInfo()] = loadEngineTexture(SEngineAssetIconPaths::LOWRES_TEX_COLLISION_CYLINDER);
    typeToIcon[MCapsuleCollisionBody::staticTypeInfo()] = loadEngineTexture(SEngineAssetIconPaths::LOWRES_TEX_COLLISION_CAPSULE);
    typeToIcon[MMeshCollisionBody::staticTypeInfo()] = loadEngineTexture(SEngineAssetIconPaths::LOWRES_TEX_COLLISION_MESH);
    typeToIcon[MConvexHullCollisionBody::staticTypeInfo()] = loadEngineTexture(SEngineAssetIconPaths::LOWRES_TEX_COLLISION_CONVEXHULL);


    // default
    loadEngineTexture(sceneTex,  SEngineAssetIconPaths::LOWRES_TEX_SCENE);
    loadEngineTexture(entityTex, SEngineAssetIconPaths::LOWRES_TEX_SPATIAL);

    sceneTexSize  = sf::Vector2f(sceneTex.getSize().x, sceneTex.getSize().y);
    entityTexSize = sf::Vector2f(entityTex.getSize().x, entityTex.getSize().y);
}


static ImU32 getEntityStripColor(MSpatialEntity* entity)
{
    if (!entity) return STRIP_SPATIAL;
    const auto& info = entity->typeInfo();
    if (info == MStaticMeshEntity::staticTypeInfo() ||
        info == MSkeletalMeshEntity::staticTypeInfo())      return STRIP_MESH;
    if (info == MDirectionalLight::staticTypeInfo() ||
        info == MPointLight::staticTypeInfo()       ||
        info == MSpotLight::staticTypeInfo()        ||
        info == MAmbientLightEntity::staticTypeInfo())      return STRIP_LIGHT;
    if (info == MCameraEntity::staticTypeInfo())             return STRIP_CAMERA;
    if (info == MAudioListener::staticTypeInfo() ||
        info == MAudioSource::staticTypeInfo())              return STRIP_AUDIO;
    if (info == MSkyboxEntity::staticTypeInfo() ||
        info == MProceduralSkyboxEntity::staticTypeInfo())   return STRIP_SKYBOX;
    if (info == MBoxCollisionBody::staticTypeInfo()      ||
        info == MSphereCollisionBody::staticTypeInfo()   ||
        info == MCylinderCollisionBody::staticTypeInfo() ||
        info == MCapsuleCollisionBody::staticTypeInfo()  ||
        info == MMeshCollisionBody::staticTypeInfo()     ||
        info == MConvexHullCollisionBody::staticTypeInfo()) return STRIP_COLLISION;
    return STRIP_SPATIAL;
}

// Layout: three bands stacked with no gaps, flush with the window edges
// (the window itself has no padding):
//   [ toolbar   ] fixed height, + button and search
//   [ tree      ] fills the rest, padded inside
//   [ status    ] fixed height, entity count / selection
static constexpr float HIER_TOOLBAR_H = 32.0f;
static constexpr float HIER_STATUS_H  = 22.0f;
static constexpr float HIER_PAD_X     = 8.0f;   // inner horizontal padding of every band
static constexpr float HIER_TREE_PAD  = 4.0f;   // padding around the tree rows

// Draws the Add menu. Anything an item creates goes under `parent` (when there
// is one) and is selected. Add items create entities at the scene root, so
// new roots are found by comparing the root list before and after.
static void renderAddMenuUnder(MMenubarTreeNode* addNode, MSpatialEntity* parent)
{
    auto* sceneManager = MEngineSubsystemRegistry::getSubsystem<MSceneManager>();
    MScene* scene = sceneManager ? sceneManager->getActiveScene() : nullptr;

    std::vector<MSpatialEntity*> before;
    if (scene && parent) before = scene->getRootEntities();

    addNode->renderAsContextMenu();

    if (!scene || !parent) return;

    std::vector<MSpatialEntity*> added;
    for (auto* e : scene->getRootEntities())
        if (e != parent && std::ranges::find(before, e) == before.end())
            added.push_back(e);

    for (auto* e : added)
        e->setParent(parent);   // keeps local transform: spawns at the parent
    if (!added.empty())
        MEditorApplication::SelectedObject = added.back();
}

static MSpatialEntity* selectedEntity()
{
    return dynamic_cast<MSpatialEntity*>(MEditorApplication::SelectedObject);
}

void MEditorHierarchyWindow::onGui(float deltaTime)
{
    auto* scene = MEngineSubsystemRegistry::getSubsystem<MSceneManager>()->getActiveScene();

    // No vertical gap between the bands.
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, 0.0f));

    drawToolbar();

    // Reset the visible-row counter used for alternating row tints
    hierRowIdx = 0;

    // ---- Tree -------------------------------------------------------------
    // Negative height = fill the window except the status bar.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(HIER_TREE_PAD, HIER_TREE_PAD));
    ImGui::BeginChild("##hier_tree",
                      ImVec2(0.0f, -HIER_STATUS_H),
                      ImGuiChildFlags_AlwaysUseWindowPadding,
                      ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::PopStyleVar();

    // Tighten indent and row padding for the whole tree.
    // ImGui defaults (IndentSpacing=21, FramePadding.y=3) are sized for
    // general-purpose UIs; a hierarchy panel needs compact rows.
    ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing, 12.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,  ImVec2(2.0f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,   ImVec2(4.0f, 1.0f));

    if (scene)
        drawSceneRoot(scene);
    else
        ImGui::TextDisabled("No active scene.");

    // Click on empty space -> deselect
    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
        !ImGui::IsAnyItemHovered())
    {
        MEditorApplication::SelectedObject = nullptr;
    }

    // Right-click on empty space -> open the add/create context menu
    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Right) &&
        !ImGui::IsAnyItemHovered())
    {
        rightClickedEntity = nullptr;
        ImGui::OpenPopup("##hierarchy_bg_ctx");
    }

    if (ImGui::BeginPopup("##hierarchy_bg_ctx"))
    {
        ImGui::TextDisabled("Create");
        ImGui::Separator();
        if (auto* addNode = MMenubarTreeNode::getNodeAtPath("Add"))
            renderAddMenuUnder(addNode, selectedEntity());
        ImGui::Separator();
        // Empty space: paste at the end of the scene root.
        auto* editorUtility = MEngineSubsystemRegistry::getSubsystem<MEditorUtilitySubsystem>();
        if (ImGui::MenuItem("Paste", "Ctrl+V", false, editorUtility && editorUtility->canPaste(nullptr)))
            PASTE(nullptr);
        ImGui::EndPopup();
    }

    // Pop before EndChild so the child is laid out in the parent with the
    // band spacing (0), not the tree's row spacing.
    ImGui::PopStyleVar(3); // IndentSpacing, FramePadding, ItemSpacing
    ImGui::EndChild();

    // Asset dropped on empty space in the tree → new entity at the scene root.
    // Rows are smaller targets, so a drop on a row is handled by the row instead.
    if (scene && ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* payload =
                ImGui::AcceptDragDropPayload(MAssetReferenceControl::ASSET_REF_TARGET_KEY.c_str()))
        {
            MAssetDropSpawner::spawn(SString(static_cast<const char*>(payload->Data)));
        }

        // Entity dropped on empty space -> unparent it, to the end of the scene root.
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("HIERARCHY_ENTITY"))
        {
            if (auto* src = *static_cast<MSpatialEntity**>(payload->Data))
            {
                UNDO_EDIT(src, SString("Unparent ") + src->getName());
                scene->insertRootEntityAt(src, static_cast<int>(scene->getRootEntities().size()));
            }
            draggedEntity = dropTargetEntity = nullptr;
        }
        ImGui::EndDragDropTarget();
    }

    // ---- Status bar -------------------------------------------------------
    // Height 0 = whatever is left, which is exactly HIER_STATUS_H.
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(COL_TOOLBAR_BG));
    ImGui::BeginChild("##hier_status", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    {
        const ImVec2 pos  = ImGui::GetWindowPos();
        const ImVec2 size = ImGui::GetWindowSize();
        ImGui::GetWindowDrawList()->AddLine(pos, {pos.x + size.x, pos.y}, COL_SEPARATOR);

        if (scene)
        {
            ImGui::SetCursorPos({HIER_PAD_X, (size.y - ImGui::GetTextLineHeight()) * 0.5f});
            const int n   = countVisibleEntities(scene);
            auto*     sel = MEditorApplication::SelectedObject;
            if (sel) ImGui::Text("%d entities  |  %s", n, sel->getName().c_str());
            else     ImGui::Text("%d entities", n);
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();

    ImGui::PopStyleVar(); // band ItemSpacing
}


void MEditorHierarchyWindow::drawToolbar()
{
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(COL_TOOLBAR_BG));
    ImGui::BeginChild("##hier_toolbar", ImVec2(0.0f, HIER_TOOLBAR_H), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    // Controls centred vertically, HIER_PAD_X in from both sides.
    ImGui::SetCursorPos({HIER_PAD_X, (HIER_TOOLBAR_H - ImGui::GetFrameHeight()) * 0.5f});

    if (ImGui::Button("  +  "))
        ImGui::OpenPopup("##create_menu");

    if (ImGui::BeginPopup("##create_menu"))
    {
        ImGui::TextDisabled("Create");
        ImGui::Separator();
        if (auto* addNode = MMenubarTreeNode::getNodeAtPath("Add"))
            renderAddMenuUnder(addNode, selectedEntity());
        ImGui::EndPopup();
    }

    ImGui::SameLine(0.0f, HIER_PAD_X);
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - HIER_PAD_X);
    ImGui::InputTextWithHint("##search", "Search entities...",
                              searchBuffer, sizeof(searchBuffer));

    // Bottom edge, matching the status bar's top edge.
    const ImVec2 pos  = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    ImGui::GetWindowDrawList()->AddLine({pos.x, pos.y + size.y - 1.0f},
                                        {pos.x + size.x, pos.y + size.y - 1.0f}, COL_SEPARATOR);

    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void MEditorHierarchyWindow::drawSceneRoot(MScene* scene)
{
    // Tinted background for the scene node row
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled(
        p,
        {p.x + ImGui::GetContentRegionAvail().x, p.y + ImGui::GetFrameHeightWithSpacing()},
        COL_SCENE_HEADER);

    bool open = ImGui::TreeNodeEx(
        ("##scene_" + scene->getGUID().str()).c_str(),
        ImGuiTreeNodeFlags_SpanFullWidth |
        ImGuiTreeNodeFlags_DefaultOpen   |
        ImGuiTreeNodeFlags_OpenOnArrow);

    ImGui::SameLine(0, 4);
    ImGui::Image(sceneTex, sceneTexSize);
    ImGui::SameLine(0, 5);

    // Show * indicator when scene has unsaved changes.
    if (scene->isDirty())
    {
        SString dirtyName = scene->getName() + STR(" *");
        ImGui::TextUnformatted(dirtyName.c_str());
    }
    else
    {
        ImGui::TextUnformatted(scene->getName().c_str());
    }
    ImGui::Spacing();

    if (open)
    {
        for (auto* root : scene->getRootEntities())
        {
            // Skip entities that were reparented but not yet removed from
            // the scene's root list — avoids drawing them twice.
            if (root->getParent()) continue;
            drawEntityRow(root);
        }
        ImGui::TreePop();
    }
}

void MEditorHierarchyWindow::drawEntityRow(MSpatialEntity* entity)
{
    if (!entity) return;

    if ((entity->getEntityFlags() & EEntityFlags::HideInEditor) == EEntityFlags::HideInEditor)
        return;

    const bool searching  = strlen(searchBuffer) > 0;
    if (searching && !subtreeMatchesSearch(entity)) return;

    const bool isSelected = (MEditorApplication::SelectedObject == entity);
    const bool isLeaf     = entity->getChildren().empty();
    const bool isRenaming = (renamingEntity == entity);

    // Part of a composition instance — the root itself or anything under it.
    // findInstanceRoot walks up the parents, so this is O(depth) per row.
    const bool inComposition = MCompositionUtility::findInstanceRoot(entity) != nullptr;

    ImGui::PushID(entity->getGUID().c_str());

    // -- Console-style row background (alternating, selection, hover) ----------
    {
        ImDrawList* dl   = ImGui::GetWindowDrawList();
        const float lineH = ImGui::GetFrameHeightWithSpacing();
        ImVec2 rowMin     = ImGui::GetCursorScreenPos();
        float  winX       = ImGui::GetWindowPos().x;
        float  winW       = ImGui::GetWindowSize().x;
        ImVec2 rowMax     = { winX + winW, rowMin.y + lineH };

        if (isSelected)
            dl->AddRectFilled(rowMin, rowMax, ROW_SELECTED_BG);
        else
        {
            // Composition tint goes underneath — hover / alternating rows
            // still layer on top of it.
            if (inComposition)
                dl->AddRectFilled(rowMin, rowMax, ROW_COMPOSITION_BG);

            if (ImGui::IsMouseHoveringRect(rowMin, rowMax))
                dl->AddRectFilled(rowMin, rowMax, ROW_HOVER_BG);
            else if (hierRowIdx % 2 == 1)
                dl->AddRectFilled(rowMin, rowMax, ROW_ALT_BG);
        }

        // -- Coloured left-border strip based on entity type ------------------
        dl->AddRectFilled({ winX, rowMin.y },
                          { winX + BORDER_STRIP_W, rowMax.y },
                          getEntityStripColor(entity));
    }
    ++hierRowIdx;

    // Inject row colour before the tree node so ImGui picks it up at draw time
    ImGui::PushStyleColor(ImGuiCol_Header,
                          isSelected ? COL_SELECTED    : COL_TRANSPARENT);
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered,
                          isSelected ? COL_SEL_HOVER   : COL_HOVER);
    ImGui::PushStyleColor(ImGuiCol_HeaderActive,
                          isSelected ? COL_SEL_ACTIVE  : COL_HOVER);

    ImGuiTreeNodeFlags nodeFlags =
          ImGuiTreeNodeFlags_SpanFullWidth  // highlight + hit area covers full width
        | ImGuiTreeNodeFlags_OpenOnArrow    // only the arrow toggles expand
        | ImGuiTreeNodeFlags_AllowOverlap;  // SameLine widgets can overlap the node
    // FramePadding is controlled globally via PushStyleVar in onGui()

    if (isSelected)  nodeFlags |= ImGuiTreeNodeFlags_Selected;
    if (isLeaf)      nodeFlags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    if (searching)   nodeFlags |= ImGuiTreeNodeFlags_DefaultOpen;

    bool nodeOpen = ImGui::TreeNodeEx(("##n_" + entity->getGUID().str()).c_str(), nodeFlags);

    // Pop colours immediately - they must not bleed into sibling widgets
    ImGui::PopStyleColor(3);

    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
    {
        MEditorApplication::SelectedObject        = entity;
         // clear asset selection
    }

    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
    {
        renamingEntity     = entity;
        pendingFocusRename = true;
        std::strncpy(renameBuffer, entity->getName().c_str(), sizeof(renameBuffer) - 1);
    }

    if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
    {
        rightClickedEntity = entity;
        MEditorApplication::SelectedObject = entity;
         // clear asset selection
        ImGui::OpenPopup("##entity_ctx");
    }
    openContextMenu(entity);

    if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
    {
        draggedEntity = entity;
        ImGui::SetDragDropPayload("HIERARCHY_ENTITY", &draggedEntity, sizeof(draggedEntity));

        ImGui::Image(typeToIcon.contains(entity->typeInfo()) ?
            typeToIcon[entity->typeInfo()] : entityTex, entityTexSize);

        ImGui::SameLine(0, 6);
        ImGui::TextUnformatted(entity->getName().c_str());
        ImGui::EndDragDropSource();
    }

    if (ImGui::BeginDragDropTarget())
    {
        ImVec2 itemMin = ImGui::GetItemRectMin();
        ImVec2 itemMax = { ImGui::GetWindowPos().x + ImGui::GetWindowWidth(),
                           ImGui::GetItemRectMax().y };
        float itemH  = itemMax.y - itemMin.y;
        float mouseY = ImGui::GetMousePos().y;
        float relY   = (itemH > 0.f) ? (mouseY - itemMin.y) / itemH : 0.5f;

        // Zone: top 25% = insert before, center 50% = reparent, bottom 25% = insert after
        enum class EDropZone { Before, Reparent, After };
        EDropZone zone = EDropZone::Reparent;
        if (relY < 0.25f)      zone = EDropZone::Before;
        else if (relY > 0.75f) zone = EDropZone::After;

        // Visual feedback - insertion line or reparent outline
        if (zone == EDropZone::Before)
        {
            ImGui::GetWindowDrawList()->AddLine(
                { itemMin.x, itemMin.y }, { itemMax.x, itemMin.y },
                COL_INSERT_LINE, 2.0f);
        }
        else if (zone == EDropZone::After)
        {
            ImGui::GetWindowDrawList()->AddLine(
                { itemMin.x, itemMax.y }, { itemMax.x, itemMax.y },
                COL_INSERT_LINE, 2.0f);
        }
        else
        {
            ImGui::GetWindowDrawList()->AddRect(
                itemMin, itemMax, COL_DROP_OUTLINE, 0.0f, 0, 1.5f);
        }

        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("HIERARCHY_ENTITY"))
        {
            if (auto* src = *static_cast<MSpatialEntity**>(payload->Data); src && src != entity)
            {
                UNDO_EDIT(src, SString(zone == EDropZone::Reparent ? "Reparent " : "Reorder ") + src->getName());
                if (zone == EDropZone::Reparent)
                {
                    src->setParent(entity);
                }
                else
                {
                    // Insert before or after entity among its siblings.
                    auto* targetParent = entity->getParent();
                    auto* scene = MEngineSubsystemRegistry::getSubsystem<MSceneManager>()->getActiveScene();

                    if (targetParent)
                    {
                        auto& siblings = targetParent->getChildren();
                        auto it = std::find(siblings.begin(), siblings.end(), entity);
                        int idx = (it != siblings.end()) ? (int)(it - siblings.begin()) : (int)siblings.size();
                        if (zone == EDropZone::After) ++idx;

                        // Adjust if src is already a sibling before the target.
                        if (src->getParent() == targetParent)
                        {
                            auto srcIt = std::find(siblings.begin(), siblings.end(), src);
                            int srcIdx = (srcIt != siblings.end()) ? (int)(srcIt - siblings.begin()) : -1;
                            if (srcIdx >= 0 && srcIdx < idx) --idx;
                        }

                        targetParent->insertChildAt(src, idx);
                    }
                    else if (scene)
                    {
                        auto& roots = scene->getRootEntities();
                        auto it = std::find(roots.begin(), roots.end(), entity);
                        int idx = (it != roots.end()) ? (int)(it - roots.begin()) : (int)roots.size();
                        if (zone == EDropZone::After) ++idx;

                        if (!src->getParent())
                        {
                            auto srcIt = std::find(roots.begin(), roots.end(), src);
                            int srcIdx = (srcIt != roots.end()) ? (int)(srcIt - roots.begin()) : -1;
                            if (srcIdx >= 0 && srcIdx < idx) --idx;
                        }

                        scene->insertRootEntityAt(src, idx);
                    }
                }
            }
            draggedEntity = dropTargetEntity = nullptr;
        }

        // Asset dragged from the asset browser — create the entity, then place
        // it with the same zones as an entity drag: centre = child of this row,
        // top / bottom edge = sibling before / after it.
        if (const ImGuiPayload* payload =
                ImGui::AcceptDragDropPayload(MAssetReferenceControl::ASSET_REF_TARGET_KEY.c_str()))
        {
            // spawn() puts the new entity at the END of the scene root list,
            // so it's never before the target — no index adjustment needed.
            if (MSpatialEntity* spawned = MAssetDropSpawner::spawn(SString(static_cast<const char*>(payload->Data))))
            {
                if (zone == EDropZone::Reparent)
                {
                    spawned->setParent(entity);
                }
                else
                {
                    const int offset = (zone == EDropZone::After) ? 1 : 0;
                    if (auto* targetParent = entity->getParent())
                    {
                        auto& siblings = targetParent->getChildren();
                        const auto it  = std::find(siblings.begin(), siblings.end(), entity);
                        targetParent->insertChildAt(spawned, (int)(it - siblings.begin()) + offset);
                    }
                    else if (auto* scene = MEngineSubsystemRegistry::getSubsystem<MSceneManager>()->getActiveScene())
                    {
                        auto& roots   = scene->getRootEntities();
                        const auto it = std::find(roots.begin(), roots.end(), entity);
                        scene->insertRootEntityAt(spawned, (int)(it - roots.begin()) + offset);
                    }
                }
            }
        }
        ImGui::EndDragDropTarget();
    }

    ImGui::SameLine(0, 4);

    // Dim icon and text for disabled entities, and for a cut waiting to be pasted
    const bool activeInHierarchy = entity->isEnabledInHierarchy();
    auto* editorUtility          = MEngineSubsystemRegistry::getSubsystem<MEditorUtilitySubsystem>();
    const bool pendingCut        = editorUtility && editorUtility->isPendingCut(entity);
    const bool dimRow            = !activeInHierarchy || pendingCut;
    if (dimRow)
    {
        const float dimAlpha = pendingCut ? 0.5f : (entity->getEnabled() ? 0.45f : 0.35f);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, dimAlpha);
    }

    if (typeToIcon.contains(entity->typeInfo()))
    {
        ImGui::Image(typeToIcon[entity->typeInfo()], entityTexSize);
    }
    else
    {
        ImGui::Image(entityTex, entityTexSize);
    }

    ImGui::SameLine(0, 5);

    if (isRenaming)
    {
        if (dimRow) ImGui::PopStyleVar(); // restore alpha for input field

        if (pendingFocusRename)
        {
            ImGui::SetKeyboardFocusHere();
            pendingFocusRename = false;
        }

        ImGui::SetNextItemWidth(
            std::max(80.0f, ImGui::GetContentRegionAvail().x - 8.0f));

        bool confirmed = ImGui::InputText(
            "##rename", renameBuffer, sizeof(renameBuffer),
            ImGuiInputTextFlags_EnterReturnsTrue |
            ImGuiInputTextFlags_EscapeClearsAll  |
            ImGuiInputTextFlags_AutoSelectAll);

        // Commit when Enter is pressed or the field loses focus
        if (confirmed || (!ImGui::IsItemActive() && !ImGui::IsItemFocused()))
        {
            const SString newName(renameBuffer);
            if (newName != entity->getName())
            {
                UNDO_EDIT(entity, SString("Rename ") + entity->getName());
                entity->setName(newName);
            }
            renamingEntity = nullptr;
        }
    }
    else if (searching && matchesSearch(entity))
    {
        ImGui::PushStyleColor(ImGuiCol_Text, COL_TEXT_MATCH);
        ImGui::TextUnformatted(entity->getName().c_str());
        ImGui::PopStyleColor();
        if (dimRow) ImGui::PopStyleVar();
    }
    else
    {
        // Search-match yellow (above) wins over the composition blue.
        if (inComposition) ImGui::PushStyleColor(ImGuiCol_Text, COL_TEXT_COMPOSITION);
        ImGui::TextUnformatted(entity->getName().c_str());
        if (inComposition) ImGui::PopStyleColor();
        if (dimRow) ImGui::PopStyleVar();
    }

    // Children - ImGui's indent stack handles depth automatically
    if (nodeOpen && !isLeaf)
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float indentSpacing = ImGui::GetStyle().IndentSpacing;

        // The cursor is now at the first child's position (after the indent).
        // The vertical guide line sits centered in the indent gutter.
        ImVec2 childStart = ImGui::GetCursorScreenPos();
        float  lineX      = childStart.x - indentSpacing * 0.5f;
        float  lineTopY   = childStart.y;

        for (auto* child : entity->getChildren())
            drawEntityRow(child);

        // The cursor is now just past the last child row.
        float lineBottomY = ImGui::GetCursorScreenPos().y
                          - ImGui::GetStyle().ItemSpacing.y;

        // Draw the vertical connector through the indent gutter.
        if (lineBottomY > lineTopY)
            dl->AddLine({ lineX, lineTopY }, { lineX, lineBottomY },
                        COL_TREE_LINE, 1.0f);

        ImGui::TreePop();
    }

    ImGui::PopID();
}

void MEditorHierarchyWindow::openContextMenu(MSpatialEntity* entity)
{
    if (!ImGui::BeginPopup("##entity_ctx"))
        return;

    auto* target = rightClickedEntity ? rightClickedEntity : entity;
    ImGui::TextDisabled("%s", target ? target->getName().c_str() : "Entity");
    ImGui::Separator();

    if (target)
    {
        bool isEnabled = target->getEnabled();
        if (ImGui::MenuItem(isEnabled ? "Disable" : "Enable"))
        {
            UNDO_EDIT(target, SString(isEnabled ? "Disable " : "Enable ") + target->getName());
            target->setEnabled(!isEnabled);
        }
    }

    if (ImGui::MenuItem("Rename"))
    {
        renamingEntity = target;
        pendingFocusRename = true;
        std::strncpy(renameBuffer, target->getName().c_str(), sizeof(renameBuffer) - 1);
    }

    // ---- Clipboard ---------------------------------------------------------
    ImGui::Separator();
    const bool canCopy  = MEntityDuplicator::canDuplicate(target);
    auto* editorUtility = MEngineSubsystemRegistry::getSubsystem<MEditorUtilitySubsystem>();
    const bool canPaste = editorUtility && editorUtility->canPaste(target);

    if (ImGui::MenuItem("Cut", "Ctrl+X", false, canCopy))
    {
        CUT(target);
        rightClickedEntity = nullptr;
    }
    if (ImGui::MenuItem("Copy", "Ctrl+C", false, canCopy))
    {
        COPY(target);
        rightClickedEntity = nullptr;
    }
    if (ImGui::MenuItem("Paste", "Ctrl+V", false, canPaste && target))
    {
        PASTE(target, false);   // sibling, right after the target
        rightClickedEntity = nullptr;
    }
    if (ImGui::MenuItem("Paste As Child", nullptr, false, canPaste && target))
    {
        PASTE(target, true);
        rightClickedEntity = nullptr;
    }
    if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, canCopy))
    {
        MEntityDuplicator::duplicateAndSelect(target);
        rightClickedEntity = nullptr;
    }

    // ---- Add submenu -------------------------------------------------------
    ImGui::Separator();
    if (auto* addNode = MMenubarTreeNode::getNodeAtPath("Add"))
    {
        if (ImGui::BeginMenu("Add"))
        {
            renderAddMenuUnder(addNode, target);   // new entities become children of the target
            ImGui::EndMenu();
        }
    }

    // ---- Hierarchy actions -------------------------------------------------
    ImGui::Separator();
    if (ImGui::MenuItem("Create Empty Child"))
    {
        auto* scene = MEngineSubsystemRegistry::getSubsystem<MSceneManager>()->getActiveScene();
        if (scene && target)
        {
            UNDO_SCOPE("Create Empty Child");   // records the new entity
            auto* child = MSpatialEntity::createInstance("New Entity");
            if (child)
                child->setParent(target);
        }
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Delete", "Del"))
    {
        if (target)
        {
            DELETE_OBJECT(target);
            rightClickedEntity = nullptr;
        }
    }
    ImGui::EndPopup();
}
void MEditorHierarchyWindow::handleDragDrop(MSpatialEntity* entity)
{

}

bool MEditorHierarchyWindow::matchesSearch(MSpatialEntity* entity) const
{
    if (!strlen(searchBuffer)) return true;
    std::string name   = entity->getName().str();
    std::string needle = searchBuffer;
    return std::search(name.begin(), name.end(),
                       needle.begin(), needle.end(),
                       [](char a, char b){ return std::tolower(a) == std::tolower(b); })
           != name.end();
}

bool MEditorHierarchyWindow::subtreeMatchesSearch(MSpatialEntity* entity) const
{
    if (matchesSearch(entity)) return true;
    for (auto* child : entity->getChildren())
        if (subtreeMatchesSearch(child)) return true;
    return false;
}

int MEditorHierarchyWindow::countVisibleEntities(MScene* scene) const
{
    std::function<int(MSpatialEntity*)> count = [&](MSpatialEntity* e) -> int {
        if (!e) return 0;
        if ((e->getEntityFlags() & EEntityFlags::HideInEditor) == EEntityFlags::HideInEditor)
            return 0;
        int n = 1;
        for (auto* c : e->getChildren()) n += count(c);
        return n;
    };
    int total = 0;
    for (auto* root : scene->getRootEntities())
    {
        if (root->getParent()) continue;
        total += count(root);
    }
    return total;
}