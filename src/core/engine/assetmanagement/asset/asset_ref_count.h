//
// asset_ref_count.h
//
// Who is holding an asset, for eviction (MAssetManager::evictUnusedAssets).
//
// One record per GUID counts the live TAssetHandle and TAssetRef objects that
// point at it (copies included), and remembers when the asset was last used:
// last loaded or accessed (MAsset::ensureLoaded) or last let go (count -> 0).
// An asset is unused when nothing holds it and it hasn't been touched for a
// while. A material sampling a texture through a fresh handle each draw keeps
// the texture's "last used" current, so per-frame users stay loaded too.
//
// Records are keyed by GUID, not by asset object, so counts survive a
// reimport or a refresh (which recreate the MAsset). They are never freed:
// a handle may be destroyed during static shutdown, after the asset manager.
// That is a few dozen bytes per GUID ever seen.
//
// Thread-safe: handles may be copied on any thread.
//

#ifndef ASSET_REF_COUNT_H
#define ASSET_REF_COUNT_H

#include <atomic>
#include <cstdint>

#include "core/utils/sstring.h"

struct SAssetRefRecord
{
    std::atomic<int32_t> holders{0};
    std::atomic<int64_t> lastUsedMs{0};   // MAssetRefRegistry clock
};

class MAssetRefRegistry
{
public:
    // The record for a GUID, created on first use. nullptr for an empty id.
    static SAssetRefRecord* acquire(const SString& assetId);

    static void addHolder(SAssetRefRecord* record)
    {
        if (record)
            record->holders.fetch_add(1, std::memory_order_relaxed);
    }

    static void removeHolder(SAssetRefRecord* record)
    {
        if (record && record->holders.fetch_sub(1, std::memory_order_acq_rel) == 1)
            touch(record);   // let go: idle time counts from now
    }

    static void touch(SAssetRefRecord* record)
    {
        if (record)
            record->lastUsedMs.store(clock.load(std::memory_order_relaxed), std::memory_order_relaxed);
    }

    // The registry's clock, in milliseconds. Advanced once per frame by the
    // asset manager, so touching a record costs one load and one store.
    static int64_t now() { return clock.load(std::memory_order_relaxed); }
    static void    advanceClock();

private:
    static std::atomic<int64_t> clock;
};

#endif // ASSET_REF_COUNT_H
