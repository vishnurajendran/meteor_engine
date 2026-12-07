// asset_handle.h
//
// A stable, typed reference to an asset. Stores the asset's GUID and a
// resolve callback. The handle always resolves by GUID - it does not know
// about file paths or the asset manager.
//
// -- Usage ---------------------------------------------------------------------
//   TAssetHandle<MTextureAsset> tex = manager->getAsset<MTextureAsset>(path);
//   tex->getTexture()        - operator-> resolves via callback + dynamic_cast
//   tex.get()                - explicit resolve, may return nullptr
//   if (tex) { ... }         - bool cast, false when asset not found
//
// -- Converting between types --------------------------------------------------
//   TAssetHandle<MAsset>            base = manager->getAsset<MAsset>(path);
//   TAssetHandle<MStaticMeshAsset>  mesh = base;   // downcast - safe at runtime
//   TAssetHandle<MAsset>            back = mesh;    // upcast  - always valid
//
//   Downcasts that don't match return nullptr from get().
//
// -- Serialisation -------------------------------------------------------------
//   toRefString()  produces "guid:<id>".
//   The manager also accepts a bare asset path at load time — that is
//   converted to a GUID handle immediately. On re-save the reference is
//   always written as "guid:<id>".
//
// -- Creation ------------------------------------------------------------------
//   Handles should only be created through MAssetManager.
//   Do not construct handles manually unless you supply a valid resolver.
//
// -- Holding -------------------------------------------------------------------
//   Every live handle (each copy) counts as a holder of its asset, so the
//   asset is never evicted while one exists (see asset_ref_count.h). Keep a
//   handle for as long as you use data taken out of the asset - a GL texture
//   id, a mesh pointer. A moved-from handle is null.
// -----------------------------------------------------------------------------

#pragma once
#ifndef ASSETHANDLE_H
#define ASSETHANDLE_H

#include <cstddef>
#include <utility>
#include <type_traits>
#include "core/engine/assetmanagement/asset/asset.h"

// Prefix used by every serialized asset reference (scenes, materials, skyboxes…).
//   "guid:<id>"  — resolve by GUID
//   anything else — treated as an asset path
// Lives here (not in the manager) so the handle and the manager share one definition.
inline constexpr const char*  ASSET_REF_GUID_PREFIX     = "guid:";
inline constexpr std::size_t  ASSET_REF_GUID_PREFIX_LEN = 5;

template<typename T>
class TAssetHandle
{
    static_assert(std::is_base_of_v<MAsset, T>, "T must inherit from MAsset");

    // All specialisations are friends so converting constructors can
    // read private members of TAssetHandle<U>.
    template<typename U> friend class TAssetHandle;

public:
    // -- Resolver type ---------------------------------------------------------
    // Returns MAsset* (untyped) so the same function pointer works across all
    // handle types. get() applies dynamic_cast<T*> for type safety.
    using ResolveFunc = MAsset*(*)(const SString&);

private:
    SString          assetId;                     // always a GUID
    ResolveFunc      resolveFunc = nullptr;
    SAssetRefRecord* record      = nullptr;       // holder count for assetId

public:
    TAssetHandle() = default;

    // Primary constructor - called by the asset manager when handing out handles.
    TAssetHandle(const SString& id, ResolveFunc resolver)
        : TAssetHandle(id, resolver, MAssetRefRegistry::acquire(id)) {}

    // With the record already known (the manager has the asset): no lookup.
    TAssetHandle(const SString& id, ResolveFunc resolver, SAssetRefRecord* refRecord)
        : assetId(id), resolveFunc(resolver), record(refRecord)
    {
        MAssetRefRegistry::addHolder(record);
    }

    TAssetHandle(const TAssetHandle& other)
        : assetId(other.assetId), resolveFunc(other.resolveFunc), record(other.record)
    {
        MAssetRefRegistry::addHolder(record);
    }

    TAssetHandle(TAssetHandle&& other) noexcept
        : assetId(std::move(other.assetId)), resolveFunc(other.resolveFunc), record(other.record)
    {
        other.assetId.clear();
        other.resolveFunc = nullptr;
        other.record      = nullptr;
    }

    TAssetHandle& operator=(const TAssetHandle& other)
    {
        if (this != &other)
        {
            MAssetRefRegistry::addHolder(other.record);   // before releasing ours: same record is fine
            MAssetRefRegistry::removeHolder(record);
            assetId     = other.assetId;
            resolveFunc = other.resolveFunc;
            record      = other.record;
        }
        return *this;
    }

    TAssetHandle& operator=(TAssetHandle&& other) noexcept
    {
        if (this != &other)
        {
            MAssetRefRegistry::removeHolder(record);
            assetId     = std::move(other.assetId);
            resolveFunc = other.resolveFunc;
            record      = other.record;
            other.assetId.clear();
            other.resolveFunc = nullptr;
            other.record      = nullptr;
        }
        return *this;
    }

    ~TAssetHandle() { MAssetRefRegistry::removeHolder(record); }

    // -- Converting constructor ------------------------------------------------
    // Allows conversion between any TAssetHandle<U> and TAssetHandle<T> as
    // long as both U and T derive from MAsset.
    //
    // Upcast   (Derived -> Base):  always valid.
    // Downcast (Base -> Derived):  compiles, but get() returns nullptr if the
    //                              underlying asset isn't actually a T.
    //
    // The resolver is copied as-is because it returns MAsset* - the
    // dynamic_cast<T*> in get() handles type narrowing.
    template<typename U>
    TAssetHandle(const TAssetHandle<U>& other)  // NOLINT(google-explicit-constructor)
        : assetId(other.assetId)
        , resolveFunc(other.resolveFunc)
        , record(other.record)
    {
        static_assert(std::is_base_of_v<MAsset, U>, "U must inherit from MAsset");
        MAssetRefRegistry::addHolder(record);
    }

    // -- Resolution ------------------------------------------------------------

    // Resolves through the callback every call, then dynamic_cast<T*> for
    // type safety. Returns nullptr if the handle is null, the asset isn't
    // loaded, or the asset isn't actually a T.
    T* get() const
    {
        if (assetId.empty() || !resolveFunc)
            return nullptr;
        return dynamic_cast<T*>(resolveFunc(assetId));
    }

    T* operator->() const { return get(); }
    T& operator*()  const { return *get(); }

    // -- State queries ---------------------------------------------------------

    // True if the handle has a GUID AND the asset is currently loaded
    // AND the asset is actually a T.
    explicit operator bool() const { return isValid(); }
    bool isValid() const { return get() != nullptr; }

    // True if the handle was never assigned (no GUID at all).
    bool isNull() const { return assetId.empty(); }

    // -- Accessors -------------------------------------------------------------

    const SString& getAssetId() const { return assetId; }

    // -- Serialisation ---------------------------------------------------------

    // Always produces "guid:<id>". Returns empty string for null handles.
    SString toRefString() const
    {
        if (assetId.empty()) return SString();
        return SString(ASSET_REF_GUID_PREFIX) + assetId;
    }

    // -- Comparison ------------------------------------------------------------

    bool operator==(const TAssetHandle<T>& other) const { return assetId == other.assetId; }
    bool operator!=(const TAssetHandle<T>& other) const { return assetId != other.assetId; }
};

// -- Strict cast --------------------------------------------------------------
// The converting constructor keeps the GUID even when the asset is another
// type (get() then returns nullptr, but the handle still carries the ID, and
// widening it back to TAssetHandle<MAsset> makes it look valid again).
// This drops the GUID instead when the asset is loaded and is NOT a To, so a
// texture handle never poses as an audio clip handle. A handle whose asset
// isn't loaded right now keeps its GUID - it may resolve after a reload.
// Used by the generated Lua bindings at the script boundary.
template <typename To, typename From>
TAssetHandle<To> strictAssetCast(const TAssetHandle<From>& handle)
{
    static_assert(std::is_base_of_v<MAsset, To>, "To must inherit from MAsset");
    TAssetHandle<To> typed(handle);
    if (typed.isValid() || !TAssetHandle<MAsset>(handle).isValid())
        return typed;
    return TAssetHandle<To>();
}

#endif // ASSETHANDLE_H
