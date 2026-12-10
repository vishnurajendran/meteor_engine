//
// Created by ssj5v on 27-09-2024.
//
#pragma once
#ifndef ASSETMANAGER_H
#define ASSETMANAGER_H

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

#include "asset_manager_subsystem.h"
#include "core/engine/assetmanagement/asset/asset_handle.h"
#include "core/engine/subsystem/subsystem_interface.h"
#include "core/object/object.h"
#include "core/utils/delegate.h"

class IDefferedLoadableAsset;
class IAssetSource;
class MAsset;

namespace pugi {
    class xml_document;
}

SCRIPT_BIND_CLASS()
class MAssetManager : public MObject, public IAssetManagerSubsystem
{
    DEFINE_OBJECT_SUBCLASS(MAssetManager)
public:
    // -- Script API --------------------------------------------------------------
    // Static lookups for Lua. They return handles, which resolve by GUID on
    // every get(), never raw pointers - a script can't hold on to an asset
    // that a refresh or reload has since deleted. An unknown path or ID gives
    // a null handle (isValid() == false), not an error.
    //
    //   local clip = MAssetManager.find("assets/sfx/boom.wav")
    //   if clip:isValid() then source:playOneShot(clip) end

    SCRIPT_BIND_FUNC_STATIC()
    static TAssetHandle<MAsset> find(const SString& path);

    SCRIPT_BIND_FUNC_STATIC()
    static TAssetHandle<MAsset> findById(const SString& assetId);

    // "guid:<id>" or a plain path - the format scene files use.
    SCRIPT_BIND_FUNC_STATIC()
    static TAssetHandle<MAsset> findByReference(const SString& reference);

    SCRIPT_BIND_FUNC_STATIC()
    static bool exists(const SString& path);

    // Every loaded asset's path, sorted.
    SCRIPT_BIND_FUNC_STATIC()
    static std::vector<SString> getAssetPaths();

    // -- Always-pack folders -----------------------------------------------------
    // Project folders (e.g. "assets/resources/") that a published game always
    // contains, whether or not a scene references them. Scripts can only look
    // up assets by path at runtime if they live in one of these (or are
    // referenced by a scene); the editor warns when a script looks up one that
    // does not. Paths end with '/'.
    void setAlwaysPackFolders(std::vector<SString> folders);
    [[nodiscard]] const std::vector<SString>& getAlwaysPackFolders() const { return alwaysPackFolders; }
    [[nodiscard]] bool isInAlwaysPackFolder(const SString& assetPath) const;

    // Used by the script API statics; calls onScriptAssetLookup().
    void internal_onScriptAssetLookup(const SString& reference, const TAssetHandle<MAsset>& handle);

    virtual void refresh();
    virtual void init() override { };

    // Called during refresh() with how far it is, 0..1 (e.g. for a loading
    // screen). Empty by default; refresh() then skips counting the files.
    void setRefreshProgressCallback(std::function<void(float)> callback) { refreshProgress = std::move(callback); }
    virtual void cleanup() override;

    // -- Asset source ------------------------------------------------------------
    // Sets where assets are loaded from; MAssetSources::getActive() returns it
    // from then on. Call refresh() afterwards to reload everything. If no
    // source is set, the first use creates createDefaultSource().
    // Thread-safe, like getActiveAssetSource().
    void setAssetSource(std::shared_ptr<IAssetSource> source);
    [[nodiscard]] std::shared_ptr<IAssetSource> getAssetSource() const;   // nullptr until set
    [[nodiscard]] std::shared_ptr<IAssetSource> getActiveAssetSource() override;

    // Builds the standard source for a project:
    //   - project folder (PROJECT_PATH) scanning `projectAssetFolders`
    //   - "meteor_assets/" from the project's own copy when it has one
    //     (<project>/meteor_assets/engine_assets/ exists), so engine asset
    //     GUIDs are stored in the project; otherwise from the engine install
    //     (ENGINE_PATH). Either way it scans "meteor_assets/engine_assets/".
    // When engine and project are the same folder (running from the build
    // output), this is a single directory source scanning both.
    static std::shared_ptr<IAssetSource> createProjectSource(const std::vector<SString>& projectAssetFolders);

    static constexpr const char* ENGINE_ASSET_ROUTE       = "meteor_assets/";
    static constexpr const char* ENGINE_ASSET_SEARCH_PATH = "meteor_assets/engine_assets/";

    // -- Reload ------------------------------------------------------------------
    // Reloads the asset, then rebuilds every loaded asset that depends on it
    // (MAsset::dependsOn), e.g. materials using a reloaded shader.
    virtual bool reloadAsset(MAsset* asset);

    // Destroys the asset at `path` and imports the file again, through the
    // importers, as a new object with the same GUID. Use it when a setting
    // decides the asset's class (a model's importAs) - reloadAsset() keeps
    // the existing object. Handles resolve to the new asset by GUID; raw
    // pointers to the old one dangle. Returns the new asset, or nullptr.
    virtual MAsset* reimportAsset(const SString& path);

    // -- Eviction ----------------------------------------------------------------
    // Unloads lazy assets nobody is using: no TAssetHandle / TAssetRef holds
    // them (asset_ref_count.h) and nothing has accessed them for at least
    // `minIdleSeconds`. Coldest first. With `budgetBytes` > 0 it stops as soon
    // as the loaded lazy assets fit in the budget. The MAsset objects stay;
    // their next use loads them again. Returns how many were unloaded.
    // Main thread, between frames (tick() calls it).
    size_t evictUnusedAssets(float minIdleSeconds, size_t budgetBytes = 0);

    // Bytes the loaded lazy assets take (MAsset::getMemoryFootprint).
    [[nodiscard]] size_t getLoadedAssetMemory() const;

    // Advances the holders' clock every frame and runs evictUnusedAssets()
    // every MEngineSettings::assetEvictionInterval seconds. The applications
    // call it at the start of the frame.
    void tick(float deltaTime) override;

    // Every asset path this manager can provide. The editor lists what is
    // loaded (everything); the player lists the whole package, loaded or not.
    [[nodiscard]] virtual std::vector<SString> listAssetPaths() const;

    // -- Events ------------------------------------------------------------------
    // Main thread. onAssetLoaded fires after an asset is imported: the startup
    // refresh, a file added in the editor, an on-demand load in the player.
    // onAssetReloaded fires after reloadAsset() - hot reload, Save & Reimport -
    // once the asset and its dependents are rebuilt. Systems holding state
    // derived from assets (UI documents, registered fonts) listen here.
    static TMulticastDelegate<MAsset*>& onAssetLoaded();
    static TMulticastDelegate<MAsset*>& onAssetReloaded();

protected:
    // Called by the script API statics (find, findById, findByReference,
    // exists) - in practice only Lua calls them - with the requested
    // reference and the asset it found (nullptr if none). Does not load the
    // asset. The editor overrides it to warn about lookups that would fail
    // in a published game.
    virtual void onScriptAssetLookup(const SString& /*reference*/, MAsset* /*asset*/) {}

    // Default: createProjectSource({"assets/"}). The player will override
    // this to return the package source.
    virtual std::shared_ptr<IAssetSource> createDefaultSource();
    IAssetSource& source();

    // Project asset folders used when no project descriptor supplies them.
    std::vector<SString> DEFAULT_PROJECT_ASSET_FOLDERS = {"assets/"};
    std::vector<MAsset*> defferedLoadableAssetList;  // MAsset* - no cast needed, deferredAssetLoad is virtual on MAsset

    static MAssetManager* managerInstance;
    virtual bool loadAsset(SString path);

    // Assets reloadAsset() must rebuild after `asset` reloads. Default: every
    // deferred-load asset whose dependsOn() names it. The editor narrows the
    // search with its reference map.
    virtual void collectReloadDependents(MAsset* asset, std::vector<MAsset*>& out);
    virtual void addToDeferredLoadableAssetList(MAsset* asset);

    // Removes the asset from every map and list and deletes it. Does not touch
    // the file. Returns false if the path was not registered.
    virtual bool unregisterAsset(const SString& path);

    // Meta goes through the source: <path>.meta on disk, or the package TOC.
    // createMetaFile() is a no-op on read-only sources.
    void createMetaFile(const SString& filePath);
    bool loadMetaData(const SString& path, pugi::xml_document& metaData);
    bool hasMetaData(const SString& path);

private:
    std::function<void(float)>    refreshProgress;
    float                         evictionTimer = 0.0f;
    std::vector<SString>          alwaysPackFolders;
    mutable std::mutex            assetSourceMutex;   // asset loads on other threads (audio streaming) read it
    std::shared_ptr<IAssetSource> assetSource;
};

#endif //ASSETMANAGER_H
