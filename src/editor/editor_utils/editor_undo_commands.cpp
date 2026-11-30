//
// editor_undo_commands.cpp
//

#include "editor_undo_commands.h"

#include "diff_patch.h"
#include "entity_clipboard.h"
#include "entity_duplicator.h"
// spatial.h before anything that pulls in scene.h (MObjectPtr<MSpatialEntity>
// needs the complete type).
#include "core/engine/entities/spatial/spatial.h"
#include "core/utils/logger.h"
#include "editor/app/editorapplication.h"

// ---- SEntityEditCommand -----------------------------------------------------------

SEntityEditCommand::SEntityEditCommand(SString guid, SString description, SString undoPatch, SString redoPatch,
                                       SEntityPlacement before, SEntityPlacement after)
    : guid(std::move(guid)), description(std::move(description)), undoPatch(std::move(undoPatch)),
      redoPatch(std::move(redoPatch)), before(std::move(before)), after(std::move(after))
{
}

bool SEntityEditCommand::applyStep(const SString& patch, const SEntityPlacement& placement) const
{
    MSpatialEntity* entity = SEntitySnapshot::findEntity(guid);
    if (!entity)
        return false;

    SString state;
    if (!SDiffPatch::patch(SEntitySnapshot::capture(entity), patch, state))
        return false;

    // Placement first: moving keeps the relative transform, which the state then sets.
    if (before != after && !SEntitySnapshot::moveTo(entity, placement))
        return false;

    return SEntitySnapshot::apply(entity, state);
}

// ---- SEntityLifecycle ----------------------------------------------------------------

MSpatialEntity* SEntityLifecycle::capture()
{
    MSpatialEntity* entity = SEntitySnapshot::findEntity(rootGuid);
    if (!entity)
        return nullptr;

    SString text = MEntityDuplicator::serialiseToText(entity);
    if (text.empty())
        return nullptr;

    xml       = std::move(text);
    placement = SEntitySnapshot::placementOf(entity);

    std::vector<MSpatialEntity*> subtree;
    SEntitySnapshot::collectSubtree(entity, subtree);
    guids.clear();
    for (auto* e : subtree)
        guids.push_back(e->getGUID());
    return entity;
}

bool SEntityLifecycle::remove()
{
    MSpatialEntity* entity = capture();
    if (!entity)
        return false;

    // The whole subtree goes - don't leave the inspector holding a freed pointer.
    if (auto* selected = dynamic_cast<MSpatialEntity*>(MEditorApplication::SelectedObject);
        selected && MEntityClipboard::isSelfOrDescendant(selected, entity))
        MEditorApplication::SelectedObject = nullptr;

    entity->destroy();
    return true;
}

bool SEntityLifecycle::restore()
{
    if (xml.empty())
        return false;

    MSpatialEntity* parent = nullptr;
    int             index  = placement.index;
    if (!placement.parentGuid.empty())
    {
        parent = SEntitySnapshot::findEntity(placement.parentGuid);
        if (!parent)
        {
            MWARN("Undo:: parent no longer exists, restoring at the end of the scene root");
            index = -1;
        }
    }

    const auto created = MEntityDuplicator::instantiateFromText(xml, parent, index);
    if (created.empty())
        return false;

    // Same GUIDs as before, so older history steps still find these entities.
    std::vector<MSpatialEntity*> subtree;
    SEntitySnapshot::collectSubtree(created.front(), subtree);
    if (subtree.size() == guids.size())
    {
        for (size_t i = 0; i < subtree.size(); ++i)
            subtree[i]->internal_setGUID(guids[i]);
    }
    else
    {
        MWARN("Undo:: restored entity has a different structure; older steps on it may not apply");
        rootGuid = created.front()->getGUID();
    }

    MEditorApplication::SelectedObject = created.front();
    return true;
}

// ---- SEditorCommandGroup -------------------------------------------------------------------

void SEditorCommandGroup::add(std::unique_ptr<IEditorCommand> command)
{
    if (command)
        commands.push_back(std::move(command));
}

bool SEditorCommandGroup::undo()
{
    bool applied = false;
    for (auto it = commands.rbegin(); it != commands.rend(); ++it)
        applied |= (*it)->undo();
    return applied;
}

bool SEditorCommandGroup::redo()
{
    bool applied = false;
    for (auto& command : commands)
        applied |= command->redo();
    return applied;
}
