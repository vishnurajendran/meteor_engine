//
// entity_clipboard.cpp
//

#include "entity_clipboard.h"

#include <algorithm>

#include "entity_duplicator.h"
#include "core/engine/entities/spatial/spatial.h"
#include "core/engine/scene/scene.h"
#include "core/engine/scene/scenemanager.h"
#include "core/utils/logger.h"
#include "editor/app/editorapplication.h"

// ---- Helpers ----------------------------------------------------------------------------

MScene* MEntityClipboard::activeScene()
{
    auto* sceneManager = MEngineSubsystemRegistry::getSubsystem<MSceneManager>();
    return sceneManager ? sceneManager->getActiveScene() : nullptr;
}

bool MEntityClipboard::isSelfOrDescendant(MSpatialEntity* entity, const MSpatialEntity* ancestor)
{
    for (auto e = entity; e; e = e->getParent())
        if (e == ancestor) return true;
    return false;
}

int MEntityClipboard::indexOf(const std::vector<MSpatialEntity*>& list, const MSpatialEntity* entity)
{
    const auto it = std::ranges::find(list, entity);
    return it == list.end() ? -1 : static_cast<int>(std::distance(list.begin(), it));
}

MSpatialEntity* MEntityClipboard::selectedEntity()
{
    return dynamic_cast<MSpatialEntity*>(MEditorApplication::SelectedObject);
}

// ---- Paste ----------------------------------------------------------------------------

MSpatialEntity* MEntityClipboard::paste(const SString& text, MSpatialEntity* anchor, bool asChild,
                                        MSpatialEntity* cutSource)
{
    if (!MEntityDuplicator::isEntityText(text))
        return nullptr;

    // Pasting a cut entity into itself would delete the paste along with
    // the source - put it next to the source instead.
    if (cutSource && anchor && isSelfOrDescendant(anchor, cutSource) && (asChild || anchor != cutSource))
    {
        anchor  = cutSource;
        asChild = false;
    }

    MSpatialEntity* parent = nullptr;
    int             index  = -1;
    if (anchor && asChild)
    {
        parent = anchor;
    }
    else if (anchor)
    {
        parent = anchor->getParent();
        if (parent)
            index = indexOf(parent->getChildren(), anchor) + 1;
        else if (MScene* scene = activeScene())
            index = indexOf(scene->getRootEntities(), anchor) + 1;
        if (index == 0) index = -1;   // anchor not found: append
    }

    const auto created = MEntityDuplicator::instantiateFromText(text, parent, index);
    if (created.empty())
        return nullptr;

    // Keep the copied name unless a sibling already has it (the cut source
    // doesn't count - it's about to go).
    for (auto* e : created)
        MEntityDuplicator::makeNameUnique(e, true, cutSource);

    if (cutSource)
    {
        // Deselect before deleting, or the inspector keeps a freed pointer.
        if (auto* selected = selectedEntity(); selected && isSelfOrDescendant(selected, cutSource))
            MEditorApplication::SelectedObject = nullptr;
        MLOG(SString("Cut:: moved ") + cutSource->getName());
        cutSource->destroy();
    }

    MEditorApplication::SelectedObject = created.front();
    return created.front();
}
