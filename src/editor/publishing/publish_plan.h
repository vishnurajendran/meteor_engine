//
// publish_plan.h
//
// Decides which project files a publish packs. Computed on the main thread
// from the asset reference map, shown on the Publish window's Summary page,
// and handed to MGamePublisher as the list of paths to pack.
//
// A project file is packed when it is:
//   Scene       a scene ticked on the Scenes page (the startup scene always)
//   Resources   inside an always-pack folder (Assets page) - scripts may look
//               these up by path at runtime (MAssetManager.find)
//   Type        a type the game finds by name rather than by reference:
//               scripts (import), fonts (registered by family), UI files
//               (linked by relative path), shaders
//   Referenced  used, directly or not, by any of the above (reference map)
//               - except scenes: an unticked scene is never packed, nor
//               anything only it uses, even when a packed file names it (a
//               script that loads it by path). Those are reported instead.
//   Companion   a file with no importer next to a packed model (.bin, .mtl)
// Engine assets (meteor_assets/) are always packed, outside the plan - all
// but what only the editor uses (shipsEngineFile).
// Everything else stays out of the build.
//

#ifndef PUBLISH_PLAN_H
#define PUBLISH_PLAN_H

#include <array>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "core/utils/sstring.h"

class MAssetReferenceMap;
class MEditorAssetManager;

enum class EPackReason : uint8_t
{
    Scene,
    Resources,
    Type,
    Referenced,
    Companion,
    Everything,   // "pack every asset" is on
    Count
};

const char* packReasonName(EPackReason reason);

struct SPublishPlanInput
{
    std::vector<SString> scenes;              // ticked scene paths
    SString              startupScene;
    std::vector<SString> alwaysPackFolders;   // "assets/resources/", ends with '/'
    bool                 packEverything = false;
};

// What the planner needs to know about the project - built from the editor
// (fromEditor) or by hand in tests.
struct SPublishProject
{
    std::vector<SString>                 files;        // every project file, registered or not (no meteor_assets/)
    std::unordered_map<SString, SString> guidByPath;   // registered assets, engine ones included
    std::unordered_map<SString, SString> pathByGuid;
    const MAssetReferenceMap*            references = nullptr;
    std::function<uint64_t(const SString&)> fileSize;  // may be empty

    static SPublishProject fromEditor(const MEditorAssetManager& assets);
};

struct SPlannedFile
{
    SString     path;
    EPackReason reason = EPackReason::Referenced;
    uint64_t    bytes  = 0;
};

struct SMissingReference
{
    SString              assetId;        // GUID nothing is registered under
    std::vector<SString> referencedBy;   // packed paths that use it
};

struct SSkippedScene
{
    SString              scene;          // unticked scene a packed file refers to
    std::vector<SString> referencedBy;   // those packed files
};

struct SPublishPlan
{
    std::vector<SPlannedFile>      included;   // project files to pack, sorted by path
    std::vector<SMissingReference> missing;
    std::vector<SSkippedScene>     skippedScenes;
    std::array<size_t, static_cast<size_t>(EPackReason::Count)> countByReason{};
    uint64_t includedBytes = 0;
    size_t   excludedCount = 0;
    uint64_t excludedBytes = 0;

    [[nodiscard]] bool contains(const SString& path) const { return includedSet.contains(path); }
    [[nodiscard]] std::vector<SString> includedPaths() const;

    std::unordered_set<SString> includedSet;
};

namespace MPublishPlanner
{
    SPublishPlan build(const SPublishProject& project, const SPublishPlanInput& input);

    // Extensions of the types packed whatever references them (see above).
    const std::vector<std::string>& alwaysIncludedExtensions();

    // Folders named "resources" (any case) in the project, plus the configured
    // ones, each ending with '/'. Sorted.
    std::vector<SString> findResourceFolders(const SPublishProject& project,
                                             const std::vector<SString>& configured);

    // Every scene in the project (not meteor_assets/), sorted.
    std::vector<SString> findScenes(const SPublishProject& project);

    [[nodiscard]] bool isInFolder(const SString& path, const SString& folder);

    // Whether an engine file ("meteor_assets/...") goes into a published
    // game. Not: meteor_assets/fonts/ (the editor's own UI fonts - game fonts
    // are in engine_assets/fonts/) and archives (.zip). The publisher and
    // the Publish window both use this, so the window's totals match.
    [[nodiscard]] bool shipsEngineFile(const SString& path);
}

#endif // PUBLISH_PLAN_H
