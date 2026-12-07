//
// asset_ref_count.cpp
//

#include "asset_ref_count.h"

#include <chrono>
#include <mutex>
#include <unordered_map>

std::atomic<int64_t> MAssetRefRegistry::clock{0};

namespace
{
    // Leaked on purpose (see the header): handles may outlive everything.
    std::mutex& registryMutex()
    {
        static auto* mutex = new std::mutex();
        return *mutex;
    }

    std::unordered_map<SString, SAssetRefRecord*>& records()
    {
        static auto* map = new std::unordered_map<SString, SAssetRefRecord*>();
        return *map;
    }
}

SAssetRefRecord* MAssetRefRegistry::acquire(const SString& assetId)
{
    if (assetId.empty())
        return nullptr;

    std::lock_guard lock(registryMutex());
    auto& map = records();
    if (const auto it = map.find(assetId); it != map.end())
        return it->second;

    auto* record = new SAssetRefRecord();
    record->lastUsedMs.store(clock.load(std::memory_order_relaxed), std::memory_order_relaxed);
    map.emplace(assetId, record);
    return record;
}

void MAssetRefRegistry::advanceClock()
{
    using namespace std::chrono;
    clock.store(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count(),
                std::memory_order_relaxed);
}
