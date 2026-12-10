//
// Created by ssj5v on 27-09-2024.
//

#include "assetmanager.h"
#include <core/engine/assetmanagement/asset/asset.h>
#include <core/meteor_utils.h>
#include <algorithm>
#include <filesystem>
#include "assetimporter.h"
#include "core/engine/assetmanagement/source/asset_sources.h"
#include "core/engine/assetmanagement/source/directory_asset_source.h"
#include "core/engine/assetmanagement/source/routed_asset_source.h"
#include "core/utils/meteor_paths.h"
#include "core/utils/guid.h"
#include "core/engine/subsystem/subsystem_registry.h"
#include "core/engine/engine_statics.h"
#include "pugixml.hpp"

// ---------------------------------------------------------------------------
// Script API
// ---------------------------------------------------------------------------

namespace
{
    IAssetManagerSubsystem* activeAssetManager()
    {
        return MEngineSubsystemRegistry::getSubsystem<IAssetManagerSubsystem>();
    }

    // Reports a script lookup to the manager without loading the asset.
    TAssetHandle<MAsset> reportScriptLookup(IAssetManagerSubsystem* manager, const SString& reference,
                                            const TAssetHandle<MAsset>& handle)
    {
        if (auto* assetManager = dynamic_cast<MAssetManager*>(manager))
            assetManager->internal_onScriptAssetLookup(reference, handle);
        return handle;
    }
}

void MAssetManager::internal_onScriptAssetLookup(const SString& reference, const TAssetHandle<MAsset>& handle)
{
    onScriptAssetLookup(reference, handle.isNull() ? nullptr : peekAssetById(handle.getAssetId()));
}

// The handles below load nothing; the asset loads when the script first uses
// the handle (see IAssetManagerSubsystem).

TAssetHandle<MAsset> MAssetManager::find(const SString& path)
{
    auto* manager = activeAssetManager();
    if (!manager) return {};
    return reportScriptLookup(manager, path, manager->getAsset<MAsset>(path));
}

TAssetHandle<MAsset> MAssetManager::findById(const SString& assetId)
{
    auto* manager = activeAssetManager();
    if (!manager) return {};
    return reportScriptLookup(manager, SString(ASSET_REF_GUID_PREFIX) + assetId, manager->getAssetById<MAsset>(assetId));
}

TAssetHandle<MAsset> MAssetManager::findByReference(const SString& reference)
{
    auto* manager = activeAssetManager();
    if (!manager) return {};
    return reportScriptLookup(manager, reference, manager->getAssetFromReference<MAsset>(reference));
}

// True if an asset is registered at the path. Does not load it, so an asset
// whose file turns out to be broken still "exists".
bool MAssetManager::exists(const SString& path)
{
    return !find(path).isNull();
}

// ---------------------------------------------------------------------------
// Always-pack folders
// ---------------------------------------------------------------------------

void MAssetManager::setAlwaysPackFolders(std::vector<SString> folders)
{
    for (auto& folder : folders)
    {
        folder = MAssetPath::normalize(folder);
        if (!folder.empty() && folder.str().back() != '/')
            folder += "/";
    }
    alwaysPackFolders = std::move(folders);
}

bool MAssetManager::isInAlwaysPackFolder(const SString& assetPath) const
{
    const std::string& p = assetPath.str();
    for (const auto& folder : alwaysPackFolders)
    {
        const std::string& f = folder.str();
        if (!f.empty() && p.size() > f.size() && p.compare(0, f.size(), f) == 0)
            return true;
    }
    return false;
}

std::vector<SString> MAssetManager::getAssetPaths()
{
    std::vector<SString> paths;
    // assetMap is a protected member of the interface: reachable through an
    // MAssetManager (editor and player both register one), not the interface.
    auto* manager = dynamic_cast<MAssetManager*>(activeAssetManager());
    if (!manager)
        return paths;
    return manager->listAssetPaths();
}

std::vector<SString> MAssetManager::listAssetPaths() const
{
    std::vector<SString> paths;
    paths.reserve(assetMap.size());
    for (const auto& [path, asset] : assetMap)
        if (asset)
            paths.push_back(path);
    return paths;
}

// ---------------------------------------------------------------------------
// Source
// ---------------------------------------------------------------------------

void MAssetManager::setAssetSource(std::shared_ptr<IAssetSource> newSource)
{
    if (newSource)
        MLOG(SString("MAssetManager:: asset source -> ") + newSource->getDebugName());

    std::lock_guard lock(assetSourceMutex);
    assetSource = std::move(newSource);
}

std::shared_ptr<IAssetSource> MAssetManager::getAssetSource() const
{
    std::lock_guard lock(assetSourceMutex);
    return assetSource;
}

std::shared_ptr<IAssetSource> MAssetManager::getActiveAssetSource()
{
    if (auto current = getAssetSource())
        return current;

    // First use before anything set a source.
    setAssetSource(createDefaultSource());
    return getAssetSource();
}

std::shared_ptr<IAssetSource> MAssetManager::createProjectSource(const std::vector<SString>& projectAssetFolders)
{
    if (SMeteorPaths::isEngineProject())
    {
        std::vector<SString> searchPaths = projectAssetFolders;
        searchPaths.push_back(ENGINE_ASSET_SEARCH_PATH);
        return std::make_shared<MDirectoryAssetSource>(PROJECT_PATH(), searchPaths);
    }

    // The project has its own copy of the engine assets (the editor syncs it
    // on open, MEditorProjectManager::syncEngineAssets): read them from
    // there, so their .meta GUIDs belong to the project and travel with it.
    std::error_code ec;
    if (std::filesystem::exists(PROJECT_PATH(ENGINE_ASSET_SEARCH_PATH).str(), ec))
    {
        std::vector<SString> searchPaths = projectAssetFolders;
        searchPaths.push_back(ENGINE_ASSET_SEARCH_PATH);
        return std::make_shared<MDirectoryAssetSource>(PROJECT_PATH(), searchPaths);
    }

    // No project copy (e.g. a project not opened in the editor since this
    // was added): read the engine install, whose .meta files are local to
    // this machine.
    auto project = std::make_shared<MDirectoryAssetSource>(PROJECT_PATH(), projectAssetFolders);
    auto engine  = std::make_shared<MDirectoryAssetSource>(ENGINE_PATH(),
                                                          std::vector<SString>{ ENGINE_ASSET_SEARCH_PATH });

    auto routed = std::make_shared<MRoutedAssetSource>(project);
    routed->addRoute(ENGINE_ASSET_ROUTE, engine);
    return routed;
}

std::shared_ptr<IAssetSource> MAssetManager::createDefaultSource()
{
    return createProjectSource(DEFAULT_PROJECT_ASSET_FOLDERS);
}

IAssetSource& MAssetManager::source()
{
    return *getActiveAssetSource();
}

// ---------------------------------------------------------------------------
// Refresh / cleanup
// ---------------------------------------------------------------------------

void MAssetManager::refresh() {
    cleanup();
    defferedLoadableAssetList.clear(); // redundant but better to have.
    MLOG(STR("AssetManager:: Starting Refresh from ") + source().getDebugName());

    // Progress: loading files is the first 80%, deferred loads the rest.
    // Files are only counted when someone is listening.
    int fileCount = 0;
    if (refreshProgress)
    {
        refreshProgress(0.0f);
        source().enumerate([&](const SAssetSourceEntry& entry)
        {
            if (!entry.isDirectory && !MAssetPath::isIgnored(entry.path))
                ++fileCount;
        });
    }

    int assetCount = 0;
    int filesDone  = 0;
    source().enumerate([&](const SAssetSourceEntry& entry)
    {
        if (entry.isDirectory || MAssetPath::isIgnored(entry.path))
            return;
        if (loadAsset(entry.path))
            ++assetCount;
        if (refreshProgress && fileCount > 0)
            refreshProgress(0.8f * static_cast<float>(++filesDone) / static_cast<float>(fileCount));
    });

    MLOG(STR("AssetManager:: Loading Deferred Assets"));
    const size_t deferredCount = defferedLoadableAssetList.size();
    size_t       deferredDone  = 0;
    for (auto asset: defferedLoadableAssetList) {

        if(asset)
            asset->deferredAssetLoad(false);
        if (refreshProgress)
            refreshProgress(0.8f + 0.2f * static_cast<float>(++deferredDone) / static_cast<float>(deferredCount));
    }
    if (refreshProgress)
        refreshProgress(1.0f);
    MLOG(SString::format("AssetManager:: Refresh Completed ({0} assets)", SString::fromInt(assetCount)));
}

void MAssetManager::cleanup() {

    MLOG("MAssetManager:: Cleanup started");
    for(auto [key, asset] : assetMap) {
        if(asset != nullptr)
            delete asset;
    }

    assetMap.clear();
    assetMapByAssetId.clear();
    // Clear the deferred list so stale pointers from deleted assets are not
    // called on the next refresh(). Failing to clear this causes defferedAssetLoad()
    // to be called through dangling pointers, corrupting the heap.
    defferedLoadableAssetList.clear();
    MLOG("MAssetManager:: Cleanup completed");
}

// ---------------------------------------------------------------------------
// Loading
// ---------------------------------------------------------------------------

bool MAssetManager::loadAsset(SString path) {
    path = MAssetPath::normalize(path);
    // Lower-cased so "Model.FBX" / "mesh.OBJ" match importers' lowercase lists.
    const SString extension = FileIO::getFileExtension(path).toLower();
    if (!hasMetaData(path))
        createMetaFile(path);

    pugi::xml_document metaDataDoc;
    loadMetaData(path, metaDataDoc);

    for(const auto importer : *MAssetImporter::getImporters()) {

        if(!importer)
            continue;

        if(!importer->canImport(extension))
            continue;

        auto* asset = importer->importAsset(path, metaDataDoc);
        if (asset == nullptr)
            continue;

        if (asset->hasDeferredLoad())
            addToDeferredLoadableAssetList(asset);  // MAsset* - virtual dispatch is correct, no cast

        assetMap[path] = asset;
        const auto tag = metaDataDoc.child(ASSET_FILE_TAG.c_str());
        const auto attrib = tag.attribute(ASSET_ID_ATTRIB.c_str());
        if (tag && attrib)
        {
            asset->internal_SetAssetId(attrib.value());
            assetMapByAssetId[attrib.value()] = asset;
        }

        onAssetLoaded().broadcast(asset);
        return true;
    }
    MWARN(STR("No compatible importer found for " + path.str()));
    return false;
}

void MAssetManager::addToDeferredLoadableAssetList(MAsset* asset)
{
    defferedLoadableAssetList.push_back(asset);
}

bool MAssetManager::unregisterAsset(const SString& path)
{
    auto it = assetMap.find(path);
    if (it == assetMap.end())
        return false;

    MAsset* asset = it->second;
    assetMap.erase(it);

    if (asset)
    {
        const SString id = asset->getAssetId();
        if (!id.empty())
            assetMapByAssetId.erase(id);

        // The old delete paths left the pointer in this list, so a later
        // deferred pass or dependency rebuild would call into freed memory.
        std::erase(defferedLoadableAssetList, asset);
        delete asset;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Reload with dependents
// ---------------------------------------------------------------------------

bool MAssetManager::reloadAsset(MAsset* asset)
{
    if (!asset)
        return false;

    const bool ok = asset->requestReload();

    std::vector<MAsset*> dependents;
    collectReloadDependents(asset, dependents);
    for (auto* dependent : dependents)
    {
        MLOG(STR("AssetManager:: Rebuilding dependent ") + dependent->getPath());
        dependent->deferredAssetLoad(true);
    }

    onAssetReloaded().broadcast(asset);
    return ok;
}

void MAssetManager::collectReloadDependents(MAsset* asset, std::vector<MAsset*>& out)
{
    const SString& reloadedPath = asset->getPath();
    for (auto* dependent : defferedLoadableAssetList)
        if (dependent && dependent != asset && dependent->dependsOn(reloadedPath))
            out.push_back(dependent);
}

// ---------------------------------------------------------------------------
// Eviction
// ---------------------------------------------------------------------------

void MAssetManager::tick(const float deltaTime)
{
    MAssetRefRegistry::advanceClock();

    const auto* settings = MEngineStatics::getEngineSettings();
    if (!settings || !settings->assetEvictionEnabled.get())
        return;

    evictionTimer += deltaTime;
    if (evictionTimer < std::max(1.0f, settings->assetEvictionInterval.get()))
        return;
    evictionTimer = 0.0f;

    const int budgetMB = std::max(0, settings->assetMemoryBudgetMB.get());
    evictUnusedAssets(std::max(0.0f, settings->assetEvictionIdleTime.get()),
                      static_cast<size_t>(budgetMB) * 1024u * 1024u);
}

size_t MAssetManager::getLoadedAssetMemory() const
{
    size_t total = 0;
    for (const auto& [path, asset] : assetMap)
        if (asset && asset->isLazy() && asset->isLoaded())
            total += asset->getMemoryFootprint();
    return total;
}

size_t MAssetManager::evictUnusedAssets(const float minIdleSeconds, const size_t budgetBytes)
{
    const int64_t now     = MAssetRefRegistry::now();
    const int64_t minIdle = static_cast<int64_t>(minIdleSeconds * 1000.0f);

    struct SCandidate { MAsset* asset; int64_t lastUsed; size_t bytes; };
    std::vector<SCandidate> candidates;
    size_t loadedBytes = 0;

    for (const auto& [path, asset] : assetMap)
    {
        // Only lazy assets can come back on their own; eager ones would stay empty.
        if (!asset || !asset->isLazy() || !asset->isLoaded())
            continue;
        const size_t bytes = asset->getMemoryFootprint();
        loadedBytes += bytes;

        const SAssetRefRecord* record = asset->internal_getRefRecord();
        if (!record || record->holders.load(std::memory_order_acquire) > 0)
            continue;   // held by a handle or an asset reference
        const int64_t lastUsed = record->lastUsedMs.load(std::memory_order_relaxed);
        if (now - lastUsed < minIdle)
            continue;   // used recently
        candidates.push_back({ asset, lastUsed, bytes });
    }

    if (budgetBytes > 0 && loadedBytes <= budgetBytes)
        return 0;

    // Coldest first, so a budget keeps the most recently used.
    std::sort(candidates.begin(), candidates.end(),
              [](const SCandidate& a, const SCandidate& b) { return a.lastUsed < b.lastUsed; });

    size_t evicted = 0, freedBytes = 0;
    for (const auto& candidate : candidates)
    {
        if (budgetBytes > 0 && loadedBytes - freedBytes <= budgetBytes)
            break;
        candidate.asset->unload();
        freedBytes += candidate.bytes;
        ++evicted;
        MVERBOSE(STR("AssetManager:: evicted ") + candidate.asset->getPath());
    }

    if (evicted > 0)
        MLOG(SString::format("AssetManager:: evicted {0} unused assets ({1} MB), {2} MB still loaded",
                             SString::fromInt(static_cast<int>(evicted)),
                             SString::fromInt(static_cast<int>(freedBytes / (1024 * 1024))),
                             SString::fromInt(static_cast<int>((loadedBytes - freedBytes) / (1024 * 1024)))));
    return evicted;
}

TMulticastDelegate<MAsset*>& MAssetManager::onAssetLoaded()
{
    static TMulticastDelegate<MAsset*> event;
    return event;
}

TMulticastDelegate<MAsset*>& MAssetManager::onAssetReloaded()
{
    static TMulticastDelegate<MAsset*> event;
    return event;
}

MAsset* MAssetManager::reimportAsset(const SString& rawPath)
{
    const SString path = MAssetPath::normalize(rawPath);
    unregisterAsset(path);

    const size_t deferredBefore = defferedLoadableAssetList.size();
    if (!loadAsset(path))
        return nullptr;

    for (size_t i = deferredBefore; i < defferedLoadableAssetList.size(); ++i)
        if (defferedLoadableAssetList[i])
            defferedLoadableAssetList[i]->deferredAssetLoad(false);

    auto it = assetMap.find(path);
    return it != assetMap.end() ? it->second : nullptr;
}

// ---------------------------------------------------------------------------
// Meta data
// ---------------------------------------------------------------------------

void MAssetManager::createMetaFile(const SString& filePath)
{
    auto* writable = source().asWritable();
    if (!writable)
        return;   // packages carry their meta in the TOC

    pugi::xml_document metaDoc;
    metaDoc.append_child(ASSET_FILE_TAG.c_str()).append_attribute(ASSET_ID_ATTRIB.c_str()).set_value(SGuid::newGUID().c_str());
    writable->writeMeta(filePath, metaDoc);
}

bool MAssetManager::loadMetaData(const SString& path, pugi::xml_document& metaData)
{
    return source().readMeta(path, metaData);
}

bool MAssetManager::hasMetaData(const SString& path)
{
    return source().hasMeta(path);
}
