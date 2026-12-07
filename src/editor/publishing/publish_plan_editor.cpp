//
// publish_plan_editor.cpp
//
// SPublishProject from the editor's asset manager.
//

#include "publish_plan.h"

#include "core/engine/assetmanagement/asset/asset.h"
#include "core/engine/assetmanagement/source/asset_source.h"
#include "editor/editorassetmanager/editorassetmanager.h"

SPublishProject SPublishProject::fromEditor(const MEditorAssetManager& assets)
{
    SPublishProject project;
    project.references = &assets.getReferenceMap();

    for (const auto& path : assets.listAssetPaths())
    {
        if (const MAsset* asset = assets.peekAsset(path); asset && !asset->getAssetId().empty())
        {
            project.guidByPath[path]                 = asset->getAssetId();
            project.pathByGuid[asset->getAssetId()]  = path;
        }
    }

    const auto source = assets.getAssetSource();
    if (source)
    {
        // Every file, including those no importer takes (model companions).
        source->enumerate([&](const SAssetSourceEntry& entry)
        {
            if (!entry.isDirectory && !MAssetPath::isIgnored(entry.path)
                && entry.path.str().rfind("meteor_assets/", 0) != 0)
                project.files.push_back(MAssetPath::normalize(entry.path));
        });
        // No fileSize: the Publish window doesn't show sizes, so skip the stats.
    }
    return project;
}
