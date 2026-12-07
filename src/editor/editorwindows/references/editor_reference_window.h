//
// editor_reference_window.h
//
// Window/References - a node graph of what an asset uses and what uses it,
// read from the asset reference map (no asset is loaded to draw it).
//
//   used by  <-  [ focus ]  ->  uses
//
// The focus follows the editor selection by default: an asset shows both
// directions; any other object (an entity, ...) shows the assets it refers to
// through MObject::getReferences(). Double-click a node to focus it, right-
// click for more. Missing assets - referenced GUIDs with no file - are red.
//

#pragma once
#ifndef EDITOR_REFERENCE_WINDOW_H
#define EDITOR_REFERENCE_WINDOW_H

#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "editor/window/imgui/imguisubwindow.h"

struct ImNodesContext;
struct ImNodesEditorContext;
class MAsset;
class MEditorAssetManager;
class MObject;

class MEditorReferenceWindow : public MImGuiSubWindow
{
    DEFINE_OBJECT_SUBCLASS(MEditorReferenceWindow)

public:
    MEditorReferenceWindow();
    explicit MEditorReferenceWindow(int x, int y);
    ~MEditorReferenceWindow() override;

    void onGui(float deltaTime) override;

    // Focuses an asset and stops following the selection (asset browser's
    // "Show References").
    void focusAsset(const SString& assetId);

private:
    enum class ENodeKind { Asset, Missing, Object, More };

    struct SNode
    {
        int       id   = 0;    // imnodes id, stable while the focus stays the same
        ENodeKind kind = ENodeKind::Asset;
        SString   assetId;     // Asset / Missing
        SString   label;
        SString   detail;      // type name, or the GUID of a missing asset
        SString   path;
        int       column  = 0; // < 0 used-by side, > 0 uses side
        int       row     = 0;
        int       usesCount   = 0;
        int       usedByCount = 0;
        bool      isFocus = false;
    };

    struct SLink { int id; int fromNode; int toNode; };

    // Which object the graph is built around.
    struct SFocus
    {
        SString assetId;                    // set when focusing an asset
        const MObject* object = nullptr;    // set when focusing another object (compared, not dereferenced later)
        SString objectGuid;
        SString objectLabel;
        SString objectType;
        std::vector<SString> objectReferences;   // captured at rebuild time
    };

    void syncWithSelection(MEditorAssetManager& assets);
    void rebuildGraph(const MEditorAssetManager& assets);
    int  addAssetNode(const MEditorAssetManager& assets, const SString& assetId, int column);
    void addMoreNode(int column, int hidden);
    int  pushNode(SNode node, const SString& identity);   // assigns the stable id
    void layoutColumns();
    [[nodiscard]] int indexOfNodeId(int id) const;
    [[nodiscard]] SString focusIdentity() const;

    void drawToolbar(MEditorAssetManager& assets);
    void drawGraph(MEditorAssetManager& assets);
    void drawNode(MEditorAssetManager& assets, int index);
    void drawNodeContextMenu(MEditorAssetManager& assets);

    // Accepts "guid:<id>" or a path; returns the GUID ("" if unknown path).
    static SString referenceToAssetId(const MEditorAssetManager& assets, const SString& reference);

    static constexpr int   MAX_NODES_PER_COLUMN = 40;
    static constexpr float COLUMN_SPACING       = 280.0f;
    static constexpr float ROW_SPACING          = 96.0f;
    static constexpr float THUMBNAIL_SIZE       = 40.0f;

    ImNodesEditorContext* editorContext = nullptr;

    SFocus              focus;
    bool                followSelection = true;
    const MObject*      lastSelection   = nullptr;
    int                 usesDepth       = 1;
    int                 usedByDepth     = 1;

    std::vector<SNode>  nodes;
    std::vector<SLink>  links;
    std::unordered_map<SString, int> nodeByAssetId;
    bool                needsRebuild    = true;

    // Layout. A node gets its default position once, the first time it is
    // shown for the current focus; after that the user can move it and
    // rebuilds (map changes, entity edits) leave it where it is. Changing the
    // focus or pressing Re-center starts over.
    std::unordered_map<SString, int> stableIds;       // node identity -> imnodes id
    std::unordered_set<int>          positionedIds;   // ids that have been placed
    std::unordered_map<int, int>     indexById;       // imnodes id -> index in nodes
    int                 nextNodeId      = 0;
    SString             layoutFocus;                  // focusIdentity() the ids belong to
    bool                needsRecenter   = false;
    uint64_t            builtGeneration = 0;
    float               objectRefreshTimer = 0.0f;
    int                 contextNode     = -1;
};

#endif // EDITOR_REFERENCE_WINDOW_H
