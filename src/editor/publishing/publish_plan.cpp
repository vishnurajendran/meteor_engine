//
// publish_plan.cpp
//
// The planner itself: pure, no editor state (see publish_plan_editor.cpp for
// SPublishProject::fromEditor), so it can be tested on its own.
//

#include "publish_plan.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <string>

#include "editor/editorassetmanager/references/asset_reference_map.h"

namespace
{
    constexpr const char* ENGINE_PREFIX = "meteor_assets/";

    std::string lower(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    }

    std::string extensionOf(const SString& path)
    {
        const std::string& s   = path.str();
        const size_t       dot = s.find_last_of('.');
        const size_t       sep = s.find_last_of('/');
        if (dot == std::string::npos || (sep != std::string::npos && dot < sep))
            return {};
        return lower(s.substr(dot + 1));
    }

    std::string directoryOf(const SString& path)
    {
        const std::string& s   = path.str();
        const size_t       sep = s.find_last_of('/');
        return sep == std::string::npos ? std::string() : s.substr(0, sep + 1);
    }

    bool isEngine(const SString& path) { return path.str().rfind(ENGINE_PREFIX, 0) == 0; }

    bool isModel(const std::string& ext)
    {
        return ext == "gltf" || ext == "glb" || ext == "obj" || ext == "fbx";
    }
}

const char* packReasonName(const EPackReason reason)
{
    switch (reason)
    {
        case EPackReason::Scene:      return "Scene";
        case EPackReason::Resources:  return "Resources";
        case EPackReason::Type:       return "Always (type)";
        case EPackReason::Referenced: return "Referenced";
        case EPackReason::Companion:  return "Model file";
        case EPackReason::Everything: return "Everything";
        default:                      return "?";
    }
}

std::vector<SString> SPublishPlan::includedPaths() const
{
    std::vector<SString> paths;
    paths.reserve(included.size());
    for (const auto& file : included)
        paths.push_back(file.path);
    return paths;
}

bool MPublishPlanner::isInFolder(const SString& path, const SString& folder)
{
    const std::string& p = path.str();
    const std::string& f = folder.str();
    return !f.empty() && p.size() > f.size() && p.compare(0, f.size(), f) == 0;
}

bool MPublishPlanner::shipsEngineFile(const SString& path)
{
    if (path.str().rfind("meteor_assets/fonts/", 0) == 0)
        return false;   // editor UI fonts
    return extensionOf(path) != "zip";
}

const std::vector<std::string>& MPublishPlanner::alwaysIncludedExtensions()
{
    static const std::vector<std::string> extensions = {
        "lua",                   // import() finds scripts by class name
        "ttf", "otf",            // the UI registers every font by family name
        "rml", "rcss", "muia",   // UI documents link each other by relative path
        "mesl",                  // shaders: small, and may be picked by name
    };
    return extensions;
}

SPublishPlan MPublishPlanner::build(const SPublishProject& project, const SPublishPlanInput& input)
{
    SPublishPlan plan;
    const auto sizeOf = [&](const SString& path) -> uint64_t
    {
        return project.fileSize ? project.fileSize(path) : 0;
    };
    const auto add = [&](const SString& path, const EPackReason reason)
    {
        if (!plan.includedSet.insert(path).second)
            return;
        const uint64_t bytes = sizeOf(path);
        plan.included.push_back({ path, reason, bytes });
        plan.includedBytes += bytes;
        ++plan.countByReason[static_cast<size_t>(reason)];
    };

    if (input.packEverything)
    {
        for (const auto& path : project.files)
            add(path, EPackReason::Everything);
    }
    else
    {
        // -- Roots and why each one is in ------------------------------------------
        std::unordered_map<SString, EPackReason> rootReason;   // GUID -> reason
        std::vector<SString> roots;
        const auto addRoot = [&](const SString& path, const EPackReason reason)
        {
            const auto it = project.guidByPath.find(path);
            if (it == project.guidByPath.end())
                return;
            if (rootReason.try_emplace(it->second, reason).second)
                roots.push_back(it->second);
        };

        if (!input.startupScene.empty())
            addRoot(input.startupScene, EPackReason::Scene);
        for (const auto& scene : input.scenes)
            addRoot(scene, EPackReason::Scene);

        const auto& typeExtensions = alwaysIncludedExtensions();
        for (const auto& path : project.files)
        {
            const bool inResources = std::any_of(input.alwaysPackFolders.begin(), input.alwaysPackFolders.end(),
                                                 [&](const SString& folder) { return isInFolder(path, folder); });
            if (inResources)
                addRoot(path, EPackReason::Resources);
            else if (std::find(typeExtensions.begin(), typeExtensions.end(), extensionOf(path)) != typeExtensions.end())
                addRoot(path, EPackReason::Type);
        }

        // -- Everything they use, transitively ---------------------------------------
        // Breadth-first through the reference map, stopping at scenes that
        // aren't ticked: a script naming a scene it loads must not drag that
        // scene, and everything in it, into the build.
        std::unordered_set<SString> tickedScenes(input.scenes.begin(), input.scenes.end());
        if (!input.startupScene.empty())
            tickedScenes.insert(input.startupScene);

        std::vector<SString>        closure;
        std::unordered_set<SString> visited;
        std::map<SString, std::set<SString>> skipped;   // scene -> referrers
        std::vector<SString> open(roots.begin(), roots.end());
        for (size_t next = 0; next < open.size(); ++next)
        {
            const SString assetId = open[next];
            if (!visited.insert(assetId).second)
                continue;
            closure.push_back(assetId);
            if (!project.references)
                continue;

            const auto referrer = project.pathByGuid.find(assetId);
            for (const auto& used : project.references->getUses(assetId))
            {
                if (visited.contains(used))
                    continue;
                const auto usedPath = project.pathByGuid.find(used);
                if (usedPath != project.pathByGuid.end() && extensionOf(usedPath->second) == "scml"
                    && !tickedScenes.contains(usedPath->second))
                {
                    if (referrer != project.pathByGuid.end())
                        skipped[usedPath->second].insert(referrer->second);
                    continue;
                }
                open.push_back(used);
            }
        }
        for (auto& [scene, referrers] : skipped)
            plan.skippedScenes.push_back({ scene, std::vector<SString>(referrers.begin(), referrers.end()) });

        std::unordered_set<SString> inClosure(closure.begin(), closure.end());
        for (const auto& assetId : closure)
        {
            const auto pathIt = project.pathByGuid.find(assetId);
            if (pathIt == project.pathByGuid.end())
            {
                // Referenced but nothing is registered under that GUID.
                SMissingReference missing;
                missing.assetId = assetId;
                if (project.references)
                    for (const auto& user : project.references->getUsedBy(assetId))
                        if (inClosure.contains(user))
                            if (const auto userPath = project.pathByGuid.find(user); userPath != project.pathByGuid.end())
                                missing.referencedBy.push_back(userPath->second);
                plan.missing.push_back(std::move(missing));
                continue;
            }
            if (isEngine(pathIt->second))
                continue;   // engine assets are packed in full anyway

            const auto reasonIt = rootReason.find(assetId);
            add(pathIt->second, reasonIt != rootReason.end() ? reasonIt->second : EPackReason::Referenced);
        }

        // -- Model companions: files with no importer next to a packed model ---------
        std::set<std::string> modelFolders;
        for (const auto& file : plan.included)
            if (isModel(extensionOf(file.path)))
                modelFolders.insert(directoryOf(file.path));
        for (const auto& path : project.files)
            if (!project.guidByPath.contains(path) && modelFolders.contains(directoryOf(path)))
                add(path, EPackReason::Companion);
    }

    std::sort(plan.included.begin(), plan.included.end(),
              [](const SPlannedFile& a, const SPlannedFile& b) { return a.path < b.path; });
    std::sort(plan.missing.begin(), plan.missing.end(),
              [](const SMissingReference& a, const SMissingReference& b) { return a.assetId < b.assetId; });

    for (const auto& path : project.files)
    {
        if (plan.includedSet.contains(path))
            continue;
        ++plan.excludedCount;
        plan.excludedBytes += sizeOf(path);
    }
    return plan;
}

std::vector<SString> MPublishPlanner::findResourceFolders(const SPublishProject& project,
                                                          const std::vector<SString>& configured)
{
    std::set<SString> folders(configured.begin(), configured.end());
    for (const auto& path : project.files)
    {
        // Every "resources" component on the way: a/resources/b/resources/x.png
        // gives a/resources/ and a/resources/b/resources/.
        const std::string& s = path.str();
        size_t start = 0;
        for (size_t sep = s.find('/'); sep != std::string::npos; start = sep + 1, sep = s.find('/', start))
            if (lower(s.substr(start, sep - start)) == "resources")
                folders.insert(SString(s.substr(0, sep + 1)));
    }
    return { folders.begin(), folders.end() };
}

std::vector<SString> MPublishPlanner::findScenes(const SPublishProject& project)
{
    std::vector<SString> scenes;
    for (const auto& [path, guid] : project.guidByPath)
        if (!isEngine(path) && extensionOf(path) == "scml")
            scenes.push_back(path);
    std::sort(scenes.begin(), scenes.end());
    return scenes;
}
