//
// asset_reference_map.h
//
// Which asset uses which, for the whole project, without loading any asset.
//
//   uses    GUID -> GUIDs it references      (stored)
//   usedBy  GUID -> GUIDs that reference it  (rebuilt in memory from uses)
//
// -- How references are found ---------------------------------------------------
// Each asset's file and its .meta are scanned as text for
//   - "guid:<id>"      the form scenes, materials, cubemaps, ... save,
//   - a bare GUID      "3d4c5ab2-7f32-..." (MAssetManager.findById in a
//                      script), but only one a registered asset has - scenes
//                      are full of entity GUIDs in the same format - and
//   - asset paths      "assets/sfx/boom.wav" - hand-written files, older files,
//                      and script lookups like MAssetManager.find("...").
// Binary files (images, audio, models, fonts) are skipped: they hold no
// engine references. A GUID with no registered asset is kept, so a broken
// reference shows up as a missing asset rather than disappearing.
//
// -- Storage ---------------------------------------------------------------------
// <project>/.engine_data/references.map, one line per asset:
//   <guid> \t <stamp> \t <path> \t <guid>,<guid>,...
// The stamp is the file's and its meta's modification time and size. sync()
// only rescans assets whose stamp changed, so after the first full scan a
// refresh costs one stat per asset. It's derived data: deleting the file just
// means one full rescan.
//
// -- Known gap -------------------------------------------------------------------
// A path reference to an asset that didn't exist when the referring file was
// scanned is not picked up until that file changes or the map is rebuilt.
//
// Main thread only, like the asset manager.
//

#ifndef ASSET_REFERENCE_MAP_H
#define ASSET_REFERENCE_MAP_H

#include <cstdint>
#include <functional>
#include <string_view>
#include <unordered_set>
#include <map>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/utils/sstring.h"

class IAssetSource;
class MAsset;

class MAssetReferenceMap
{
public:
    static constexpr const char* FILE_NAME = ".engine_data/references.map";

    // Brings the map in line with the registered assets: loads the saved map
    // on first call, rescans every asset whose file changed, drops assets that
    // are gone. `assetsByPath` is the asset manager's path -> asset map.
    void sync(const IAssetSource& source, const std::map<SString, MAsset*>& assetsByPath);

    // The same from (path, GUID) pairs - what the map actually needs.
    using SPathAndId = std::pair<SString, SString>;
    void sync(const IAssetSource& source, const std::vector<SPathAndId>& assets);

    // Forgets everything (memory and the saved file's contents) and rescans
    // every asset on the next sync().
    void clear();

    // Rescans one asset (added, changed, saved).
    void updateAsset(const IAssetSource& source, const SString& assetId, const SString& path);

    // The asset is gone. Assets that still reference it keep the reference,
    // which then points at a missing asset.
    void removeAsset(const SString& assetId);

    // -- Queries -------------------------------------------------------------------
    // GUIDs this asset references / that reference it. Empty if none or unknown.
    [[nodiscard]] const std::vector<SString>& getUses(const SString& assetId) const;
    [[nodiscard]] const std::vector<SString>& getUsedBy(const SString& assetId) const;

    // Every GUID reachable from `roots` through uses, roots included, each once.
    // What a scene needs loaded, or what a package must contain.
    [[nodiscard]] std::vector<SString> collectUsesRecursive(const std::vector<SString>& roots) const;

    [[nodiscard]] bool   isIndexed(const SString& assetId) const { return entries.contains(assetId); }
    [[nodiscard]] size_t getIndexedCount() const { return entries.size(); }
    [[nodiscard]] bool   isReady() const { return loaded; }

    // Changes whenever any reference changes - views compare it to know when
    // to rebuild.
    [[nodiscard]] uint64_t getGeneration() const { return generation; }

    // Writes the map if it changed since the last save. Returns false on a
    // write error.
    bool saveIfDirty();

    // -- Scanning (exposed for tests and tools) --------------------------------------
    // Every reference in `text`: "guid:<id>" tokens as their GUID, tokens
    // that `resolvePath` maps to a GUID (it gets a normalised asset path and
    // returns "" for anything that isn't an asset), and bare GUIDs that
    // `isKnownGuid` accepts. Sorted, no duplicates.
    static std::vector<SString> scanText(const char* text, size_t size,
                                         const std::function<SString(const SString&)>& resolvePath,
                                         const std::function<bool(const SString&)>&    isKnownGuid = {});

    // 8-4-4-4-N hex groups, N >= 12 (the engine's GUIDs can be longer than 12).
    static bool looksLikeGuid(std::string_view token);

private:
    struct SEntry
    {
        SString              path;
        uint64_t             stamp = 0;   // 0 = unknown, always rescan
        std::vector<SString> uses;
    };

    void    load();
    void    setUses(const SString& assetId, std::vector<SString> uses);
    void    rebuildUsedBy();
    void    rescan(const IAssetSource& source, const SString& assetId, const SString& path);
    SString resolvePath(const SString& path) const;

    static uint64_t computeStamp(const IAssetSource& source, const SString& path);
    static bool     isBinaryAssetPath(const SString& path);
    static SString  filePath();

    std::unordered_map<SString, SEntry>               entries;    // keyed by GUID: the uses map
    std::unordered_map<SString, std::vector<SString>> usedBy;     // reverse of entries' uses
    std::unordered_map<SString, SString>              guidByPath; // registered assets, for path tokens
    std::unordered_set<SString>                       registeredIds; // their GUIDs, for bare GUID tokens
    SString  mapFile;          // file the entries belong to; a project switch reloads
    uint64_t generation = 0;
    bool    loaded = false;
    bool    dirty  = false;
};

#endif // ASSET_REFERENCE_MAP_H
