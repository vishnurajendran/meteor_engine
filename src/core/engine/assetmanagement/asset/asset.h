//
// Created by ssj5v on 27-09-2024.
//

#ifndef MASSET_H
#define MASSET_H
#include <cstdint>
#include <vector>

#include "core/object/object.h"
#include "asset_ref_count.h"
#include "defferedloadableasset.h"

// Where a lazily loaded asset is in its two-step load.
//   Unloaded - registered from its meta only (path, GUID, import settings);
//              the file itself has not been read.
//   Loading  - onLoad() is running.
//   Ready    - fully loaded and usable.
//   Failed   - onLoad() failed. Stays failed until the asset is reloaded.
// Assets that do not opt in to lazy loading are Ready from construction.
enum class EAssetLoadState : uint8_t
{
    Unloaded,
    Loading,
    Ready,
    Failed,
};

SCRIPT_BIND_CLASS()
class MAsset : public MObject, public IDefferedLoadableAsset
{
    DEFINE_OBJECT_SUBCLASS(MAsset)
protected:
    SString path;
    SString assetId;
    bool valid = false;

    // -- Lazy loading ---------------------------------------------------------
    // An importer creates the asset from its meta alone (the lightweight load).
    // A lazy asset calls markLazy() in its constructor and does its real work
    // in onLoad(), which runs on first use through ensureLoaded(). Every
    // manager lookup that hands out a usable asset (handle get(), the unsafe
    // getters) and every data accessor of a lazy asset calls ensureLoaded(),
    // so callers never see a half-loaded asset.
    //
    // Loading happens on the calling thread and may touch GL, so lazy assets
    // must only be used from the main thread.
    void markLazy() { lazy = true; loadState = EAssetLoadState::Unloaded; }

    // Read the file and build the runtime data. Return true on success.
    // Default: the asset loaded eagerly in its constructor, report that.
    virtual bool onLoad() { return valid; }

    // Free the runtime data, keeping everything the lightweight load set up
    // (path, GUID, import settings). Only called for lazy assets.
    virtual void onUnload() {}

    // For lazy assets' requestReload(): records the outcome of a reload that
    // ran while the asset was loaded.
    void setLoadResult(bool ok)
    {
        valid     = ok;
        loadState = ok ? EAssetLoadState::Ready : EAssetLoadState::Failed;
    }

public:
    MAsset(const SString& path);
    ~MAsset() override = default;

    SCRIPT_BIND_FUNC()
    SString getPath() const;

    /// Absolute path on disk, resolved through the active asset source.
    /// Empty when the asset is not backed by a loose file (package builds),
    /// so only use it for editor features like "open in external program".
    SCRIPT_BIND_FUNC()
    SString getFullPath() const;

    // True if the asset is usable. Loads a lazy asset that has not been
    // loaded yet - use isLoaded() / getLoadState() to ask without loading.
    SCRIPT_BIND_FUNC()
    bool isValid() const;

    // -- Lazy loading ---------------------------------------------------------
    // Runs the full load if the asset is Unloaded. Returns true if the asset
    // is Ready afterwards. Cheap when already loaded (one compare), so data
    // accessors call it on every access. Logically const: loading does not
    // change what the asset is, only whether its data is in memory.
    bool ensureLoaded() const;

    [[nodiscard]] EAssetLoadState getLoadState() const { return loadState; }
    [[nodiscard]] bool isLoaded() const { return loadState == EAssetLoadState::Ready; }
    [[nodiscard]] bool isLazy() const { return lazy; }

    // Drops a lazy asset's runtime data; the next use loads it again.
    // No-op for eager assets and assets that are not loaded. Raw pointers
    // into the asset's data (meshes, textures) are invalid afterwards, so
    // only unload what nothing is using.
    void unload();

    SCRIPT_BIND_FUNC()
    SString getAssetId() const { return assetId; }

    void internal_SetAssetId(const SString& assetId);

    // Holder count and last-use time for this GUID (see asset_ref_count.h).
    // nullptr until the asset has an id.
    [[nodiscard]] SAssetRefRecord* internal_getRefRecord() const { return refRecord; }

    // Rough bytes the loaded data takes (CPU + GPU), for the eviction memory
    // budget. 0 when not loaded or not known.
    [[nodiscard]] virtual size_t getMemoryFootprint() const { return 0; }

    // tries handling of asset open request.
    virtual bool openAsset() { return false; }

    // force a reload on asset
    virtual bool requestReload() = 0;

    // Override in subclasses that support saving (e.g. MMaterialAsset).
    // Returns true on success. Clears the dirty flag on successful save.
    // Saving goes through the writable asset source, so it fails cleanly
    // (returns false) in builds that run from a read-only package.
    virtual bool save() { return false; }

    /// Inform that this asset needs deferred loading.\n\n
    /// By default, the assets do not need deferred loading,
    /// but some assets like material will need to depend on another asset
    /// like shader to get all available properties for a specific shader.
    /// so setting this true, will allow the asset to have another pass at loading after
    /// all independent assets are loaded, giving the dependencies to be resolved without any
    /// issue
    virtual bool hasDeferredLoad() const override { return false; }

    /// Override this method to do all loading asset after all other independent assets are ready.\n\n
    /// This does not guarantee that all deferred loads will succeed, since an asset could be dependent
    /// on another deferred load asset, at this point the order will dictate the asset-load success
    /// Return true if this asset must be rebuilt when the asset at `assetPath`
    /// is reloaded (e.g. a material depends on its shader, a cubemap on its
    /// face textures). MAssetManager::reloadAsset() calls
    /// deferredAssetLoad(true) on every dependent, so only assets with
    /// hasDeferredLoad() == true are considered.
    virtual bool dependsOn(const SString& assetPath) const { return false; }

    virtual void deferredAssetLoad(bool forced) override
    {
        /* Do nothing here at this level, this function is used for late
         * loading some assets, when there is dependency on other assets.
         */
    }

private:
    mutable EAssetLoadState loadState = EAssetLoadState::Ready;
    bool lazy = false;
    SAssetRefRecord* refRecord = nullptr;

    friend class MAssetTransientLoadScope;
};

// MAssetTransientLoadScope
//
// Records every lazy asset that finishes loading while the scope is alive and
// unloads them again when it ends. For work that needs an asset's data only
// briefly, such as rendering a thumbnail: assets that were already loaded
// before the scope are left alone. Scopes nest; an asset belongs to the
// innermost scope that saw it load. Main thread only.
class MAssetTransientLoadScope
{
public:
    MAssetTransientLoadScope();
    ~MAssetTransientLoadScope();

    MAssetTransientLoadScope(const MAssetTransientLoadScope&)            = delete;
    MAssetTransientLoadScope& operator=(const MAssetTransientLoadScope&) = delete;

    // Stop tracking an asset so it stays loaded when the scope ends.
    void keep(const MAsset* asset);

private:
    friend class MAsset;
    static MAssetTransientLoadScope* current;

    MAssetTransientLoadScope* previous = nullptr;
    std::vector<MAsset*>      loaded;
};

#endif // MASSET_H
