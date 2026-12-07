#include "editorassetwindow.h"
#include "editor/editorwindows/registry/editor_subwindow_registry.h"

#include "core/engine/assetmanagement/assetmanager/assetimporter.h"
#include "core/engine/texture/textureasset.h"
#include "editor/editorassetmanager/editorassetmanager.h"
#include "editor/editorwindows/references/editor_reference_window.h"
#include "editor/editorwindows/inspectordrawer/controls/asset_reference_controls.h"
#include "editor/app/editorapplication.h"
#include "editor/window/menubar/menubartree.h"

#include "imgui-SFML.h"
#include "glm/glm.hpp"

#include <algorithm>
#include <cstring>
#include <queue>

#include "core/engine/assetmanagement/source/asset_sources.h"
#include "core/engine/subsystem/subsystem_registry.h"
#include "core/utils/fileio.h"
#include "default_engine_icon_paths.h"
#include "editor/editor_utils/editor_utility.h"
#include "editor/editor_utils/entity_duplicator.h"
#include "core/engine/composition/composition_asset.h"
#include "core/engine/composition/composition_utility.h"
#include "core/engine/entities/spatial/spatial.h"
#include "core/utils/logger.h"

EDITOR_REGISTER_SUBWINDOW("Asset Browser", "Window/Asset Browser", MEditorAssetWindow)

namespace
{
// Saves `entity`'s subtree as "<dir>/<entity name>.comp" (unique name), registers
// the new asset and turns `entity` into an instance of it.
void createCompositionFromEntity(MSpatialEntity* entity, const SString& dir)
{
    if (!entity || !MEntityDuplicator::canDuplicate(entity))
        return;

    if (dir.empty())
    {
        MWARN("Composition:: open a folder in the asset browser before creating a composition");
        return;
    }

    auto* editorAM = dynamic_cast<MEditorAssetManager*>(
        MEngineSubsystemRegistry::getSubsystem<IAssetManagerSubsystem>());
    if (!editorAM)
        return;

    // Entity names can contain characters that aren't valid in file names.
    std::string base = entity->getName().str();
    for (char& c : base)
        if (std::strchr("\\/:*?\"<>|", c))
            c = '_';
    if (base.empty())
        base = "Composition";

    const std::string ext = std::string(".") + MCompositionAsset::FILE_EXTENSION;
    SString path = MAssetPath::normalize(dir + "/" + SString(base.c_str()) + SString(ext.c_str()));
    for (int i = 1; MAssetSources::getActive()->exists(path); ++i)
        path = MAssetPath::normalize(dir + "/" + SString(base.c_str()) + "_" + SString::fromInt(i) + SString(ext.c_str()));

    if (!MCompositionUtility::writeNewAsset(entity, path))
        return;

    // Register now (pings it in the browser) instead of waiting for the watcher.
    if (!editorAM->onFileAdded(path))
    {
        MERROR(SString("Composition:: created but failed to import ") + path);
        return;
    }

    if (const auto asset = editorAM->getAsset<MCompositionAsset>(path))
    {
        MCompositionUtility::link(entity, asset.get());
        MLOG(SString::format("Composition:: created {0} from '{1}'", path, entity->getName()));
    }
}
} // namespace

// --- Colour palette ------------------------------------------------------------
static constexpr ImU32 COL_PANEL_BG          = IM_COL32(30,  30,  30,  255);
static constexpr ImU32 COL_TOOLBAR_BG        = IM_COL32(38,  38,  38,  255);

static constexpr ImU32 COL_TILE_BG           = IM_COL32(36,  36,  36,  255);
static constexpr ImU32 COL_TILE_BG_HOVER     = IM_COL32(52,  52,  52,  255);
static constexpr ImU32 COL_TILE_BORDER       = IM_COL32(60,  60,  60,  255);
static constexpr ImU32 COL_TILE_BORDER_HOVER = IM_COL32(110, 110, 110, 255);
static constexpr ImU32 COL_TILE_SELECTED     = IM_COL32(26,  95,  180, 255);
static constexpr ImU32 COL_TILE_BORDER_SEL   = IM_COL32(70,  150, 255, 255);
static constexpr ImU32 COL_TILE_SHADOW       = IM_COL32(0,   0,   0,   80);

static constexpr ImU32 COL_TYPE_MESH         = IM_COL32(0,  140, 200, 255);
static constexpr ImU32 COL_TYPE_MATERIAL     = IM_COL32(30, 160,  90, 255);
static constexpr ImU32 COL_TYPE_TEXTURE      = IM_COL32(180, 80, 180, 255);
static constexpr ImU32 COL_TYPE_SHADER       = IM_COL32(220,130,  30, 255);
static constexpr ImU32 COL_TYPE_SCENE        = IM_COL32(200, 60,  60, 255);
static constexpr ImU32 COL_TYPE_AUDIO        = IM_COL32(60, 180, 180, 255);
static constexpr ImU32 COL_TYPE_FOLDER       = IM_COL32(210,155,  40, 255);
static constexpr ImU32 COL_TYPE_DEFAULT      = IM_COL32(90,  90,  90, 255);

static constexpr ImU32 COL_ROW_EVEN          = IM_COL32(36,  36,  36,  255);
static constexpr ImU32 COL_ROW_ODD           = IM_COL32(42,  42,  42,  255);
static constexpr ImU32 COL_ROW_HOVER         = IM_COL32(255, 255, 255, 18);
static constexpr ImU32 COL_ROW_SELECTED      = IM_COL32(26,  95,  180, 200);

// --- Console-style row drawing ------------------------------------------------
static constexpr ImU32  ROW_SELECTED_BG  = IM_COL32(60,  90,  160, 80);
static constexpr ImU32  ROW_HOVER_BG     = IM_COL32(255, 255, 255, 12);
static constexpr ImU32  ROW_ALT_BG       = IM_COL32(255, 255, 255, 4);
static constexpr float  BORDER_STRIP_W   = 3.0f;

static constexpr ImU32 COL_TEXT_DIM          = IM_COL32(140, 140, 140, 255);
static constexpr ImU32 COL_SEPARATOR         = IM_COL32(55,  55,  55,  255);
static constexpr ImU32 COL_TREE_SELECTED     = IM_COL32(26,  95,  180, 200);
static constexpr ImU32 COL_RELOAD_FLASH      = IM_COL32(80,  200, 120, 255);

static constexpr float TILE_ROUNDING  = 0.0f;
static constexpr float TYPE_BAR_H     = 16.0f;
static constexpr float NAME_AREA_H    = 30.0f;
static constexpr float THUMB_PAD      = 3.0f;
static constexpr float CARD_HPAD      = 5.0f;
static constexpr float SHADOW_OFFSET  = 3.0f;

// Window layout. The window has no padding; these bands stack flush with its
// edges and with each other, and pad their own content:
//   [ toolbar                          ]
//   [ sources | splitter | breadcrumbs ]
//   [         |          | asset items ]
//   [ status bar                       ]
static constexpr float AB_TOOLBAR_H    = 32.0f;
static constexpr float AB_STATUS_H     = 22.0f;
static constexpr float AB_BREADCRUMB_H = 26.0f;
static constexpr float AB_SPLITTER_W   = 4.0f;
static constexpr float AB_PAD_X        = 8.0f;  // inner horizontal padding of every band
static constexpr float AB_ITEMS_PAD    = 8.0f;  // padding around the asset grid / list
static constexpr float AB_SOURCES_PAD  = 6.0f;  // padding inside the sources panel

// --- Helpers -----------------------------------------------------------------

static bool caseInsensitiveContains(const std::string& haystack,
                                    const std::string& needle)
{
    auto it = std::search(
        haystack.begin(), haystack.end(),
        needle.begin(),   needle.end(),
        [](char a, char b){ return std::tolower(a) == std::tolower(b); });
    return it != haystack.end();
}

// --- Constructor / Destructor ------------------------------------------------

MEditorAssetWindow::MEditorAssetWindow() : MEditorAssetWindow(700, 300) {}

MEditorAssetWindow::MEditorAssetWindow(int x, int y) : MImGuiSubWindow(x, y)
{
    title = "Asset Browser";
    // Toolbar, panels and status bar are edge-to-edge bands; each pads itself.
    windowPadding = ImVec2(0.0f, 0.0f);

    auto* editorAssetManager = dynamic_cast<MEditorAssetManager*>(MEngineSubsystemRegistry::getSubsystem<IAssetManagerSubsystem>());
    rootNode = editorAssetManager ? editorAssetManager->getAssetRootNode() : nullptr;

    if (editorAssetManager)
        lastSeenReloadCount = editorAssetManager->getTotalHotReloadCount();

    if (!rootNode) return;

    for (const auto& child : rootNode->getChildrenNodes())
    {
        auto name = child->getName();
        name.toLowerCase();
        if (name == "assets")
        {
            navigateTo(child);
            return;
        }
    }
    navigateTo(rootNode);
}

MEditorAssetWindow::~MEditorAssetWindow() {}

// --- Hot reload sync ----------------------------------------------------------

void MEditorAssetWindow::tickAndSync(float deltaTime)
{
    auto* editorAM = dynamic_cast<MEditorAssetManager*>(MEngineSubsystemRegistry::getSubsystem<IAssetManagerSubsystem>());
    if (!editorAM) return;

    if (rootNode != editorAM->getAssetRootNode())
        syncWithAssetManager();

    const int currentCount = editorAM->getTotalHotReloadCount();
    if (currentCount != lastSeenReloadCount)
    {
        lastSeenReloadCount = currentCount;
        reloadFlashTimer    = RELOAD_FLASH_DURATION;
    }

    reloadFlashTimer = std::max(0.0f, reloadFlashTimer - deltaTime);

    processPendingPing();
}

void MEditorAssetWindow::syncWithAssetManager()
{
    auto* editorAM = dynamic_cast<MEditorAssetManager*>(MEngineSubsystemRegistry::getSubsystem<IAssetManagerSubsystem>());
    if (!editorAM) return;

    const SString savedCurrentPath  = cachedCurrentPath;
    const SString savedSelectedPath = cachedSelectedPath;
    std::vector<SString> savedHistoryBack    = cachedHistoryBackPaths;
    std::vector<SString> savedHistoryForward = cachedHistoryForwardPaths;

    rootNode             = nullptr;
    currentDirectoryNode = nullptr;
    selectedNode         = nullptr;
    rightClickedNode     = nullptr;
    pendingDeleteNode    = nullptr;
    historyBack.clear();
    historyForward.clear();
    cachedCurrentPath.clear();
    cachedSelectedPath.clear();
    cachedHistoryBackPaths.clear();
    cachedHistoryForwardPaths.clear();

    rootNode = editorAM->getAssetRootNode();
    if (!rootNode) return;

    currentDirectoryNode = findNodeByPath(rootNode, savedCurrentPath);
    if (!currentDirectoryNode)
        currentDirectoryNode = rootNode;
    cachedCurrentPath = currentDirectoryNode->getPath();

    for (const auto& path : savedHistoryBack)
    {
        if (path.empty()) continue;
        if (auto* node = findNodeByPath(rootNode, path))
            if (node->isDirectory)
            {
                historyBack.push_back(node);
                cachedHistoryBackPaths.push_back(path);
            }
    }
    for (const auto& path : savedHistoryForward)
    {
        if (path.empty()) continue;
        if (auto* node = findNodeByPath(rootNode, path))
            if (node->isDirectory)
            {
                historyForward.push_back(node);
                cachedHistoryForwardPaths.push_back(path);
            }
    }

    if (!savedSelectedPath.empty())
    {
        selectedNode = findNodeByPath(rootNode, savedSelectedPath);
        cachedSelectedPath = selectedNode ? savedSelectedPath : SString();
    }
}

// --- processPendingPing ------------------------------------------------------

void MEditorAssetWindow::processPendingPing()
{
    auto* editorAM = dynamic_cast<MEditorAssetManager*>(MEngineSubsystemRegistry::getSubsystem<IAssetManagerSubsystem>());
    if (!editorAM || !rootNode) return;

    const SString assetId = editorAM->consumePendingPing();
    if (assetId.empty()) return;

    SAssetDirectoryNode* parent = nullptr;
    SAssetDirectoryNode* target = findNodeByAssetId(rootNode, assetId, &parent);
    if (!target) return;

    if (parent && parent != currentDirectoryNode)
        navigateTo(parent);

    selectedNode = target;
    cachedSelectedPath = target->getPath();
    selectAssetForInspector(target);
}

SAssetDirectoryNode* MEditorAssetWindow::findNodeByAssetId(SAssetDirectoryNode* root,
                                                            const SString& assetId,
                                                            SAssetDirectoryNode** outParent)
{
    if (!root) return nullptr;

    std::queue<std::pair<SAssetDirectoryNode*, SAssetDirectoryNode*>> q;
    q.push({root, nullptr});

    while (!q.empty())
    {
        auto [node, parent] = q.front();
        q.pop();

        if (!node->isDirectory &&
            node->assetReference &&
            node->assetReference->getAssetId() == assetId)
        {
            if (outParent) *outParent = parent;
            return node;
        }

        for (auto* child : node->getChildrenNodes())
            if (child) q.push({child, node});
    }
    return nullptr;
}

// --- findNodeByPath -----------------------------------------------------------

SAssetDirectoryNode* MEditorAssetWindow::findNodeByPath(SAssetDirectoryNode* root,
                                                         const SString& path)
{
    if (!root) return nullptr;

    std::queue<SAssetDirectoryNode*> q;
    q.push(root);
    while (!q.empty())
    {
        auto* node = q.front(); q.pop();
        if (node->getPath() == path) return node;
        for (auto* child : node->getChildrenNodes())
            if (child) q.push(child);
    }
    return nullptr;
}

// --- Top-level render --------------------------------------------------------

void MEditorAssetWindow::onGui(float deltaTime)
{
    tickAndSync(deltaTime);

    if (!currentDirectoryNode) return;

    const float top = ImGui::GetCursorPosY();
    drawToolbar();

    // Middle band: everything between the toolbar and the status bar.
    ImGui::SetCursorPos({0.0f, top + AB_TOOLBAR_H});
    const float middleH = std::max(ImGui::GetContentRegionAvail().y - AB_STATUS_H, 1.0f);

    if (showSources)
    {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(COL_PANEL_BG));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(AB_SOURCES_PAD, AB_SOURCES_PAD));
        ImGui::BeginChild("##sources", ImVec2(sourcesWidth, middleH), ImGuiChildFlags_AlwaysUseWindowPadding);
        ImGui::PopStyleVar();
        drawSourcesPanel();
        ImGui::EndChild();
        ImGui::PopStyleColor();

        ImGui::SameLine(0.0f, 0.0f);

        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0,0,0,0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.4f,0.6f,1.0f,0.4f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.4f,0.6f,1.0f,0.6f));
        ImGui::Button("##splitter", ImVec2(AB_SPLITTER_W, middleH));
        ImGui::PopStyleColor(3);

        if (ImGui::IsItemActive())
        {
            sourcesWidth += ImGui::GetIO().MouseDelta.x;
            sourcesWidth = std::clamp(sourcesWidth, 80.0f, 500.0f);
        }
        if (ImGui::IsItemHovered())
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);

        // Divider between the panels.
        const ImVec2 sMin = ImGui::GetItemRectMin();
        ImGui::GetWindowDrawList()->AddLine({sMin.x, sMin.y}, {sMin.x, sMin.y + middleH}, COL_SEPARATOR);

        ImGui::SameLine(0.0f, 0.0f);
    }

    ImGui::BeginChild("##content", ImVec2(0, middleH), ImGuiChildFlags_None);
    drawBreadcrumbs();

    ImGui::SetCursorPos({0.0f, AB_BREADCRUMB_H});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(AB_ITEMS_PAD, AB_ITEMS_PAD));
    ImGui::BeginChild("##asset_items", ImVec2(0, 0), ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar();
    drawContentArea();
    ImGui::EndChild();

    ImGui::EndChild();

    // Drop an entity from the hierarchy onto the browser to save it as a .comp
    // in the current folder. The child window is the last item, so it is the target.
    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("HIERARCHY_ENTITY"))
            createCompositionFromEntity(*static_cast<MSpatialEntity**>(payload->Data),
                                        getCreateTargetDir(nullptr));
        ImGui::EndDragDropTarget();
    }

    // Modal popups - drawn at window scope so they aren't clipped.
    drawDeleteConfirmModal();
    drawNewFolderPopup();
    drawCreateAssetPopup();

    // -- Status bar ------------------------------------------------------------
    // Pinned under the middle band, exactly AB_STATUS_H tall, so it never
    // pushes the window's content past its bottom edge.
    ImGui::SetCursorPos({0.0f, top + AB_TOOLBAR_H + middleH});
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(COL_TOOLBAR_BG));
    ImGui::BeginChild("##status", ImVec2(0, AB_STATUS_H), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    {
        const ImVec2 pos  = ImGui::GetWindowPos();
        const ImVec2 size = ImGui::GetWindowSize();
        ImGui::GetWindowDrawList()->AddLine(pos, {pos.x + size.x, pos.y}, COL_SEPARATOR);

        ImGui::SetCursorPos({AB_PAD_X, (AB_STATUS_H - ImGui::GetTextLineHeight()) * 0.5f});

        int totalItems = 0;
        for (const auto& n : currentDirectoryNode->getChildrenNodes())
            if (matchesSearch(n)) totalItems++;

        if (selectedNode)
            ImGui::Text("%d items  |  Selected: %s", totalItems, selectedNode->getName().c_str());
        else
            ImGui::Text("%d items", totalItems);

        if (reloadFlashTimer > 0.0f)
        {
            const float alpha = reloadFlashTimer / RELOAD_FLASH_DURATION;
            ImU32 flashCol = IM_COL32(80, 200, 120, (int)(alpha * 255));

            ImGui::SameLine(0, 20);
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(flashCol));
            ImGui::Text("Hot Reloaded  %d", lastSeenReloadCount);
            ImGui::PopStyleColor();
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
}

// --- Toolbar -----------------------------------------------------------------

void MEditorAssetWindow::drawToolbar()
{
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(COL_TOOLBAR_BG));
    ImGui::BeginChild("##toolbar", ImVec2(0, AB_TOOLBAR_H), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    // Controls centred vertically, AB_PAD_X in from the left edge.
    ImGui::SetCursorPos({AB_PAD_X, (AB_TOOLBAR_H - ImGui::GetFrameHeight()) * 0.5f});

    ImGui::BeginDisabled(historyBack.size() <= 1);
    if (ImGui::Button(" < ")) navigateBack();
    ImGui::EndDisabled();

    ImGui::SameLine();

    ImGui::BeginDisabled(historyForward.empty());
    if (ImGui::Button(" > "))
    {
        auto* next = historyForward.back();
        SString nextPath = cachedHistoryForwardPaths.back();
        historyForward.pop_back();
        cachedHistoryForwardPaths.pop_back();

        historyBack.push_back(currentDirectoryNode);
        cachedHistoryBackPaths.push_back(cachedCurrentPath);

        currentDirectoryNode = next;
        cachedCurrentPath    = nextPath;
    }
    ImGui::EndDisabled();

    ImGui::SameLine(0, 12);

    ImGui::SetNextItemWidth(220);
    ImGui::InputTextWithHint("##search", "Search assets...", searchBuffer, sizeof(searchBuffer));

    ImGui::SameLine(0, 12);

    ImGui::SetNextItemWidth(110);
    const char* sortLabels[] = { "Name", "Type", "Date" };
    int sortIdx = (int)sortMode;
    if (ImGui::Combo("##sort", &sortIdx, sortLabels, 3))
        sortMode = (EAssetSortMode)sortIdx;

    ImGui::SameLine(0, 12);

    if (ImGui::Button(viewMode == EAssetViewMode::Grid ? "[#]" : "[=]"))
        viewMode = (viewMode == EAssetViewMode::Grid) ? EAssetViewMode::List
                                                       : EAssetViewMode::Grid;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Toggle Grid / List view");

    ImGui::SameLine(0, 6);

    if (ImGui::Button(showSources ? "[ | ]" : "[ ]"))
        showSources = !showSources;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Toggle Sources panel");

    ImGui::SameLine(0, 12);

    ImGui::SetNextItemWidth(100);
    ImGui::SliderFloat("##zoom", &zoomLevel, 0.5f, 2.0f, "Zoom %.1f");

    if (reloadFlashTimer > 0.0f)
    {
        const float alpha = reloadFlashTimer / RELOAD_FLASH_DURATION;
        ImU32 col = IM_COL32(80, 200, 120, (int)(alpha * 220));

        ImGui::SameLine(0, 16);
        ImVec2 dotPos = ImGui::GetCursorScreenPos();
        dotPos.x += 5.0f;
        dotPos.y += ImGui::GetFrameHeight() * 0.5f;
        ImGui::GetWindowDrawList()->AddCircleFilled(dotPos, 5.0f, col);
        ImGui::Dummy(ImVec2(12, ImGui::GetFrameHeight()));

        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Assets hot-reloaded");
    }

    // Bottom edge of the toolbar.
    const ImVec2 pos  = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    ImGui::GetWindowDrawList()->AddLine({pos.x, pos.y + size.y - 1.0f},
                                        {pos.x + size.x, pos.y + size.y - 1.0f}, COL_SEPARATOR);

    ImGui::EndChild();
    ImGui::PopStyleColor();
}

// --- Left panel – folder tree ------------------------------------------------

void MEditorAssetWindow::drawSourcesPanel()
{
    // Background colour and padding are set by the child in onGui().
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4, 1));
    ImGui::TextDisabled("SOURCES");
    ImGui::Spacing();

    sourcesRowIdx = 0;

    if (rootNode)
        drawDirectoryTree(rootNode);

    ImGui::PopStyleVar();
}

void MEditorAssetWindow::drawDirectoryTree(SAssetDirectoryNode* node, int depth)
{
    if (!node) return;
    if (!node->isDirectory) return;

    bool isCurrentDir = (node == currentDirectoryNode);
    bool hasChildren  = false;
    for (const auto& child : node->getChildrenNodes())
        if (child && child->isDirectory) { hasChildren = true; break; }

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanFullWidth
                             | ImGuiTreeNodeFlags_OpenOnArrow;
    if (!hasChildren) flags |= ImGuiTreeNodeFlags_Leaf;
    if (isCurrentDir) flags |= ImGuiTreeNodeFlags_Selected;

    // -- Console-style row background (alternating, selection, hover) ----------
    {
        ImDrawList* dl    = ImGui::GetWindowDrawList();
        const float lineH = ImGui::GetTextLineHeightWithSpacing();
        ImVec2 rowMin     = ImGui::GetCursorScreenPos();
        float  winX       = ImGui::GetWindowPos().x;
        float  winW       = ImGui::GetWindowSize().x;
        ImVec2 rowMax     = { winX + winW, rowMin.y + lineH };

        if (isCurrentDir)
            dl->AddRectFilled(rowMin, rowMax, ROW_SELECTED_BG);
        else if (ImGui::IsMouseHoveringRect(rowMin, rowMax))
            dl->AddRectFilled(rowMin, rowMax, ROW_HOVER_BG);
        else if (sourcesRowIdx % 2 == 1)
            dl->AddRectFilled(rowMin, rowMax, ROW_ALT_BG);

        // -- Coloured left-border strip (folder colour) -----------------------
        dl->AddRectFilled({ winX, rowMin.y },
                          { winX + BORDER_STRIP_W, rowMax.y },
                          COL_TYPE_FOLDER);
    }
    ++sourcesRowIdx;

    // Make the tree node header transparent so the draw-list bg shows through
    ImGui::PushStyleColor(ImGuiCol_Header,
                          isCurrentDir ? ImVec4(0.10f, 0.37f, 0.71f, 0.35f)
                                       : ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(1, 1, 1, 0.07f));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive,  ImVec4(1, 1, 1, 0.10f));

    bool open = ImGui::TreeNodeEx(node->getName().c_str(), flags);

    ImGui::PopStyleColor(3);

    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
        navigateTo(node);

    if (open)
    {
        for (const auto& child : node->getChildrenNodes())
            drawDirectoryTree(child, depth + 1);
        ImGui::TreePop();
    }
}

// --- Breadcrumbs -------------------------------------------------------------

void MEditorAssetWindow::drawBreadcrumbs()
{
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(COL_TOOLBAR_BG));
    ImGui::BeginChild("##breadcrumbs", ImVec2(0, AB_BREADCRUMB_H), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::SetCursorPos({AB_PAD_X, (AB_BREADCRUMB_H - ImGui::GetTextLineHeight()) * 0.5f});

    // Bottom edge, separating the path from the items.
    {
        const ImVec2 pos  = ImGui::GetWindowPos();
        const ImVec2 size = ImGui::GetWindowSize();
        ImGui::GetWindowDrawList()->AddLine({pos.x, pos.y + size.y - 1.0f},
                                            {pos.x + size.x, pos.y + size.y - 1.0f}, COL_SEPARATOR);
    }

    if (!rootNode || !currentDirectoryNode)
    {
        ImGui::EndChild();
        ImGui::PopStyleColor();
        return;
    }

    const bool atRoot = (currentDirectoryNode == rootNode);
    if (atRoot)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
        ImGui::Text("%s", rootNode->getName().c_str());
        ImGui::PopStyleColor();
    }
    else
    {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
        if (ImGui::SmallButton(rootNode->getName().c_str()))
            navigateTo(rootNode);
        ImGui::PopStyleColor();

        auto segments = currentDirectoryNode->getPath().split("/");
        SAssetDirectoryNode* walker = rootNode;

        for (int i = 0; i < (int)segments.size(); ++i)
        {
            if (!walker) break;

            auto* child = walker->getChild(segments[i]);
            if (!child || !child->isDirectory) break;
            walker = child;

            ImGui::SameLine(0, 2);
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
            ImGui::TextUnformatted("/");
            ImGui::PopStyleColor();
            ImGui::SameLine(0, 2);

            ImGui::PushID(i);
            const bool isLast = (i == (int)segments.size() - 1);
            if (isLast)
            {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
                ImGui::Text("%s", segments[i].c_str());
                ImGui::PopStyleColor();
            }
            else
            {
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
                if (ImGui::SmallButton(segments[i].c_str()))
                    navigateTo(walker);
                ImGui::PopStyleColor();
            }
            ImGui::PopID();
        }
    }

    ImGui::EndChild();
    ImGui::PopStyleColor();
}

// --- Content area dispatcher -------------------------------------------------

void MEditorAssetWindow::drawContentArea()
{
    if (viewMode == EAssetViewMode::Grid)
        drawAssetGrid(currentDirectoryNode);
    else
        drawAssetList(currentDirectoryNode);

    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Right) && !ImGui::IsAnyItemHovered())
    {
        selectedNode = nullptr;
        cachedSelectedPath.clear();
        ImGui::OpenPopup("##ctx_empty");
    }
    if (ImGui::BeginPopup("##ctx_empty"))
    {
        ImGui::TextDisabled("This Folder");
        ImGui::Separator();

        // Empty at the virtual root, where folders can't be created.
        const SString targetDir = getCreateTargetDir(nullptr);
        if (ImGui::MenuItem("New Folder", nullptr, false, !targetDir.empty()))
            openNewFolderPopup(targetDir);

        // Create submenu - built from MAssetTemplateRegistry.
        if (ImGui::BeginMenu("Create"))
        {
            drawCreateMenuItems(getCreateTargetDir(nullptr));
            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (ImGui::MenuItem("Show in File Explorer"))
        {
            MEditorUtility::openInFilExplorer(
                MAssetSources::getActive()->getDiskPath(currentDirectoryNode->getPath()).str(), false);
        }

        ImGui::EndPopup();
    }
}

// --- Helpers: get sorted + filtered children ---------------------------------

static std::vector<SAssetDirectoryNode*> getSortedChildren(
    SAssetDirectoryNode* dir,
    EAssetSortMode sort,
    bool filterDirs,
    bool filterFiles,
    const char* search)
{
    std::vector<SAssetDirectoryNode*> dirs, files;

    for (const auto& child : dir->getChildrenNodes())
    {
        if (!child) continue;
        std::string name = child->getName();
        if (strlen(search) > 0)
            if (!caseInsensitiveContains(name, search)) continue;
        if (child->isDirectory) { if (filterDirs)  dirs.push_back(child);  }
        else                    { if (filterFiles) files.push_back(child); }
    }

    auto byName = [](SAssetDirectoryNode* a, SAssetDirectoryNode* b){
        return a->getName() < b->getName();
    };
    std::sort(dirs.begin(),  dirs.end(),  byName);
    std::sort(files.begin(), files.end(), byName);

    std::vector<SAssetDirectoryNode*> result;
    result.insert(result.end(), dirs.begin(),  dirs.end());
    result.insert(result.end(), files.begin(), files.end());
    return result;
}

static ImU32 getTileTypeColor(SAssetDirectoryNode* node)
{
    if (!node) return COL_TYPE_DEFAULT;
    if (node->isDirectory) return COL_TYPE_FOLDER;

    const std::string path = node->getPath().str();
    auto ext = path.substr(path.find_last_of('.') + 1);
    for (auto& c : ext) c = (char)std::tolower(c);

    if (ext == "obj" || ext == "fbx" || ext == "gltf" || ext == "glb" ||
        ext == "dae" || ext == "3ds" || ext == "stl")
        return COL_TYPE_MESH;
    if (ext == "mat" || ext == "material")
        return COL_TYPE_MATERIAL;
    if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "bmp" ||
        ext == "tga" || ext == "hdr" || ext == "exr" || ext == "dds")
        return COL_TYPE_TEXTURE;
    if (ext == "mesl" || ext == "glsl" || ext == "vert" || ext == "frag" ||
        ext == "cubemap" || ext == "skybox")
        return COL_TYPE_SHADER;
    if (ext == "mscene" || ext == "scene")
        return COL_TYPE_SCENE;
    if (ext == "wav" || ext == "ogg" || ext == "mp3" || ext == "flac")
        return COL_TYPE_AUDIO;

    return COL_TYPE_DEFAULT;
}

static std::string getTileTypeLabel(SAssetDirectoryNode* node)
{
    if (!node || node->isDirectory) return "Folder";

    const std::string path = node->getPath().str();
    const auto dotPos = path.find_last_of('.');
    if (dotPos == std::string::npos) return "Asset";

    std::string ext = path.substr(dotPos + 1);
    for (auto& c : ext) c = (char)std::tolower(c);

    if (ext == "obj" || ext == "fbx" || ext == "gltf" || ext == "glb" ||
        ext == "dae" || ext == "3ds" || ext == "stl")  return "Static Mesh";
    if (ext == "mat" || ext == "material")              return "Material";
    if (ext == "png" || ext == "jpg" || ext == "jpeg" ||
        ext == "bmp" || ext == "tga" || ext == "hdr" ||
        ext == "exr" || ext == "dds")                   return "Texture";
    if (ext == "mesl")                                  return "Shader";
    if (ext == "glsl" || ext == "vert" || ext == "frag")return "GLSL";
    if (ext == "cubemap" || ext == "skybox")            return "Skybox";
    if (ext == "lua")                                   return "Lua Script";
    if (ext == "mscene" || ext == "scene")              return "Scene";
    if (ext == "wav" || ext == "ogg" || ext == "mp3")   return "Audio";
    if (ext == "txt" || ext == "json" || ext == "xml" ||
        ext == "yaml" || ext == "csv")                  return "Data";

    return ext.empty() ? "Asset" : ext;
}

bool MEditorAssetWindow::matchesSearch(SAssetDirectoryNode* node) const
{
    if (strlen(searchBuffer) == 0) return true;
    return caseInsensitiveContains(node->getName(), searchBuffer);
}

// --- Grid view ---------------------------------------------------------------

void MEditorAssetWindow::drawAssetGrid(SAssetDirectoryNode* root)
{
    if (!root) return;

    auto* am  = MEngineSubsystemRegistry::getSubsystem<IAssetManagerSubsystem>();
    float iconSize     = 64.0f * zoomLevel;
    float cellSize     = iconSize + CARD_HPAD * 2.0f + 6.0f;

    float panelWidth = ImGui::GetContentRegionAvail().x;
    int   colCount   = std::max(1, (int)(panelWidth / cellSize));

    ImGui::Columns(colCount, nullptr, false);

    auto children = getSortedChildren(root, sortMode, filterDirectories, filterFiles, searchBuffer);

    for (auto* node : children)
    {
        ImGui::PushID(node);
        drawAssetTile(node, am, iconSize);
        ImGui::NextColumn();
        ImGui::PopID();
    }

    ImGui::Columns(1);

    if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(0) &&
        !ImGui::IsAnyItemHovered())
    {
        selectedNode = nullptr;
        cachedSelectedPath.clear();
    }
}

void MEditorAssetWindow::drawAssetTile(SAssetDirectoryNode* node,
                                       IAssetManagerSubsystem* am,
                                       float iconSize)
{
    const bool isSelected = (node == selectedNode);

    const float thumbSz = iconSize;
    const float cardW   = thumbSz + CARD_HPAD * 2.0f;
    const float cardH   = thumbSz + NAME_AREA_H + TYPE_BAR_H + THUMB_PAD * 2.0f;

    sf::Texture* icon        = nullptr;
    bool         isThumbnail = false;

    if (node->isDirectory)
    {
        const char* folderIcon = node->isEmptyLeafDirectory() ? SEngineAssetIconPaths::HIGHRES_TEX_ASSET_FOLDER_EMPTY : SEngineAssetIconPaths::HIGHRES_TEX_ASSET_FOLDER;
        icon = am->getAsset<MTextureAsset>(folderIcon)
                  ->getTexture()->getCoreTexture();
    }
    else if (node->assetReference)
    {
        auto* editorAM = dynamic_cast<MEditorAssetManager*>(am);
        if (editorAM)
        {
            sf::Texture* thumb = editorAM->getThumbnail(node->assetReference);
            if (thumb) { icon = thumb; isThumbnail = true; }
            else       { editorAM->requestThumbnail(node->assetReference); icon = getFileIcon(am, node); }
        }
        else { icon = getFileIcon(am, node); }
    }

    ImGui::BeginGroup();
    ImVec2 p = ImGui::GetCursorScreenPos();

    bool clicked  = ImGui::InvisibleButton("##tile", ImVec2(cardW, cardH));
    bool hovered  = ImGui::IsItemHovered();
    bool dblClick = hovered && ImGui::IsMouseDoubleClicked(0);

    if (!node->isDirectory && icon)
        doAssetDragSource(MAssetReferenceControl::ASSET_REF_TARGET_KEY.c_str(), *icon, node);

    if (clicked)  { selectedNode = node; cachedSelectedPath = node->getPath(); selectAssetForInspector(node); }
    if (dblClick) { if (node->isDirectory) navigateTo(node); else onFileDoubleClicked(node); }
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
    {
        selectedNode       = node;
        cachedSelectedPath = node->getPath();
        rightClickedNode   = node;
        ImGui::OpenPopup("##assetctx");
    }
    openContextMenu(node);

    ImDrawList* dl = ImGui::GetWindowDrawList();

    const ImVec2 br       (p.x + cardW,         p.y + cardH);
    const ImVec2 thumbTL  (p.x + CARD_HPAD,     p.y + THUMB_PAD);
    const ImVec2 thumbBR  (p.x + CARD_HPAD + thumbSz, p.y + THUMB_PAD + thumbSz);
    const ImVec2 nameTL   (p.x,                 thumbBR.y);
    const ImVec2 nameBR   (br.x,                nameTL.y + NAME_AREA_H);
    const ImVec2 typeBarTL(p.x,                 nameBR.y);
    const ImU32  typeCol  = getTileTypeColor(node);

    dl->AddRectFilled(
        ImVec2(p.x + SHADOW_OFFSET, p.y + SHADOW_OFFSET),
        ImVec2(br.x + SHADOW_OFFSET, br.y + SHADOW_OFFSET),
        COL_TILE_SHADOW, TILE_ROUNDING);

    const ImU32 bgCol = isSelected ? COL_TILE_SELECTED
                      : hovered    ? COL_TILE_BG_HOVER
                                   : COL_TILE_BG;
    dl->AddRectFilled(p, br, bgCol, TILE_ROUNDING);

    if (icon)
    {
        dl->PushClipRect(thumbTL, thumbBR, true);

        if (isThumbnail)
        {
            dl->AddImage(
                (ImTextureID)(intptr_t)icon->getNativeHandle(),
                thumbTL, thumbBR,
                ImVec2(0, 0), ImVec2(1, 1),
                IM_COL32(255, 255, 255, 255));
        }
        else
        {
            dl->AddRectFilled(thumbTL, thumbBR, IM_COL32(28, 28, 28, 220));
            const float sz = thumbSz * 0.60f;
            const ImVec2 ic(thumbTL.x + (thumbSz - sz) * 0.5f,
                            thumbTL.y + (thumbSz - sz) * 0.5f);
            dl->AddImage(
                (ImTextureID)(intptr_t)icon->getNativeHandle(),
                ic, ImVec2(ic.x + sz, ic.y + sz),
                ImVec2(0, 0), ImVec2(1, 1),
                IM_COL32(255, 255, 255, 210));
        }

        dl->PopClipRect();
    }
    else
    {
        dl->AddRectFilled(thumbTL, thumbBR, IM_COL32(28, 28, 28, 220));
    }

    {
        const float  maxNameW  = cardW - CARD_HPAD * 2.0f;
        const float  lineH     = ImGui::GetTextLineHeight();
        const float  textY     = nameTL.y + (NAME_AREA_H - lineH) * 0.5f;

        const std::string fullName = node->getName();
        const char* nameC    = fullName.c_str();
        std::string       truncated;

        if (ImGui::CalcTextSize(nameC).x > maxNameW)
        {
            int lo = 0, hi = (int)fullName.size();
            while (lo < hi)
            {
                int mid = (lo + hi + 1) / 2;
                std::string candidate = fullName.substr(0, mid) + "...";
                if (ImGui::CalcTextSize(candidate.c_str()).x <= maxNameW) lo = mid;
                else hi = mid - 1;
            }
            truncated = fullName.substr(0, lo) + "...";
            nameC     = truncated.c_str();
        }

        const float textW = ImGui::CalcTextSize(nameC).x;
        const float textX = p.x + CARD_HPAD + (maxNameW - textW) * 0.5f;

        dl->AddText(ImVec2(textX, textY),
                    isSelected ? IM_COL32(255, 255, 255, 255)
                               : IM_COL32(210, 210, 210, 255),
                    nameC);
    }

    dl->AddRectFilled(typeBarTL, br, typeCol,
                      TILE_ROUNDING, ImDrawFlags_RoundCornersBottom);

    {
        std::string  labelStr  = getTileTypeLabel(node);
        const float  maxLabelW = cardW - CARD_HPAD * 2.0f;

        if (ImGui::CalcTextSize(labelStr.c_str()).x > maxLabelW)
        {
            int lo = 0, hi = (int)labelStr.size();
            while (lo < hi)
            {
                int mid = (lo + hi + 1) / 2;
                std::string cand = labelStr.substr(0, mid) + "..";
                if (ImGui::CalcTextSize(cand.c_str()).x <= maxLabelW) lo = mid;
                else hi = mid - 1;
            }
            labelStr = labelStr.substr(0, lo) + "..";
        }

        const float  lw    = ImGui::CalcTextSize(labelStr.c_str()).x;
        const float  lx    = p.x + CARD_HPAD + (maxLabelW - lw) * 0.5f;
        const float  ly    = typeBarTL.y + (TYPE_BAR_H - ImGui::GetTextLineHeight()) * 0.5f;
        dl->AddText(ImVec2(lx, ly), IM_COL32(255, 255, 255, 230), labelStr.c_str());
    }

    const ImU32  borderCol = isSelected ? COL_TILE_BORDER_SEL
                           : hovered    ? COL_TILE_BORDER_HOVER
                                        : COL_TILE_BORDER;
    const float  borderW   = isSelected ? 2.0f : 1.0f;
    dl->AddRect(p, br, borderCol, TILE_ROUNDING, 0, borderW);

    if (hovered)
    {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted(node->getName().c_str());
        ImGui::Separator();
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
        ImGui::TextUnformatted(node->getPath().c_str());
        ImGui::PopStyleColor();
        ImGui::EndTooltip();
    }

    ImGui::EndGroup();
}


// --- List view ---------------------------------------------------------------

void MEditorAssetWindow::drawAssetList(SAssetDirectoryNode* root)
{
    if (!root) return;

    auto* am = MEngineSubsystemRegistry::getSubsystem<IAssetManagerSubsystem>();

    ImGui::Columns(3, "##listcols", false);
    ImGui::SetColumnWidth(0, 300);
    ImGui::SetColumnWidth(1, 120);

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.40f, 0.40f, 0.40f, 1.0f));
    ImGui::Text("  Name");  ImGui::NextColumn();
    ImGui::Text("Type");    ImGui::NextColumn();
    ImGui::Text("Path");    ImGui::NextColumn();
    ImGui::PopStyleColor();

    ImVec2 sep0 = ImGui::GetCursorScreenPos();
    sep0.y -= 2;
    ImGui::GetWindowDrawList()->AddLine(
        sep0, ImVec2(sep0.x + ImGui::GetContentRegionAvail().x, sep0.y), COL_SEPARATOR);

    ImGui::Columns(1);

    // Transparent child bg + tight row spacing (console-style)
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 1));

    auto children = getSortedChildren(root, sortMode, filterDirectories, filterFiles, searchBuffer);

    for (int i = 0; i < (int)children.size(); ++i)
    {
        ImGui::PushID(children[i]);
        drawAssetListRow(children[i], am, i);
        ImGui::PopID();
    }

    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(0) &&
        !ImGui::IsAnyItemHovered())
    {
        selectedNode = nullptr;
        cachedSelectedPath.clear();
    }
}

void MEditorAssetWindow::drawAssetListRow(SAssetDirectoryNode* node,
                                          IAssetManagerSubsystem* am,
                                          int rowIndex)
{
    bool isSelected = (node == selectedNode);
    float rowH = 22.0f;
    float rowW = ImGui::GetContentRegionAvail().x;

    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 rowMax = ImVec2(p.x + rowW, p.y + rowH);

    // -- Console-style row background (alternating tint, selection, hover) -----
    if (isSelected)
        dl->AddRectFilled(p, rowMax, ROW_SELECTED_BG);
    else if (ImGui::IsMouseHoveringRect(p, rowMax))
        dl->AddRectFilled(p, rowMax, ROW_HOVER_BG);
    else if (rowIndex % 2 == 1)
        dl->AddRectFilled(p, rowMax, ROW_ALT_BG);

    // -- Coloured left-border strip based on asset type -----------------------
    dl->AddRectFilled(p,
                      { p.x + BORDER_STRIP_W, rowMax.y },
                      getTileTypeColor(node));

    sf::Texture* icon = nullptr;
    if (node->isDirectory)
    {
        const char* folderIcon = node->isEmptyLeafDirectory() ? SEngineAssetIconPaths::HIGHRES_TEX_ASSET_FOLDER_EMPTY : SEngineAssetIconPaths::HIGHRES_TEX_ASSET_FOLDER;
        icon = am->getAsset<MTextureAsset>(folderIcon)
                  ->getTexture()->getCoreTexture();
    }
    else if (node->assetReference)
    {
        auto* editorAM = dynamic_cast<MEditorAssetManager*>(am);
        if (editorAM)
        {
            sf::Texture* thumb = editorAM->getThumbnail(node->assetReference);
            icon = thumb ? thumb : getFileIcon(am, node);
            if (!thumb) editorAM->requestThumbnail(node->assetReference);
        }
        else icon = getFileIcon(am, node);
    }

    // -- Invisible full-row selectable (console-style) ------------------------
    ImGui::SetCursorScreenPos({ p.x + BORDER_STRIP_W, p.y });
    bool clicked  = ImGui::InvisibleButton("##row",
                        ImVec2(rowW - BORDER_STRIP_W, rowH));
    bool hovered  = ImGui::IsItemHovered();
    bool dblClick = hovered && ImGui::IsMouseDoubleClicked(0);

    if (!node->isDirectory && icon)
        doAssetDragSource(MAssetReferenceControl::ASSET_REF_TARGET_KEY.c_str(), *icon, node);

    if (clicked)  { selectedNode = node; cachedSelectedPath = node->getPath(); selectAssetForInspector(node); }
    if (dblClick)
    {
        if (node->isDirectory) navigateTo(node);
        else                   onFileDoubleClicked(node);
    }

    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
    {
        selectedNode       = node;
        cachedSelectedPath = node->getPath();
        rightClickedNode   = node;
        ImGui::OpenPopup("##assetctx");
    }
    openContextMenu(node);

    // -- Row content: icon, name, type, path ----------------------------------
    const float contentX = p.x + BORDER_STRIP_W + 4.0f;

    ImGui::SetCursorScreenPos(ImVec2(contentX,      p.y + 3));
    if (icon) ImGui::Image(*icon, ImVec2(16, 16));
    ImGui::SetCursorScreenPos(ImVec2(contentX + 20, p.y + 3));

    // Name text: brighter when selected (like console message text)
    ImGui::PushStyleColor(ImGuiCol_Text,
        isSelected ? ImVec4(1.0f, 1.0f, 1.0f, 1.0f)
                   : ImVec4(0.85f, 0.85f, 0.85f, 1.0f));
    ImGui::TextUnformatted(node->getName().c_str());
    ImGui::PopStyleColor();

    // Type label (dim, like console source location)
    ImGui::SetCursorScreenPos(ImVec2(p.x + 304, p.y + 3));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.40f, 0.40f, 0.40f, 1.0f));
    ImGui::TextUnformatted(getTileTypeLabel(node).c_str());

    // Path (dim)
    ImGui::SetCursorScreenPos(ImVec2(p.x + 428, p.y + 3));
    ImGui::TextUnformatted(node->getPath().c_str());
    ImGui::PopStyleColor();

    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + rowH + 1));
}

// --- Context menu -------------------------------------------------------------

void MEditorAssetWindow::openContextMenu(SAssetDirectoryNode* node)
{
    if (!ImGui::BeginPopup("##assetctx")) return;

    auto* target = rightClickedNode ? rightClickedNode : node;

    ImGui::TextDisabled("%s", target ? target->getName().c_str() : "Asset");
    ImGui::Separator();

    if (target && target->isDirectory)
    {
        if (ImGui::MenuItem("Open Folder")) navigateTo(target);
        ImGui::Separator();
    }

    if (target && !target->isDirectory)
    {
        if (ImGui::MenuItem("Open")) onFileDoubleClicked(target);
        if (ImGui::MenuItem("Show References", nullptr, false, target->getAsset() != nullptr))
        {
            if (auto* window = MEditorSubWindowRegistry::get<MEditorReferenceWindow>())
            {
                window->focusAsset(target->getAsset()->getAssetId());
                MEditorSubWindowRegistry::setOpen(MEditorReferenceWindow::staticTypeInfo().name, true);
            }
        }
        ImGui::Separator();
    }

    // -- Create New Directory -------------------------------------------------
    // Inside the right-clicked folder, or the current one for a file.
    const SString newFolderDir = getCreateTargetDir(target);
    if (ImGui::MenuItem("New Folder", nullptr, false, !newFolderDir.empty()))
        openNewFolderPopup(newFolderDir);

    ImGui::Separator();

    // Create submenu - built from MAssetTemplateRegistry ------------------------
    if (ImGui::BeginMenu("Create"))
    {
        drawCreateMenuItems(getCreateTargetDir(target));
        ImGui::EndMenu();
    }
    ImGui::Separator();

    // -- Show in explorer ----------------------------------------------------
    if (ImGui::MenuItem("Show in File Explorer"))
    {
        auto path = target ? target->getPath() : currentDirectoryNode->getPath();
        // Resolve through the asset source: engine assets (meteor_assets/)
        // live in the engine install, not under the working directory.
        MEditorUtility::openInFilExplorer(MAssetSources::getActive()->getDiskPath(path).str(), false);
    }

    ImGui::Separator();

    // -- Copy Asset path -----------------------------------------------------
    if (ImGui::MenuItem("Copy Path"))
    {
        auto path = target ? target->getPath() : currentDirectoryNode->getPath();
        ImGui::SetClipboardText(path.c_str());
    }

    ImGui::Separator();
    // -- Delete - works on both file assets and directories (not on root) ----
    if (target && target != rootNode)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.35f, 0.35f, 1.0f));
        if (ImGui::MenuItem("Delete"))
        {
            pendingDeleteNode    = target;
            pendingDeleteConfirm = true;
        }
        ImGui::PopStyleColor();
    }

    ImGui::EndPopup();
}

// --- Delete confirmation modal -----------------------------------------------

void MEditorAssetWindow::drawDeleteConfirmModal()
{
    if (pendingDeleteConfirm)
    {
        ImGui::OpenPopup("Delete?");
        pendingDeleteConfirm = false;
    }

    ImVec2 centre = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(centre, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(420, 0), ImGuiCond_Appearing);

    if (!ImGui::BeginPopupModal("Delete?", nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize |
                                ImGuiWindowFlags_NoTitleBar))
        return;

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.4f, 0.4f, 1.f));
    ImGui::TextUnformatted("Delete");
    ImGui::PopStyleColor();
    ImGui::Separator();
    ImGui::Spacing();

    const char* name = pendingDeleteNode ? pendingDeleteNode->getName().c_str() : "?";
    const bool  isDir = pendingDeleteNode && pendingDeleteNode->isDirectory;

    if (isDir)
    {
        ImGui::Text("Delete folder \"%s\" and all its contents?", name);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.6f, 0.6f, 0.6f, 1.f));
        ImGui::TextUnformatted("This will remove all files inside the folder.");
        ImGui::PopStyleColor();
    }
    else
    {
        ImGui::Text("Delete \"%s\"?", name);

        // Assets that reference this one keep the reference, now pointing at
        // nothing. Say which, from the reference map.
        auto* editorAM = dynamic_cast<MEditorAssetManager*>(
            MEngineSubsystemRegistry::getSubsystem<IAssetManagerSubsystem>());
        const MAsset* asset = pendingDeleteNode ? pendingDeleteNode->getAsset() : nullptr;
        if (editorAM && asset)
        {
            const auto& users = editorAM->getReferenceMap().getUsedBy(asset->getAssetId());
            if (!users.empty())
            {
                ImGui::Spacing();
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.75f, 0.3f, 1.f));
                ImGui::Text("Used by %d asset%s - their references will break:",
                            static_cast<int>(users.size()), users.size() == 1 ? "" : "s");
                ImGui::PopStyleColor();

                constexpr size_t MAX_LISTED = 6;
                for (size_t i = 0; i < users.size() && i < MAX_LISTED; ++i)
                {
                    const MAsset* user = editorAM->peekAssetById(users[i]);
                    ImGui::BulletText("%s", user ? user->getPath().c_str() : users[i].c_str());
                }
                if (users.size() > MAX_LISTED)
                    ImGui::TextDisabled("...and %d more", static_cast<int>(users.size() - MAX_LISTED));
            }
        }
    }

    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.5f, 0.5f, 0.5f, 1.f));
    ImGui::TextUnformatted("This action cannot be undone.");
    ImGui::PopStyleColor();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // Red-tinted delete button to signal destructive action
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.6f, 0.15f, 0.15f, 1.f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,  ImVec4(0.8f, 0.2f, 0.2f, 1.f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,   ImVec4(0.9f, 0.1f, 0.1f, 1.f));
    if (ImGui::Button("Delete", ImVec2(120, 0)))
    {
        if (pendingDeleteNode)
        {
            // Capture path and type before the tree is rebuilt - the pointer
            // becomes dangling once the manager deletes and rebuilds.
            const SString path  = pendingDeleteNode->getPath();
            const bool    dirOp = pendingDeleteNode->isDirectory;

            auto* editorAM = dynamic_cast<MEditorAssetManager*>(
                MEngineSubsystemRegistry::getSubsystem<IAssetManagerSubsystem>());
            if (editorAM)
            {
                if (dirOp)
                    editorAM->deleteDirectory(path);
                else
                    editorAM->deleteAssetByPath(path);
            }
        }

        // The manager rebuilt its tree, so every node pointer we hold
        // (current folder, history, selection) is dangling now - and the rest
        // of this frame still draws the status bar from the current folder.
        // Re-resolve them from the cached paths straight away. If the current
        // folder itself was deleted, this falls back to the root.
        selectedNode      = nullptr;
        cachedSelectedPath.clear();
        rightClickedNode  = nullptr;
        pendingDeleteNode = nullptr;
        syncWithAssetManager();
        ImGui::CloseCurrentPopup();
    }
    ImGui::PopStyleColor(3);

    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(120, 0)))
    {
        pendingDeleteNode = nullptr;
        ImGui::CloseCurrentPopup();
    }

    ImGui::EndPopup();
}

// --- New Folder popup --------------------------------------------------------

void MEditorAssetWindow::openNewFolderPopup(const SString& targetDir)
{
    std::strncpy(newFolderNameBuffer, "New Folder", sizeof(newFolderNameBuffer) - 1);
    newFolderNameBuffer[sizeof(newFolderNameBuffer) - 1] = '\0';
    newFolderTargetDir    = targetDir;
    pendingNewFolderPopup = true;
}

void MEditorAssetWindow::drawNewFolderPopup()
{
    if (pendingNewFolderPopup)
    {
        ImGui::OpenPopup("##new_folder_dlg");
        pendingNewFolderPopup = false;
    }

    ImVec2 centre = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(centre, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(400, 0), ImGuiCond_Appearing);

    if (!ImGui::BeginPopupModal("##new_folder_dlg", nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize |
                                ImGuiWindowFlags_NoTitleBar))
        return;

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.9f, 0.75f, 0.3f, 1.f));
    ImGui::TextUnformatted("New Folder");
    ImGui::PopStyleColor();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::Text("Name");
    ImGui::SameLine(60);
    ImGui::SetNextItemWidth(-1.f);

    // Auto-focus the text input when the popup first appears
    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();

    bool enterPressed = ImGui::InputText("##nf_name", newFolderNameBuffer,
                                          sizeof(newFolderNameBuffer),
                                          ImGuiInputTextFlags_EnterReturnsTrue);

    ImGui::Spacing();

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.5f, 0.5f, 0.5f, 1.f));
    ImGui::Text("Location: %s/", newFolderTargetDir.c_str());
    ImGui::PopStyleColor();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    const bool canCreate = newFolderNameBuffer[0] != '\0' && !newFolderTargetDir.empty();

    ImGui::BeginDisabled(!canCreate);
    if (ImGui::Button("Create", ImVec2(120, 0)) || (enterPressed && canCreate))
    {
        auto* editorAM = dynamic_cast<MEditorAssetManager*>(
            MEngineSubsystemRegistry::getSubsystem<IAssetManagerSubsystem>());
        if (editorAM)
            editorAM->createDirectory(newFolderTargetDir, SString(newFolderNameBuffer));
        newFolderNameBuffer[0] = '\0';
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(120, 0)))
    {
        newFolderNameBuffer[0] = '\0';
        ImGui::CloseCurrentPopup();
    }

    ImGui::EndPopup();
}


// --- Create from template ------------------------------------------------------

SString MEditorAssetWindow::getCreateTargetDir(SAssetDirectoryNode* clicked) const
{
    SAssetDirectoryNode* dir = (clicked && clicked->isDirectory) ? clicked : currentDirectoryNode;
    if (!dir || dir == rootNode)
        return {};
    return dir->getPath();
}

void MEditorAssetWindow::drawCreateMenuItems(const SString& targetDir)
{
    auto* editorAM = dynamic_cast<MEditorAssetManager*>(
        MEngineSubsystemRegistry::getSubsystem<IAssetManagerSubsystem>());
    if (!editorAM) return;

    if (targetDir.empty())
    {
        ImGui::TextDisabled("Open a folder to create assets here");
        return;
    }

    // ImGui appends to a menu when BeginMenu is called again with the same
    // label, so templates sharing a prefix ("Shader/Lit", "Shader/Toon")
    // end up in one submenu, in registration order.
    for (const auto& tmpl : editorAM->getTemplateRegistry().getAll())
    {
        std::vector<SString> segments;
        for (const auto& seg : tmpl.menuPath.split("/"))
            if (!seg.empty()) segments.push_back(seg);
        if (segments.empty())
            segments.push_back(tmpl.displayName);

        int  opened  = 0;
        bool visible = true;
        for (size_t i = 0; i + 1 < segments.size(); ++i)
        {
            if (!ImGui::BeginMenu(segments[i].c_str())) { visible = false; break; }
            ++opened;
        }

        if (visible)
        {
            ImGui::PushID(tmpl.id.c_str());
            if (ImGui::MenuItem(segments.back().c_str()))
                beginCreateFromTemplate(tmpl.id, targetDir);
            ImGui::PopID();
        }

        for (int i = 0; i < opened; ++i)
            ImGui::EndMenu();
    }

    // Asset creators (asset_creator.h) - e.g. UI Widget, which makes a folder
    // of several assets. Same menu-path rules as templates.
    for (IAssetCreator* creator : MAssetCreatorRegistry::getMenuCreators())
    {
        std::vector<SString> segments;
        for (const auto& seg : creator->getMenuPath().split("/"))
            if (!seg.empty()) segments.push_back(seg);
        if (segments.empty())
            segments.push_back(creator->getDisplayName());

        int  opened  = 0;
        bool visible = true;
        for (size_t i = 0; i + 1 < segments.size(); ++i)
        {
            if (!ImGui::BeginMenu(segments[i].c_str())) { visible = false; break; }
            ++opened;
        }

        if (visible)
        {
            ImGui::PushID(creator);
            if (ImGui::MenuItem(segments.back().c_str()))
                beginCreateFromCreator(creator, targetDir);
            ImGui::PopID();
        }

        for (int i = 0; i < opened; ++i)
            ImGui::EndMenu();
    }
}

void MEditorAssetWindow::beginCreateFromCreator(IAssetCreator* creator, const SString& targetDir)
{
    if (!creator)
        return;

    createTemplateId.clear();
    createCreator   = creator;
    createTargetDir = targetDir;
    createError.clear();
    createParamValues.clear();

    std::strncpy(createNameBuffer, creator->getDefaultName().c_str(), sizeof(createNameBuffer) - 1);
    createNameBuffer[sizeof(createNameBuffer) - 1] = '\0';
    pendingCreatePopup = true;
}

void MEditorAssetWindow::beginCreateFromTemplate(const SString& templateId, const SString& targetDir)
{
    auto* editorAM = dynamic_cast<MEditorAssetManager*>(
        MEngineSubsystemRegistry::getSubsystem<IAssetManagerSubsystem>());
    if (!editorAM) return;

    const SAssetTemplate* tmpl = editorAM->getTemplateRegistry().find(templateId);
    if (!tmpl) return;

    createTemplateId = templateId;
    createCreator    = nullptr;
    createTargetDir  = targetDir;
    createError.clear();
    createParamValues.clear();

    std::strncpy(createNameBuffer, tmpl->defaultName.c_str(), sizeof(createNameBuffer) - 1);
    createNameBuffer[sizeof(createNameBuffer) - 1] = '\0';

    for (const auto& p : tmpl->params)
    {
        std::string value = p.defaultValue.str();
        if (value.empty() && p.kind == ETemplateParamKind::Enum && !p.options.empty())
            value = p.options.front().str();
        createParamValues[p.key] = value;
    }

    pendingCreatePopup = true;
}

void MEditorAssetWindow::collectAssetPaths(SAssetDirectoryNode* root, const std::string& extension,
                                           std::vector<SString>& out)
{
    if (!root) return;

    std::string suffix = "." + extension;
    for (auto& c : suffix) c = (char)std::tolower(c);

    std::queue<SAssetDirectoryNode*> q;
    q.push(root);
    while (!q.empty())
    {
        auto* node = q.front(); q.pop();
        if (!node->isDirectory && node->assetReference)
        {
            std::string path = node->getPath().str();
            // Engine-internal assets (e.g. internal shaders) are not meant to
            // be referenced by user assets; same rule as the menubar dialogs.
            if (path.find("/internal/") != std::string::npos)
            {
                for (auto* child : node->getChildrenNodes())
                    if (child) q.push(child);
                continue;
            }
            std::string lower = path;
            for (auto& c : lower) c = (char)std::tolower(c);
            if (lower.size() >= suffix.size() &&
                lower.compare(lower.size() - suffix.size(), suffix.size(), suffix) == 0)
                out.push_back(node->getPath());
        }
        for (auto* child : node->getChildrenNodes())
            if (child) q.push(child);
    }
    std::sort(out.begin(), out.end());
}

void MEditorAssetWindow::drawCreateAssetPopup()
{
    if (pendingCreatePopup)
    {
        ImGui::OpenPopup("##create_asset_dlg");
        pendingCreatePopup = false;
    }

    ImVec2 centre = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(centre, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(460, 0), ImGuiCond_Appearing);

    if (!ImGui::BeginPopupModal("##create_asset_dlg", nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize |
                                ImGuiWindowFlags_NoTitleBar))
        return;

    auto* am       = MEngineSubsystemRegistry::getSubsystem<IAssetManagerSubsystem>();
    auto* editorAM = dynamic_cast<MEditorAssetManager*>(am);
    const SAssetTemplate* tmpl = editorAM && !createCreator ? editorAM->getTemplateRegistry().find(createTemplateId) : nullptr;
    if (!editorAM || (!tmpl && !createCreator))
    {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    const SString displayName = tmpl ? tmpl->displayName : createCreator->getDisplayName();

    // -- Header ----------------------------------------------------------------
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.9f, 0.75f, 0.3f, 1.f));
    ImGui::Text("New %s", displayName.c_str());
    ImGui::PopStyleColor();
    ImGui::Separator();
    ImGui::Spacing();

    constexpr float LABEL_W = 110.0f;

    // -- Name --------------------------------------------------------------------
    ImGui::Text("Name");
    ImGui::SameLine(LABEL_W);
    ImGui::SetNextItemWidth(-1.f);
    if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
    bool enterPressed = ImGui::InputText("##ca_name", createNameBuffer, sizeof(createNameBuffer),
                                         ImGuiInputTextFlags_EnterReturnsTrue);

    // -- Template parameters (creators have none in the dialog) -----------------
    bool missingRequired = false;
    static const std::vector<STemplateParam> noParams;
    for (const auto& param : tmpl ? tmpl->params : noParams)
    {
        ImGui::PushID(param.key.c_str());
        std::string& value = createParamValues[param.key];

        if (param.required && value.empty())
            missingRequired = true;

        ImGui::Text("%s%s", param.label.c_str(), param.required ? " *" : "");
        ImGui::SameLine(LABEL_W);
        ImGui::SetNextItemWidth(-1.f);

        switch (param.kind)
        {
            case ETemplateParamKind::Text:
            {
                char buf[256] = {};
                std::strncpy(buf, value.c_str(), sizeof(buf) - 1);
                if (ImGui::InputText("##v", buf, sizeof(buf)))
                    value = buf;
                break;
            }

            case ETemplateParamKind::Enum:
            {
                if (ImGui::BeginCombo("##v", value.c_str()))
                {
                    for (const auto& opt : param.options)
                        if (ImGui::Selectable(opt.c_str(), value == opt.str()))
                            value = opt.str();
                    ImGui::EndCombo();
                }
                break;
            }

            case ETemplateParamKind::AssetRef:
            {
                const char* preview = value.empty() ? "<select or drop an asset>" : value.c_str();
                if (ImGui::BeginCombo("##v", preview, ImGuiComboFlags_HeightLarge))
                {
                    std::vector<SString> candidates;
                    collectAssetPaths(rootNode, param.assetExtension.str(), candidates);
                    if (candidates.empty())
                        ImGui::TextDisabled("No .%s assets found", param.assetExtension.c_str());
                    for (const auto& path : candidates)
                        if (ImGui::Selectable(path.c_str(), value == path.str()))
                            value = path.str();
                    ImGui::EndCombo();
                }

                // Accept an asset dragged from the browser (payload = asset id).
                if (am && ImGui::BeginDragDropTarget())
                {
                    if (const ImGuiPayload* payload =
                            ImGui::AcceptDragDropPayload(MAssetReferenceControl::ASSET_REF_TARGET_KEY.c_str()))
                    {
                        const SString assetId(static_cast<const char*>(payload->Data));
                        if (MAsset* asset = am->peekAssetById(assetId))   // path only - don't load it
                            value = asset->getPath().str();
                    }
                    ImGui::EndDragDropTarget();
                }
                break;
            }
        }
        ImGui::PopID();
    }

    // -- Footer ------------------------------------------------------------------
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.5f, 0.5f, 0.5f, 1.f));
    ImGui::Text("Location: %s/", createTargetDir.c_str());
    ImGui::PopStyleColor();

    if (!createError.empty())
    {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.4f, 0.4f, 1.f));
        ImGui::TextWrapped("%s", createError.c_str());
        ImGui::PopStyleColor();
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    const bool canCreate = createNameBuffer[0] != '\0' && !missingRequired;

    ImGui::BeginDisabled(!canCreate);
    if (ImGui::Button("Create", ImVec2(120, 0)) || (enterPressed && canCreate))
    {
        std::map<SString, SString> params;
        for (const auto& [key, value] : createParamValues)
            params[key] = SString(value);

        // On success the manager registers the asset and pings it; the
        // browser navigates to it and selects it next frame.
        const SString created = createCreator
            ? editorAM->createWithCreator(createCreator, createTargetDir, SString(createNameBuffer))
            : editorAM->createAssetFromTemplate(createTemplateId, createTargetDir, SString(createNameBuffer), params);

        if (created.empty())
        {
            createError = "Could not create the asset. See the console for details.";
        }
        else
        {
            createError.clear();
            createParamValues.clear();
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(120, 0)))
    {
        createError.clear();
        createParamValues.clear();
        ImGui::CloseCurrentPopup();
    }

    ImGui::EndPopup();
}

// --- Navigation --------------------------------------------------------------

void MEditorAssetWindow::navigateTo(SAssetDirectoryNode* node)
{
    if (!node || node == currentDirectoryNode) return;

    historyForward.clear();
    cachedHistoryForwardPaths.clear();

    if (currentDirectoryNode)
    {
        historyBack.push_back(currentDirectoryNode);
        cachedHistoryBackPaths.push_back(cachedCurrentPath);
    }

    currentDirectoryNode = node;
    cachedCurrentPath    = node->getPath();
    selectedNode         = nullptr;
    cachedSelectedPath.clear();
}

void MEditorAssetWindow::navigateBack()
{
    if (historyBack.size() <= 1) return;

    historyForward.push_back(currentDirectoryNode);
    cachedHistoryForwardPaths.push_back(cachedCurrentPath);

    currentDirectoryNode = historyBack.back();
    cachedCurrentPath    = cachedHistoryBackPaths.back();
    historyBack.pop_back();
    cachedHistoryBackPaths.pop_back();

    selectedNode = nullptr;
    cachedSelectedPath.clear();
}

// --- Helpers -----------------------------------------------------------------

void MEditorAssetWindow::drawTruncatedLabel(const std::string& text, float maxWidth)
{
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + maxWidth);
    ImGui::TextWrapped("%s", text.c_str());
    ImGui::PopTextWrapPos();
}

void MEditorAssetWindow::selectAssetForInspector(SAssetDirectoryNode* node)
{
    if (!node || node->isDirectory || !node->assetReference) return;
    MEditorApplication::SelectedObject = node->assetReference;
}

void MEditorAssetWindow::onFileDoubleClicked(SAssetDirectoryNode* node)
{
    if (!node || node->isDirectory || !node->assetReference)
        return;
    auto* editorAssetManager = dynamic_cast<MEditorAssetManager*>(MEngineSubsystemRegistry::getSubsystem<IAssetManagerSubsystem>());
    if (editorAssetManager)
        editorAssetManager->openAsset(node->assetReference);
}



sf::Texture* MEditorAssetWindow::getFileIcon(IAssetManagerSubsystem* am, SAssetDirectoryNode* asset) const
{
    // A texture that is already loaded can show itself at no cost. One that
    // is not shows the generic icon until its thumbnail is ready - loading it
    // here would pull every texture in the folder into memory at full size.
    auto* texAsset = dynamic_cast<MTextureAsset*>(asset->getAsset());
    if (texAsset && texAsset->isLoaded())
        return texAsset->getTexture()->getCoreTexture();

    for (const auto& importer : *MAssetImporter::getImporters())
    {
        auto ext = FileIO::getFileExtension(asset->getPath());
        if (importer->canImport(ext))
            return am->getAsset<MTextureAsset>(importer->getIconPath(asset->getAsset()))
                      ->getTexture()->getCoreTexture();
    }

    return am->getAsset<MTextureAsset>(
               SEngineAssetIconPaths::HIGHRES_TEX_ASSET_DEFAULT)
               ->getTexture()->getCoreTexture();
}

void MEditorAssetWindow::doAssetDragSource(SString key,
                                            const sf::Texture& icon,
                                            SAssetDirectoryNode* node)
{
    if (!node->assetReference) return;

    if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
    {
        draggedAssetId = node->assetReference->getAssetId();
        char payloadBuf[512] = {};
        strncpy(payloadBuf, draggedAssetId.c_str(), sizeof(payloadBuf) - 1);
        ImGui::SetDragDropPayload(key.c_str(), payloadBuf, sizeof(payloadBuf));

        ImGui::Image(icon, ImVec2(48, 48));
        ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::TextUnformatted(node->getName().c_str());
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(COL_TEXT_DIM));
        ImGui::TextUnformatted(node->getPath().c_str());
        ImGui::PopStyleColor();
        ImGui::EndGroup();

        ImGui::EndDragDropSource();
    }
}
