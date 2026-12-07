//
// Created by ssj5v on 11-05-2025.
//
// Intended location: src/editor/editorassetmanager/editorassetmanager.h
//

#ifndef EDITORASSETMANAGER_H
#define EDITORASSETMANAGER_H

#include <chrono>
#include <memory>
#include <queue>
#include <set>
#include <map>
#include "core/engine/assetmanagement/assetmanager/assetmanager.h"
#include "asset_creator.h"
#include "asset_template_registry.h"
#include "editor_asset_directory_node.h"
#include "asset_watcher_thread.h"
#include "thumbnail_renderer.h"
#include "references/asset_reference_map.h"

class IWritableAssetSource;
class MDirectoryAssetSource;

// Legacy: prefer createAssetFromTemplate() with the ids in
// builtin_asset_templates.h. Kept so existing UI code keeps compiling.
enum class EShaderTemplate
{
    Lit,
    Unlit,
    UnlitColor,
    Toon,
};

class MEditorAssetManager : public MAssetManager
{
    DEFINE_OBJECT_SUBCLASS(MEditorAssetManager)
public:
    void refresh() override;
    void cleanup() override;
    void openAsset(MAsset* asset);
    virtual int saveDirtyAssets();
    int tickHotReload();

    int getTotalHotReloadCount() const { return totalHotReloadCount; }

    [[nodiscard]] SAssetDirectoryNode* getAssetRootNode() const { return assetsTreeRoot; }

    // -- References ------------------------------------------------------------
    // Which asset uses which (see asset_reference_map.h). Kept up to date on
    // refresh, file changes, saves, imports and deletes.
    [[nodiscard]] const MAssetReferenceMap& getReferenceMap() const { return referenceMap; }

    // Forgets the map and rescans every asset.
    void rebuildReferenceMap();

    // Rescans the assets whose files changed since the last scan (cheap: a
    // stat per asset). For a "Refresh" in tools that read the map.
    void syncReferenceMap();

    // Rescans one asset now instead of waiting for the file watcher - for
    // a file just written (the publisher saves the open scene, then plans).
    void refreshReferences(const SString& path);

    // Asset paths scripts looked up this session that are outside the
    // always-pack folders (see onScriptAssetLookup).
    [[nodiscard]] const std::set<SString>& getScriptLookupWarnings() const { return scriptLookupWarned; }

    // -- Asset ping -- "focus in browser" --------------------------------------
    void    pingAsset(const SString& assetId) { pendingPingAssetId = assetId; }
    SString consumePendingPing()              { SString id = pendingPingAssetId; pendingPingAssetId.clear(); return id; }

    // -- Thumbnail API ---------------------------------------------------------
    sf::Texture*   getThumbnail(MAsset* asset);
    void           requestThumbnail(MAsset* asset);

    // Evict a stale thumbnail (memory + disk) and re-queue rendering.
    // Call after a material save or any property change that should
    // refresh the preview.
    void invalidateThumbnail(MAsset* asset)
    {
        if (!asset) return;
        thumbnailCache.evict(asset->getAssetId());
        thumbnailRenderer.forgetFailure(asset->getAssetId());
        requestThumbnail(asset);
    }

    // -- Asset registration ----------------------------------------------------
    // Imports a file that was just written and registers it with the watcher,
    // synchronously. Every create* method calls this, so new assets appear in
    // the browser in the same frame. Safe to call for a path the watcher also
    // reports later (it is a no-op for already-loaded paths).
    bool onFileAdded(const SString& path, bool rebuildTree = true);

    // Recreates the asset (see MAssetManager::reimportAsset), keeps the
    // watcher, thumbnail and browser tree in step, and re-selects it if it
    // was selected.
    MAsset* reimportAsset(const SString& path) override;

    // -- Asset creation --------------------------------------------------------
    // Templates available for the "Create >" menu. Built-ins are registered on
    // first refresh(); templates.xml files in template directories add more.
    MAssetTemplateRegistry&       getTemplateRegistry()       { ensureTemplatesRegistered(); return templateRegistry; }
    const MAssetTemplateRegistry& getTemplateRegistry() const { return templateRegistry; }

    // Generates content from the template, writes it to a unique path in
    // `directory` (name, name_1, ...), registers it and pings it.
    // Returns the new asset path, or an empty string on failure.
    SString createAssetFromTemplate(const SString& templateId, const SString& directory,
                                    const SString& name,
                                    const std::map<SString, SString>& params = {});

    // -- Typed creation (asset_creator.h) ---------------------------------------
    // Runs the creator registered for T. The handle resolves by GUID, so the
    // next creator can reference the new asset straight away.
    template <typename T>
    TAssetHandle<T> createAsset(const SString& directory, const SString& name,
                                const SAssetInitialisationData& data = SAssetInitialisationData{})
    {
        IAssetCreator* creator = MAssetCreatorRegistry::find(T::staticTypeInfo().hash);
        if (!creator)
        {
            MERROR(SString("EditorAssetManager:: no asset creator is registered for ") + T::staticTypeInfo().name);
            return {};
        }
        const SString path = creator->create(*this, directory, name, &data);
        return path.empty() ? TAssetHandle<T>() : getAsset<T>(path);
    }

    // The Create menu's entry point for creators: defaults, then the new
    // asset is selected in the browser. Returns its path, or empty.
    SString createWithCreator(IAssetCreator* creator, const SString& directory, const SString& name);

    // For creators: a free path "<directory>/<baseName><extension>"
    // (baseName_1, ... if taken). Works for folders with an empty extension.
    SString makeUniqueAssetPath(const SString& directory, const SString& baseName, const SString& extension)
    {
        return makeUniquePath(directory, baseName, extension);
    }

    // For creators: writes a new text file through the asset source and
    // imports it now. False (logged) if either fails.
    bool writeAndImport(const SString& path, const SString& text);

    // Legacy wrappers around createAssetFromTemplate().
    bool createShaderAsset(const SString& directory, const SString& name,
                           EShaderTemplate shaderTemplate);
    bool createSkyboxAsset(const SString& directory, const SString& name);

    // -- Directory management --------------------------------------------------
    bool createDirectory(const SString& parentPath, const SString& dirName);
    bool deleteDirectory(const SString& dirPath);

    // -- Asset deletion --------------------------------------------------------
    bool deleteAsset(MAsset* asset);
    bool deleteAssetByPath(const SString& path);

protected:
    bool unregisterAsset(const SString& path) override;

    // Narrows the dependents to the assets the reference map says use it, then
    // confirms each with dependsOn(), so a reload rebuilds exactly what it did
    // before without checking every deferred asset.
    void collectReloadDependents(MAsset* asset, std::vector<MAsset*>& out) override;

    // Warns (once per path) when a script looks up an asset by path that a
    // published game would not contain: it is outside the always-pack
    // folders, so it only ships if a scene happens to reference it.
    void onScriptAssetLookup(const SString& reference, MAsset* asset) override;

private:
    // Writable view of the active source. nullptr if the active source is
    // read-only (should not happen in the editor).
    IWritableAssetSource* writableSource();

    void buildAssetTree();
    void recursiveBuildAssetTree(std::queue<SString>& pathQueue, SAssetDirectoryNode* parentNode,
                                 MAsset* asset, SString parsedPath);
    void registerAssetsWithWatcher();

    // Drains events from the background watcher thread and processes them
    // on the main thread where GL and asset-map access is safe.
    void handleWatcherEvents();

    void scanDirectories();
    void ensureDirectoryNodeExists(const SString& dirPath);

    SString makeUniquePath(const SString& directory, const SString& baseName,
                           const SString& extension);
    void    ensureTemplatesRegistered();

private:
    SAssetDirectoryNode*   assetsTreeRoot       = nullptr;
    MAssetWatcherThread    watcherThread;
    MThumbnailCache        thumbnailCache;
    MThumbnailRenderer     thumbnailRenderer;
    int                    totalHotReloadCount   = 0;

    // Paths that failed to import are skipped on future NewFile events.
    // A full refresh() clears this set so manual fixes are picked up.
    std::set<SString>      failedAssetPaths;
    SString                pendingPingAssetId;

    std::set<SString>      directoryPaths;
    std::set<SString>      scriptLookupWarned;   // paths already warned about (onScriptAssetLookup)

    MAssetReferenceMap     referenceMap;
    std::chrono::steady_clock::time_point referenceMapLastSave{};   // throttles saveIfDirty()

    MAssetTemplateRegistry templateRegistry;
    bool                   templatesRegistered = false;
};

#endif // EDITORASSETMANAGER_H
