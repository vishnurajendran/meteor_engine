//
// Created by ssj5v on 27-09-2024.
//

#include "asset.h"

#include "core/engine/assetmanagement/source/asset_sources.h"
#include "core/utils/fileio.h"
#include "core/utils/logger.h"

#include <algorithm>

MAsset::MAsset(const SString& path) {
    name = SString::format("Asset_{0}", FileIO::getFileName(path));
    this->path = path;
}

SString MAsset::getPath() const { return path; }

SString MAsset::getFullPath() const
{
    return MAssetSources::getActive()->getDiskPath(path);
}

bool MAsset::isValid() const { return ensureLoaded() && valid; }

bool MAsset::ensureLoaded() const
{
    // Every data access counts as a use: eviction leaves recently used assets alone.
    MAssetRefRegistry::touch(refRecord);

    switch (loadState)
    {
        case EAssetLoadState::Ready:    return true;
        case EAssetLoadState::Failed:   return false;
        // Asked for itself while loading (a dependency cycle): report not
        // ready instead of recursing.
        case EAssetLoadState::Loading:  return false;
        case EAssetLoadState::Unloaded: break;
    }

    auto* self = const_cast<MAsset*>(this);
    loadState = EAssetLoadState::Loading;
    const bool ok = self->onLoad();
    self->valid = ok;
    loadState = ok ? EAssetLoadState::Ready : EAssetLoadState::Failed;

    if (ok && MAssetTransientLoadScope::current)
        MAssetTransientLoadScope::current->loaded.push_back(self);
    if (!ok)
        MWARN("MAsset:: failed to load " + path);
    return ok;
}

void MAsset::unload()
{
    if (!lazy || loadState != EAssetLoadState::Ready)
        return;
    onUnload();
    valid     = false;
    loadState = EAssetLoadState::Unloaded;
}

// -- MAssetTransientLoadScope -------------------------------------------------

MAssetTransientLoadScope* MAssetTransientLoadScope::current = nullptr;

MAssetTransientLoadScope::MAssetTransientLoadScope()
    : previous(current)
{
    current = this;
}

MAssetTransientLoadScope::~MAssetTransientLoadScope()
{
    current = previous;
    // Newest first: an asset loaded as another's dependency goes after it.
    for (auto it = loaded.rbegin(); it != loaded.rend(); ++it)
        (*it)->unload();
}

void MAssetTransientLoadScope::keep(const MAsset* asset)
{
    std::erase(loaded, asset);
}

void MAsset::internal_SetAssetId(const SString& assetId)
{
    this->assetId = assetId;
    refRecord     = MAssetRefRegistry::acquire(assetId);
}
