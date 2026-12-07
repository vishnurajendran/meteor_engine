//
// editor_reference_window.cpp
//

#include "editor_reference_window.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>

#include "imgui.h"
#include "imgui-SFML.h"
#include "imnodes.h"

#include "core/engine/assetmanagement/asset/asset.h"
#include "core/engine/assetmanagement/assetmanager/asset_manager_subsystem.h"
#include "core/engine/subsystem/subsystem_registry.h"
#include "core/utils/fileio.h"
#include "editor/app/editorapplication.h"
#include "editor/editorassetmanager/editorassetmanager.h"
#include "editor/editorwindows/registry/editor_subwindow_registry.h"

EDITOR_REGISTER_SUBWINDOW("References", "Window/References", MEditorReferenceWindow)

namespace
{
    // One imnodes context for the editor, made on first draw (the ImGui
    // context exists by then).
    ImNodesContext* g_imnodesContext = nullptr;

    // -- Colours ---------------------------------------------------------------
    // Everything comes from the live ImGui style, so the graph follows the
    // editor theme (Midnight, Dark) and the user's colour edits. In the theme
    // ButtonActive / SliderGrab are the accent, CheckMark its light variant.

    ImU32 themeColour(const ImGuiCol colour, const float alpha = 1.0f)
    {
        ImVec4 value = ImGui::GetStyle().Colors[colour];
        value.w *= alpha;
        return ImGui::ColorConvertFloat4ToU32(value);
    }

    // Destructive red - the same as the asset browser's Delete button.
    constexpr ImU32 COL_MISSING       = IM_COL32(153, 38, 38, 255);
    constexpr ImU32 COL_MISSING_HOVER = IM_COL32(204, 51, 51, 255);

    // Grid, nodes, links, pins, selection box and minimap in theme colours,
    // with the theme's square corners and border width. Cheap; run per frame
    // so a theme change shows up straight away.
    void applyEngineStyle()
    {
        const ImGuiStyle& ui    = ImGui::GetStyle();
        ImNodesStyle&     style = ImNodes::GetStyle();

        style.NodeCornerRounding  = ui.FrameRounding;
        style.NodeBorderThickness = std::max(1.0f, ui.FrameBorderSize);
        style.LinkThickness       = 2.0f;

        unsigned int* c = style.Colors;
        // Canvas recessed like an input field; nodes raised like popups.
        c[ImNodesCol_GridBackground]               = themeColour(ImGuiCol_FrameBg);
        c[ImNodesCol_GridLine]                     = themeColour(ImGuiCol_Border, 0.55f);
        c[ImNodesCol_GridLinePrimary]              = themeColour(ImGuiCol_Border);

        c[ImNodesCol_NodeBackground]               = themeColour(ImGuiCol_MenuBarBg);
        c[ImNodesCol_NodeBackgroundHovered]        = themeColour(ImGuiCol_Button);
        c[ImNodesCol_NodeBackgroundSelected]       = themeColour(ImGuiCol_ButtonHovered);
        c[ImNodesCol_NodeOutline]                  = themeColour(ImGuiCol_Border);

        c[ImNodesCol_TitleBar]                     = themeColour(ImGuiCol_Button);
        c[ImNodesCol_TitleBarHovered]              = themeColour(ImGuiCol_ButtonHovered);
        c[ImNodesCol_TitleBarSelected]             = themeColour(ImGuiCol_HeaderActive);

        c[ImNodesCol_Link]                         = themeColour(ImGuiCol_TextDisabled, 0.8f);
        c[ImNodesCol_LinkHovered]                  = themeColour(ImGuiCol_CheckMark);
        c[ImNodesCol_LinkSelected]                 = themeColour(ImGuiCol_SliderGrab);
        c[ImNodesCol_Pin]                          = themeColour(ImGuiCol_TextDisabled);
        c[ImNodesCol_PinHovered]                   = themeColour(ImGuiCol_CheckMark);

        c[ImNodesCol_BoxSelector]                  = themeColour(ImGuiCol_SliderGrab, 0.15f);
        c[ImNodesCol_BoxSelectorOutline]           = themeColour(ImGuiCol_SliderGrab, 0.80f);

        c[ImNodesCol_MiniMapBackground]            = themeColour(ImGuiCol_WindowBg, 0.85f);
        c[ImNodesCol_MiniMapBackgroundHovered]     = themeColour(ImGuiCol_WindowBg);
        c[ImNodesCol_MiniMapOutline]               = themeColour(ImGuiCol_Border);
        c[ImNodesCol_MiniMapOutlineHovered]        = themeColour(ImGuiCol_SliderGrab);
        c[ImNodesCol_MiniMapNodeBackground]        = themeColour(ImGuiCol_Button);
        c[ImNodesCol_MiniMapNodeBackgroundHovered] = themeColour(ImGuiCol_ButtonHovered);
        c[ImNodesCol_MiniMapNodeBackgroundSelected]= themeColour(ImGuiCol_SliderGrab);
        c[ImNodesCol_MiniMapNodeOutline]           = themeColour(ImGuiCol_Border);
        c[ImNodesCol_MiniMapLink]                  = themeColour(ImGuiCol_TextDisabled, 0.6f);
        c[ImNodesCol_MiniMapLinkSelected]          = themeColour(ImGuiCol_SliderGrab);
        c[ImNodesCol_MiniMapCanvas]                = themeColour(ImGuiCol_FrameBg, 0.6f);
        c[ImNodesCol_MiniMapCanvasOutline]         = themeColour(ImGuiCol_Border);
    }

    MEditorAssetManager* editorAssetManager()
    {
        return dynamic_cast<MEditorAssetManager*>(MEngineSubsystemRegistry::getSubsystem<IAssetManagerSubsystem>());
    }

    // "MStaticMeshAsset" -> "Static Mesh Asset" is overkill; just drop the M.
    SString displayTypeName(const MObject* object)
    {
        std::string name = object->typeInfo().name;
        if (name.size() > 1 && name[0] == 'M' && std::isupper(static_cast<unsigned char>(name[1])))
            name.erase(0, 1);
        return SString(name);
    }

    // Pins derive from the stable node id, so they are stable too.
    int inputPinId(const int nodeId)  { return nodeId * 2; }
    int outputPinId(const int nodeId) { return nodeId * 2 + 1; }
}

MEditorReferenceWindow::MEditorReferenceWindow() : MEditorReferenceWindow(720, 420) {}

MEditorReferenceWindow::MEditorReferenceWindow(const int x, const int y) : MImGuiSubWindow(x, y)
{
    title = "References";
}

MEditorReferenceWindow::~MEditorReferenceWindow()
{
    if (editorContext)
        ImNodes::EditorContextFree(editorContext);
    // Only one reference window exists; it owns the shared context.
    if (g_imnodesContext)
    {
        ImNodes::DestroyContext(g_imnodesContext);
        g_imnodesContext = nullptr;
    }
}

void MEditorReferenceWindow::focusAsset(const SString& assetId)
{
    followSelection = false;
    focus = SFocus{};
    focus.assetId = assetId;
    needsRebuild = true;
}

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------

void MEditorReferenceWindow::onGui(const float deltaTime)
{
    auto* assets = editorAssetManager();
    if (!assets)
    {
        ImGui::TextDisabled("No editor asset manager.");
        return;
    }

    if (!g_imnodesContext)
        g_imnodesContext = ImNodes::CreateContext();
    if (!editorContext)
        editorContext = ImNodes::EditorContextCreate();

    if (followSelection)
        syncWithSelection(*assets);

    // Objects' fields can change at any time; asset references change with the map.
    if (focus.object)
    {
        objectRefreshTimer += deltaTime;
        if (objectRefreshTimer >= 1.0f)
        {
            objectRefreshTimer = 0.0f;
            if (focus.object == MEditorApplication::SelectedObject
                && focus.object->getReferences() != focus.objectReferences)
                needsRebuild = true;
        }
    }
    if (assets->getReferenceMap().getGeneration() != builtGeneration)
        needsRebuild = true;

    if (needsRebuild)
        rebuildGraph(*assets);

    drawToolbar(*assets);
    ImGui::Separator();
    drawGraph(*assets);
}

void MEditorReferenceWindow::syncWithSelection(MEditorAssetManager& assets)
{
    const MObject* selected = MEditorApplication::SelectedObject;
    if (selected == lastSelection)
        return;
    lastSelection = selected;
    if (!selected)
        return;   // keep showing the last focus

    focus = SFocus{};
    if (const auto* asset = dynamic_cast<const MAsset*>(selected))
        focus.assetId = asset->getAssetId();
    else
        focus.object = selected;
    needsRebuild = true;
}

// ---------------------------------------------------------------------------
// Graph building
// ---------------------------------------------------------------------------

SString MEditorReferenceWindow::referenceToAssetId(const MEditorAssetManager& assets, const SString& reference)
{
    if (IAssetManagerSubsystem::isGuidReference(reference))
        return SString(reference.str().substr(ASSET_REF_GUID_PREFIX_LEN));
    if (const MAsset* asset = assets.peekAsset(reference))
        return asset->getAssetId();
    return {};
}

int MEditorReferenceWindow::addAssetNode(const MEditorAssetManager& assets, const SString& assetId, const int column)
{
    if (const auto it = nodeByAssetId.find(assetId); it != nodeByAssetId.end())
        return it->second;

    const auto& map = assets.getReferenceMap();

    SNode node;
    node.assetId     = assetId;
    node.column      = column;
    node.usesCount   = static_cast<int>(map.getUses(assetId).size());
    node.usedByCount = static_cast<int>(map.getUsedBy(assetId).size());

    if (const MAsset* asset = assets.peekAssetById(assetId))
    {
        node.kind   = ENodeKind::Asset;
        node.path   = asset->getPath();
        node.label  = FileIO::getFileName(asset->getPath());
        node.detail = displayTypeName(asset);
    }
    else
    {
        node.kind   = ENodeKind::Missing;
        node.label  = "Missing asset";
        node.detail = assetId;
    }

    const int index = pushNode(std::move(node), SString("asset:") + assetId);
    nodeByAssetId[assetId] = index;
    return index;
}

int MEditorReferenceWindow::pushNode(SNode node, const SString& identity)
{
    const auto [it, inserted] = stableIds.try_emplace(identity, nextNodeId);
    if (inserted)
        ++nextNodeId;
    node.id = it->second;

    nodes.push_back(std::move(node));
    const int index = static_cast<int>(nodes.size()) - 1;
    indexById[nodes[index].id] = index;
    return index;
}

int MEditorReferenceWindow::indexOfNodeId(const int id) const
{
    const auto it = indexById.find(id);
    return it != indexById.end() ? it->second : -1;
}

SString MEditorReferenceWindow::focusIdentity() const
{
    if (!focus.assetId.empty())
        return SString("asset:") + focus.assetId;
    if (focus.object)
        return SString("object:") + SString(std::to_string(reinterpret_cast<uintptr_t>(focus.object)));
    return {};
}

void MEditorReferenceWindow::addMoreNode(const int column, const int hidden)
{
    SNode node;
    node.kind   = ENodeKind::More;
    node.column = column;
    node.label  = SString::format("{0} more", SString::fromInt(hidden));
    node.detail = "not shown";
    pushNode(std::move(node), SString("more:") + SString::fromInt(column));
}

void MEditorReferenceWindow::rebuildGraph(const MEditorAssetManager& assets)
{
    needsRebuild       = false;
    objectRefreshTimer = 0.0f;
    builtGeneration    = assets.getReferenceMap().getGeneration();
    nodes.clear();
    links.clear();
    nodeByAssetId.clear();
    indexById.clear();
    contextNode = -1;

    // A new focus starts a fresh layout; the same focus keeps node ids, so
    // nodes the user moved stay put across rebuilds.
    if (const SString identity = focusIdentity(); identity != layoutFocus)
    {
        layoutFocus = identity;
        stableIds.clear();
        positionedIds.clear();
        nextNodeId    = 0;
        needsRecenter = true;
    }

    const auto& map = assets.getReferenceMap();

    // -- Focus node ----------------------------------------------------------
    std::vector<SString> firstUses;
    if (!focus.assetId.empty())
    {
        const int index = addAssetNode(assets, focus.assetId, 0);
        nodes[index].isFocus = true;
        firstUses = map.getUses(focus.assetId);
    }
    else if (focus.object)
    {
        // Only dereferenced while it is still the selection, so a deleted
        // entity is never touched: after that the last captured references
        // stay on screen.
        if (focus.object == MEditorApplication::SelectedObject)
        {
            focus.objectGuid       = focus.object->getGUID();
            focus.objectLabel      = focus.object->getName();
            focus.objectType       = displayTypeName(focus.object);
            focus.objectReferences = focus.object->getReferences();
        }

        SNode node;
        node.kind    = ENodeKind::Object;
        node.label   = focus.objectLabel;
        node.detail  = focus.objectType;
        node.isFocus = true;
        pushNode(std::move(node), "object");

        for (const auto& reference : focus.objectReferences)
        {
            SString assetId = referenceToAssetId(assets, reference);
            if (!assetId.empty())
                firstUses.push_back(std::move(assetId));
        }
        std::sort(firstUses.begin(), firstUses.end());
        firstUses.erase(std::unique(firstUses.begin(), firstUses.end()), firstUses.end());
        nodes[0].usesCount = static_cast<int>(firstUses.size());
    }
    else
    {
        return;   // nothing selected yet
    }

    // -- Uses side: columns 1..usesDepth --------------------------------------
    std::vector<SString> level = firstUses;
    for (int depth = 1; depth <= usesDepth && !level.empty(); ++depth)
    {
        std::vector<SString> next;
        int shown = 0;
        for (const auto& assetId : level)
        {
            if (nodeByAssetId.contains(assetId))
                continue;
            if (shown == MAX_NODES_PER_COLUMN)
            {
                addMoreNode(depth, static_cast<int>(level.size()) - shown);
                break;
            }
            addAssetNode(assets, assetId, depth);
            ++shown;
            for (const auto& used : map.getUses(assetId))
                next.push_back(used);
        }
        std::sort(next.begin(), next.end());
        next.erase(std::unique(next.begin(), next.end()), next.end());
        level = std::move(next);
    }

    // -- Used-by side: columns -1..-usedByDepth (assets only) -----------------
    if (!focus.assetId.empty())
    {
        level = map.getUsedBy(focus.assetId);
        for (int depth = 1; depth <= usedByDepth && !level.empty(); ++depth)
        {
            std::vector<SString> next;
            int shown = 0;
            for (const auto& assetId : level)
            {
                if (nodeByAssetId.contains(assetId))
                    continue;
                if (shown == MAX_NODES_PER_COLUMN)
                {
                    addMoreNode(-depth, static_cast<int>(level.size()) - shown);
                    break;
                }
                addAssetNode(assets, assetId, -depth);
                ++shown;
                for (const auto& user : map.getUsedBy(assetId))
                    next.push_back(user);
            }
            std::sort(next.begin(), next.end());
            next.erase(std::unique(next.begin(), next.end()), next.end());
            level = std::move(next);
        }
    }

    // -- Links: every "uses" edge between nodes on screen ---------------------
    int linkId = 0;
    for (int from = 0; from < static_cast<int>(nodes.size()); ++from)
    {
        const SNode& node = nodes[from];
        const std::vector<SString>* uses = nullptr;
        if (node.kind == ENodeKind::Object)
            uses = &firstUses;
        else if (node.kind == ENodeKind::Asset)
            uses = &map.getUses(node.assetId);
        if (!uses)
            continue;

        for (const auto& used : *uses)
        {
            const auto it = nodeByAssetId.find(used);
            if (it != nodeByAssetId.end() && it->second != from)
                links.push_back({ linkId++, from, it->second });
        }
    }

    // Nodes that left the graph lose their place: imnodes may drop the
    // position of a node that is not drawn, so one coming back is placed again.
    std::erase_if(positionedIds, [this](const int id) { return !indexById.contains(id); });

    layoutColumns();
}

void MEditorReferenceWindow::layoutColumns()
{
    // Rows within each column, in the order nodes were added.
    std::unordered_map<int, int> rowsInColumn;
    for (auto& node : nodes)
        node.row = rowsInColumn[node.column]++;

    // Centre each column vertically around the focus row.
    for (auto& node : nodes)
    {
        const int count = rowsInColumn[node.column];
        node.row = node.row * 2 - (count - 1);   // in half rows, so odd and even counts both centre
    }
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------

void MEditorReferenceWindow::drawToolbar(MEditorAssetManager& assets)
{
    if (ImGui::Checkbox("Follow selection", &followSelection) && followSelection)
        lastSelection = nullptr;   // pick up the current selection now

    ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0f);
    if (ImGui::SliderInt("Uses depth", &usesDepth, 1, 5))
        needsRebuild = true;

    ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0f);
    if (ImGui::SliderInt("Used-by depth", &usedByDepth, 1, 5))
        needsRebuild = true;

    ImGui::SameLine();
    if (ImGui::Button("Re-center"))
    {
        positionedIds.clear();   // every node back to its column
        needsRecenter = true;
    }

    ImGui::SameLine();
    if (ImGui::Button("Rebuild map"))
        assets.rebuildReferenceMap();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Rescan every asset file for references.\n"
                          "Normally only changed files are rescanned.");

    ImGui::SameLine();
    ImGui::TextDisabled("%d assets indexed", static_cast<int>(assets.getReferenceMap().getIndexedCount()));
}

void MEditorReferenceWindow::drawGraph(MEditorAssetManager& assets)
{
    if (nodes.empty())
    {
        ImGui::TextDisabled("Select an asset or an object to see its references.");
        return;
    }

    ImNodes::EditorContextSet(editorContext);
    applyEngineStyle();

    // Default position only for nodes not placed yet: moved nodes stay put.
    for (const auto& node : nodes)
    {
        if (positionedIds.insert(node.id).second)
            ImNodes::SetNodeGridSpacePos(node.id, ImVec2(node.column * COLUMN_SPACING,
                                                         node.row * ROW_SPACING * 0.5f));
    }

    if (needsRecenter)
    {
        needsRecenter = false;
        // Put the focus node in the middle of the canvas.
        const ImVec2 canvas = ImGui::GetContentRegionAvail();
        ImNodes::EditorContextResetPanning(ImVec2(canvas.x * 0.5f - 90.0f, canvas.y * 0.5f - 40.0f));
    }

    ImNodes::BeginNodeEditor();
    for (int i = 0; i < static_cast<int>(nodes.size()); ++i)
        drawNode(assets, i);
    for (const auto& link : links)
        ImNodes::Link(link.id, outputPinId(nodes[link.fromNode].id), inputPinId(nodes[link.toNode].id));
    ImNodes::MiniMap(0.15f, ImNodesMiniMapLocation_BottomRight);
    ImNodes::EndNodeEditor();

    // -- Interaction (only valid after EndNodeEditor) --------------------------
    int hoveredId = -1;
    const int hovered = ImNodes::IsNodeHovered(&hoveredId) ? indexOfNodeId(hoveredId) : -1;
    if (hovered >= 0)
    {
        const SNode& node = nodes[hovered];
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)
            && (node.kind == ENodeKind::Asset || node.kind == ENodeKind::Missing) && !node.isFocus)
        {
            focusAsset(node.assetId);
        }
        else if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) && node.kind != ENodeKind::More)
        {
            contextNode = hovered;
            ImGui::OpenPopup("##referenceNode");
        }
        else if (!node.path.empty() || !node.detail.empty())
        {
            ImGui::BeginTooltip();
            if (!node.path.empty()) ImGui::TextUnformatted(node.path.c_str());
            if (!node.assetId.empty()) ImGui::TextDisabled("guid:%s", node.assetId.c_str());
            ImGui::EndTooltip();
        }
    }

    drawNodeContextMenu(assets);
}

void MEditorReferenceWindow::drawNode(MEditorAssetManager& assets, const int index)
{
    const SNode& node = nodes[index];

    // Title bar: neutral control colour for assets, the theme accent for the
    // focus (asset or object), destructive red for missing assets, header
    // grey for the "N more" placeholder.
    ImU32 title         = themeColour(ImGuiCol_Button);
    ImU32 titleHovered  = themeColour(ImGuiCol_ButtonHovered);
    ImU32 titleSelected = themeColour(ImGuiCol_HeaderActive);
    if (node.kind == ENodeKind::Missing)
    {
        title = titleSelected = COL_MISSING;
        titleHovered          = COL_MISSING_HOVER;
    }
    else if (node.kind == ENodeKind::More)
    {
        title = titleSelected = themeColour(ImGuiCol_Header);
        titleHovered          = themeColour(ImGuiCol_HeaderHovered);
    }
    else if (node.isFocus)
    {
        title = titleSelected = themeColour(ImGuiCol_ButtonActive);
        titleHovered          = themeColour(ImGuiCol_CheckMark);
    }

    ImNodes::PushColorStyle(ImNodesCol_TitleBar,         title);
    ImNodes::PushColorStyle(ImNodesCol_TitleBarHovered,  titleHovered);
    ImNodes::PushColorStyle(ImNodesCol_TitleBarSelected, titleSelected);

    ImNodes::BeginNode(node.id);

    ImNodes::BeginNodeTitleBar();
    ImGui::TextUnformatted(node.label.c_str());
    ImNodes::EndNodeTitleBar();

    // Input pin: things that use this one connect here.
    ImNodes::BeginInputAttribute(inputPinId(node.id));
    ImGui::TextDisabled("%s", node.kind == ENodeKind::Missing ? "no file" : node.detail.c_str());
    ImNodes::EndInputAttribute();

    if (node.kind == ENodeKind::Asset)
    {
        // Cached thumbnails only; asking for one never loads the asset.
        if (MAsset* asset = assets.peekAssetById(node.assetId))
        {
            if (const sf::Texture* thumbnail = assets.getThumbnail(asset))
                ImGui::Image(*thumbnail, ImVec2(THUMBNAIL_SIZE, THUMBNAIL_SIZE));
            else
                assets.requestThumbnail(asset);
            if (asset->isLoaded())
            {
                // Holders keep it from being evicted (handles, asset references).
                const SAssetRefRecord* record = asset->internal_getRefRecord();
                const int holders = record ? record->holders.load(std::memory_order_relaxed) : 0;
                ImGui::SameLine();
                ImGui::TextDisabled("loaded, %d holder%s", holders, holders == 1 ? "" : "s");
            }
        }
    }
    else if (node.kind == ENodeKind::Missing)
    {
        ImGui::TextDisabled("%.18s...", node.detail.c_str());
    }

    // Output pin: this one's uses connect from here.
    ImNodes::BeginOutputAttribute(outputPinId(node.id));
    if (node.kind == ENodeKind::Asset || node.kind == ENodeKind::Object)
        ImGui::TextDisabled("uses %d  |  used by %d", node.usesCount, node.usedByCount);
    ImNodes::EndOutputAttribute();

    ImNodes::EndNode();

    ImNodes::PopColorStyle();
    ImNodes::PopColorStyle();
    ImNodes::PopColorStyle();
}

void MEditorReferenceWindow::drawNodeContextMenu(MEditorAssetManager& assets)
{
    if (!ImGui::BeginPopup("##referenceNode"))
        return;

    if (contextNode < 0 || contextNode >= static_cast<int>(nodes.size()))
    {
        ImGui::EndPopup();
        return;
    }

    const SNode node = nodes[contextNode];   // copy: focusing rebuilds the list
    ImGui::TextDisabled("%s", node.label.c_str());
    ImGui::Separator();

    const bool isAsset = node.kind == ENodeKind::Asset;
    if (ImGui::MenuItem("Focus", nullptr, false, isAsset || node.kind == ENodeKind::Missing))
        focusAsset(node.assetId);

    if (ImGui::MenuItem("Show in Asset Browser", nullptr, false, isAsset))
        assets.pingAsset(node.assetId);

    if (ImGui::MenuItem("Select", nullptr, false, isAsset))
    {
        if (MAsset* asset = assets.peekAssetById(node.assetId))
            MEditorApplication::SelectedObject = asset;
    }

    if (ImGui::MenuItem("Copy Path", nullptr, false, !node.path.empty()))
        ImGui::SetClipboardText(node.path.c_str());

    if (ImGui::MenuItem("Copy Reference", nullptr, false, !node.assetId.empty()))
        ImGui::SetClipboardText((SString(ASSET_REF_GUID_PREFIX) + node.assetId).c_str());

    ImGui::EndPopup();
}
