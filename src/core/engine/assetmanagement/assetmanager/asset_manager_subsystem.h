//
// Created by ssj5v on 18-05-2026.
//

#ifndef ASSET_MANAGER_SUBSYSTEM_H
#define ASSET_MANAGER_SUBSYSTEM_H
#include <map>
#include <memory>
#include <vector>

#include "core/engine/assetmanagement/asset/asset_handle.h"
#include "core/engine/subsystem/subsystem_interface.h"

class IAssetSource;

class IAssetManagerSubsystem : public IEngineSubSystem {
public:
    IAssetManagerSubsystem() { instanceRef = this; }
    ~IAssetManagerSubsystem() override = default;
    virtual void refresh() = 0;

    // Where asset bytes come from: the project folder(s) in the editor, the
    // package in a published game. Safe to call from any thread - the
    // shared_ptr keeps the source alive even if the main thread swaps it
    // mid-call. Never nullptr. Most code goes through MAssetSources::getActive().
    [[nodiscard]] virtual std::shared_ptr<IAssetSource> getActiveAssetSource() = 0;

public:
    // -- Lookups and lazy loading ------------------------------------------------
    // Assets are registered from their meta only (see MAsset::ensureLoaded).
    // getAsset / getAssetById / getAssetFromReference just hand out a handle
    // and load nothing; the asset loads the first time the handle is
    // dereferenced (get(), ->, isValid()). The internal_unsafe_ getters load
    // straight away. peekAsset / peekAssetById never load - use them where
    // only the path, GUID, type or import settings are needed (asset browser,
    // drag and drop type checks).
    //
    // Every handle returned resolves by GUID. The path is only used to
    // locate the asset and extract its GUID at creation time.
    template <typename T>
    TAssetHandle<T> getAsset(SString path) {
        static_assert(std::is_base_of_v<MAsset, T>, "T must inherit from MAsset");

        if (!assetMap.contains(path))
            loadOnDemand(path);

        if (assetMap.contains(path)) {
            auto* raw = dynamic_cast<T*>(assetMap[path]);
            if (raw && !raw->getAssetId().empty())
                return makeHandle<T>(raw);
        }
        return TAssetHandle<T>();
    }

    template <typename T>
    TAssetHandle<T> getAssetById(const SString& assetId) {
        static_assert(std::is_base_of_v<MAsset, T>, "T must inherit from MAsset");

        if (!assetMapByAssetId.contains(assetId))
            loadOnDemandById(assetId);

        if (const auto it = assetMapByAssetId.find(assetId); it != assetMapByAssetId.end() && it->second)
            return makeHandle<T>(it->second);
        return TAssetHandle<T>();
    }

private:
    // The asset already knows its holder record: no registry lookup, which
    // matters for code that asks for a handle every draw.
    template <typename T>
    static TAssetHandle<T> makeHandle(MAsset* asset)
    {
        SAssetRefRecord* record = asset->internal_getRefRecord();
        return record ? TAssetHandle<T>(asset->getAssetId(), &resolveByGuid, record)
                      : TAssetHandle<T>(asset->getAssetId(), &resolveByGuid);
    }

public:

    // Parses a serialized asset reference.
    //
    //   "guid:abc-123"            : getAssetById<T>("abc-123")
    //   "assets/tex.png"          : getAsset<T>("assets/tex.png")   — no prefix = path
    //   ""                        : null handle
    //
    // Both return a GUID handle. On re-save, toRefString() writes "guid:".
    // This lets hand-written files use human-readable paths that are
    // automatically upgraded to stable GUIDs the next time they are saved.
    //
    // Cost: one prefix compare + one std::map lookup — same order as getAsset().

    template <typename T>
    TAssetHandle<T> getAssetFromReference(const SString& refString) {
        static_assert(std::is_base_of_v<MAsset, T>, "T must inherit from MAsset");

        const std::string& s = refString.str();
        if (s.empty())
            return TAssetHandle<T>();

        if (isGuidReference(refString))
            return getAssetById<T>(SString(s.substr(ASSET_REF_GUID_PREFIX_LEN)));

        return getAsset<T>(refString);
    }

    // Registered asset at `path`, loaded or not. Does not load it and does not
    // import it on demand (player). nullptr if not registered.
    [[nodiscard]] MAsset* peekAsset(const SString& path) const
    {
        const auto it = assetMap.find(path);
        return it != assetMap.end() ? it->second : nullptr;
    }

    [[nodiscard]] MAsset* peekAssetById(const SString& assetId) const
    {
        const auto it = assetMapByAssetId.find(assetId);
        return it != assetMapByAssetId.end() ? it->second : nullptr;
    }

    // -- Core assets -------------------------------------------------------------
    // Engine files looked up by name instead of GUID, with no meta and no
    // MAsset: shader include files and the Lua engine modules. Names are
    // "<prefix><file>", e.g. "shader_utils/meteor_vertex_utils.glsl".
    //
    // Only a published game provides them (from the package). Otherwise
    // providesCoreAssets() is false and the systems that need these files
    // read them from the engine install instead.
    static constexpr const char* CORE_SHADER_UTILS = "shader_utils/";   // shader #include files
    static constexpr const char* CORE_LUA_MODULES  = "lua_modules/";    // Behaviour, MMath, ...

    [[nodiscard]] virtual bool providesCoreAssets() const { return false; }
    // Every core asset name starting with `prefix`, sorted.
    [[nodiscard]] virtual std::vector<SString> listCoreAssets(const SString& /*prefix*/) const { return {}; }
    // False if there is no core asset with that name.
    virtual bool loadCoreAsset(const SString& /*name*/, SString& /*outData*/) const { return false; }

    // True if the string uses the "guid:<id>" form.
    static bool isGuidReference(const SString& refString)
    {
        const std::string& s = refString.str();
        return s.size() > ASSET_REF_GUID_PREFIX_LEN
            && s.compare(0, ASSET_REF_GUID_PREFIX_LEN, ASSET_REF_GUID_PREFIX) == 0;
    }

    // Rewrites any reference (path or guid) into the canonical "guid:<id>" form.
    // If the asset can't be found the original string is returned unchanged, so
    // a broken reference is never silently erased on save.
    // Does not load the asset: the type is checked on the registered object.
    template <typename T = MAsset>
    SString toCanonicalReference(const SString& refString)
    {
        const auto handle = getAssetFromReference<T>(refString);
        if (handle.isNull())
            return refString;
        return dynamic_cast<T*>(peekAssetById(handle.getAssetId())) ? handle.toRefString() : refString;
    }

protected:
    // Named to discourage casual use. Exist for engine-internal hot paths
    // that need to avoid the handle overhead.
    //
    // WARNING: raw pointers become dangling after refresh(). Do not store them
    // across frames unless you know the asset will not be reloaded.

    template <typename T>
    T* internal_unsafe_getAsset(SString path) {
        static_assert(std::is_base_of_v<MAsset, T>, "T must inherit from MAsset");

        if (!assetMap.contains(path))
            loadOnDemand(path);

        if (assetMap.contains(path))
            return loadedOrNull<T>(assetMap[path]);
        return nullptr;
    }

    template <typename T>
    T* internal_unsafe_getAssetById(const SString& assetId) {
        static_assert(std::is_base_of_v<MAsset, T>, "T must inherit from MAsset");

        if (!assetMapByAssetId.contains(assetId))
            loadOnDemandById(assetId);

        if (assetMapByAssetId.contains(assetId))
            return loadedOrNull<T>(assetMapByAssetId[assetId]);
        return nullptr;
    }

    // The asset as a T, fully loaded; nullptr if it is not a T or failed to
    // load. The type is checked first so a wrong-type lookup loads nothing.
    template <typename T>
    static T* loadedOrNull(MAsset* asset)
    {
        T* typed = dynamic_cast<T*>(asset);
        return typed && typed->ensureLoaded() ? typed : nullptr;
    }

    // Single non-template static function returning MAsset*. Shared by every
    // TAssetHandle regardless of T. Type narrowing happens in
    // TAssetHandle::get() via dynamic_cast<T*>.

    // Runs on every handle dereference, so the loaded case is one map lookup
    // plus one compare. A lazy asset loads here on first use; one that failed
    // to load resolves to nullptr, like a missing asset.
    static MAsset* resolveByGuid(const SString& assetId)
    {
        auto* mgr = instanceRef;
        const auto it = mgr->assetMapByAssetId.find(assetId);
        MAsset* asset = it != mgr->assetMapByAssetId.end() ? it->second : mgr->loadOnDemandById(assetId);
        return asset && asset->ensureLoaded() ? asset : nullptr;
    }

    // Lazy-loading hooks, called when a lookup misses. The editor imports
    // every asset up front and keeps these as no-ops; the player imports the
    // asset from the package on first use (see MPlayerAssetManager). Return
    // the asset, or nullptr if it does not exist.
    virtual MAsset* loadOnDemand(const SString& /*path*/)        { return nullptr; }
    virtual MAsset* loadOnDemandById(const SString& /*assetId*/) { return nullptr; }

protected:
    const SString META_FILE_EXTENSION = "meta";
    const SString ASSET_FILE_TAG = "asset_id";
    const SString ASSET_ID_ATTRIB = "id";

    std::map<SString, MAsset*> assetMap;
    std::map<SString, MAsset*> assetMapByAssetId;
    static IAssetManagerSubsystem* instanceRef;
};

#endif //ASSET_MANAGER_SUBSYSTEM_H
