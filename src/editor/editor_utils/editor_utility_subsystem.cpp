//
// editor_utility_subsystem.cpp
//

#include "editor_utility_subsystem.h"

#include "diff_patch.h"
#include "entity_clipboard.h"
#include "entity_duplicator.h"
// spatial.h before anything that pulls in scene.h (MObjectPtr<MSpatialEntity>
// needs the complete type).
#include "core/engine/entities/spatial/spatial.h"
#include "core/engine/scene/scene.h"
#include "core/application/application.h"
#include "core/utils/logger.h"
#include "editor/app/editorapplication.h"

// ---- Lifetime ----------------------------------------------------------------------

MEditorUtilitySubsystem::MEditorUtilitySubsystem() = default;

MEditorUtilitySubsystem::~MEditorUtilitySubsystem()
{
    cleanup();
}

void MEditorUtilitySubsystem::init()
{
    MLOG("MEditorUtilitySubsystem:: Initialised");
}

void MEditorUtilitySubsystem::cleanup()
{
    clearHistory();
    clearClipboard();
}

// ---- Recording ---------------------------------------------------------------------------

bool MEditorUtilitySubsystem::isSimulating()
{
    const MApplication* app = MApplication::getAppInstance();
    return app && (app->isSimulating() || app->isPaused());
}

bool MEditorUtilitySubsystem::isRecording() const
{
    return !applyingHistory && !isSimulating();
}

void MEditorUtilitySubsystem::trimHistory(History& history)
{
    while (history.size() > MAX_HISTORY)
        history.pop_front();
}

void MEditorUtilitySubsystem::pushCommand(std::unique_ptr<IEditorCommand> command)
{
    if (!command)
        return;
    if (groupDepth > 0 && openGroup)
    {
        openGroup->add(std::move(command));
        return;
    }
    undoHistory.push_back(std::move(command));
    trimHistory(undoHistory);
    redoHistory.clear();   // a new change makes the redo list obsolete
}

bool MEditorUtilitySubsystem::beginEdit(const void* owner, MSpatialEntity* entity, const SString& description)
{
    if (!owner || !entity || !isRecording() || pendingEdits.contains(owner))
        return false;

    // One open edit per entity: two owners editing it at once would record
    // the same change twice.
    const SString guid = entity->getGUID();
    for (const auto& [otherOwner, other] : pendingEdits)
        if (other.guid == guid)
            return false;

    pendingEdits.emplace(owner, SPendingEdit{ guid, description, SEntitySnapshot::capture(entity),
                                              SEntitySnapshot::placementOf(entity) });
    return true;
}

bool MEditorUtilitySubsystem::endEdit(const void* owner)
{
    const auto it = pendingEdits.find(owner);
    if (it == pendingEdits.end())
        return false;
    SPendingEdit edit = std::move(it->second);
    pendingEdits.erase(it);

    MSpatialEntity* entity = SEntitySnapshot::findEntity(edit.guid);   // deleted meanwhile: nothing to record
    if (!entity || !isRecording())
        return false;

    const SString          state     = SEntitySnapshot::capture(entity);
    const SEntityPlacement placement = SEntitySnapshot::placementOf(entity);
    if (state == edit.state && placement == edit.placement)
        return false;   // no change

    pushCommand(std::make_unique<SEntityEditCommand>(edit.guid, edit.description,
                                                     SDiffPatch::diff(state, edit.state),    // undo: after -> before
                                                     SDiffPatch::diff(edit.state, state),    // redo: before -> after
                                                     edit.placement, placement));
    return true;
}

void MEditorUtilitySubsystem::cancelEdit(const void* owner)
{
    pendingEdits.erase(owner);
}

bool MEditorUtilitySubsystem::recordAdded(MSpatialEntity* entity, const SString& description)
{
    if (!entity || !isRecording())
        return false;

    // The open group's scan for new entities must not record it again.
    if (groupDepth > 0)
    {
        std::vector<MSpatialEntity*> subtree;
        SEntitySnapshot::collectSubtree(entity, subtree);
        groupKnownEntities.insert(subtree.begin(), subtree.end());
    }

    pushCommand(std::make_unique<SEntityAddCommand>(entity->getGUID(), description));
    return true;
}

bool MEditorUtilitySubsystem::recordRemoved(MSpatialEntity* entity, const SString& description)
{
    if (!entity || !isRecording())
        return false;
    auto command = std::make_unique<SEntityRemoveCommand>(entity->getGUID(), description);
    if (!command->captureNow())
        return false;
    pushCommand(std::move(command));
    return true;
}

// ---- Groups ------------------------------------------------------------------------------

void MEditorUtilitySubsystem::collectLiveEntities(MScene* scene, std::unordered_set<MSpatialEntity*>& out)
{
    if (!scene)
        return;
    for (const auto& [key, ptr] : scene->getAllEntities())
    {
        MSpatialEntity* entity = ptr.get();
        if (entity && !entity->hasExited() && !scene->isMarkedForDestroy(entity))
            out.insert(entity);
    }
}

void MEditorUtilitySubsystem::beginGroup(const SString& description)
{
    if (groupDepth++ > 0)
        return;   // nested: part of the outer group

    groupRecording = isRecording();
    groupDiscarded = false;
    groupKnownEntities.clear();
    if (!groupRecording)
        return;

    openGroup  = std::make_unique<SEditorCommandGroup>(description);
    groupScene = SEntitySnapshot::activeScene();
    collectLiveEntities(groupScene, groupKnownEntities);
}

void MEditorUtilitySubsystem::endGroup()
{
    if (groupDepth == 0 || --groupDepth > 0)
        return;

    std::unique_ptr<SEditorCommandGroup> group = std::move(openGroup);
    MScene*    scene    = groupScene;
    const bool recordIt = groupRecording && !groupDiscarded && group && isRecording() &&
                          SEntitySnapshot::activeScene() == scene;   // a scene change rebuilt everything
    groupRecording = false;
    groupScene     = nullptr;

    if (recordIt)
    {
        // Entities created inside the group: record the top of each new subtree.
        std::unordered_set<MSpatialEntity*> live;
        collectLiveEntities(scene, live);

        std::unordered_set<MSpatialEntity*> created;
        for (auto* entity : live)
            if (!groupKnownEntities.contains(entity) &&
                (entity->getEntityFlags() & EEntityFlags::HideInEditor) != EEntityFlags::HideInEditor)   // editor-only helpers
                created.insert(entity);

        for (auto* entity : created)
            if (!entity->getParent() || !created.contains(entity->getParent()))
                group->add(std::make_unique<SEntityAddCommand>(entity->getGUID(), SString("Create ") + entity->getName()));
    }
    groupKnownEntities.clear();

    if (!recordIt || group->isEmpty())
        return;

    // A group of one is pushed as itself: its own description is more specific.
    if (group->size() == 1)
    {
        auto commands = group->release();
        pushCommand(std::move(commands.front()));
    }
    else
    {
        pushCommand(std::move(group));
    }
}

SEditorEditScope::SEditorEditScope(MSpatialEntity* entity, const SString& description)
    : subsystem(MEngineSubsystemRegistry::getSubsystem<MEditorUtilitySubsystem>())
{
    if (subsystem)
        subsystem->beginEdit(this, entity, description);
}

SEditorEditScope::~SEditorEditScope()
{
    if (subsystem)
        subsystem->endEdit(this);
}

SEditorUndoScope::SEditorUndoScope(const SString& description)
    : subsystem(MEngineSubsystemRegistry::getSubsystem<MEditorUtilitySubsystem>())
{
    if (subsystem)
        subsystem->beginGroup(description);
}

SEditorUndoScope::~SEditorUndoScope()
{
    if (subsystem)
        subsystem->endGroup();
}

// ---- Undo / redo ----------------------------------------------------------------------

bool MEditorUtilitySubsystem::step(History& from, History& to, bool isUndo)
{
    const char* action = isUndo ? "Undo" : "Redo";
    if (isSimulating())
    {
        MWARN(SString::format("{0}:: not available in play mode", SString(action)));
        return false;
    }
    // Not in the middle of an operation that is still recording.
    if (groupDepth > 0 || from.empty())
        return false;

    // An edit still in progress (a drag) would record against the wrong state.
    pendingEdits.clear();

    std::unique_ptr<IEditorCommand> command = std::move(from.back());
    from.pop_back();

    applyingHistory = true;
    const bool applied = isUndo ? command->undo() : command->redo();
    applyingHistory = false;

    if (!applied)
    {
        MWARN(SString::format("{0}:: '{1}' skipped, it no longer applies", SString(action), command->getDescription()));
        return false;
    }

    MLOG(SString::format("{0}:: {1}", SString(action), command->getDescription()));
    to.push_back(std::move(command));
    trimHistory(to);
    return true;
}

bool MEditorUtilitySubsystem::undo()
{
    return step(undoHistory, redoHistory, true);
}

bool MEditorUtilitySubsystem::redo()
{
    return step(redoHistory, undoHistory, false);
}

bool MEditorUtilitySubsystem::canUndo() const
{
    return !undoHistory.empty() && !isSimulating();
}

bool MEditorUtilitySubsystem::canRedo() const
{
    return !redoHistory.empty() && !isSimulating();
}

SString MEditorUtilitySubsystem::getTopUndoDescription() const
{
    return undoHistory.empty() ? SString("") : undoHistory.back()->getDescription();
}

SString MEditorUtilitySubsystem::getTopRedoDescription() const
{
    return redoHistory.empty() ? SString("") : redoHistory.back()->getDescription();
}

void MEditorUtilitySubsystem::clearHistory()
{
    undoHistory.clear();
    redoHistory.clear();
    pendingEdits.clear();
    if (groupDepth > 0)
        groupDiscarded = true;
}

// ---- Clipboard ------------------------------------------------------------------------

void MEditorUtilitySubsystem::clearClipboard()
{
    clipboard = {};
}

MSpatialEntity* MEditorUtilitySubsystem::liveCutSource()
{
    if (!clipboard.cutSource)
        return nullptr;

    // Only trusted while the scene still lists it: the source may have been
    // deleted, or the scene changed, since the cut.
    MScene* scene = SEntitySnapshot::activeScene();
    if (!scene || scene != clipboard.cutScene || !scene->getAllEntities().contains(clipboard.cutSource) ||
        scene->isMarkedForDestroy(clipboard.cutSource))
    {
        clipboard.cutSource = nullptr;
        clipboard.cutScene  = nullptr;
        return nullptr;
    }
    return clipboard.cutSource;
}

bool MEditorUtilitySubsystem::copy(MObject* object)
{
    auto* entity = dynamic_cast<MSpatialEntity*>(object);
    if (!entity)
        return false;

    SString text = MEntityDuplicator::serialiseToText(entity);
    if (text.empty())
        return false;

    clipboard           = {};   // replaces whatever was copied, including a pending cut
    clipboard.entityXml = std::move(text);
    MLOG(SString("Copy:: ") + entity->getName());
    return true;
}

bool MEditorUtilitySubsystem::cut(MObject* object)
{
    if (!copy(object))
        return false;
    clipboard.cutSource = dynamic_cast<MSpatialEntity*>(object);
    clipboard.cutScene  = SEntitySnapshot::activeScene();
    MLOG(SString("Cut:: ") + clipboard.cutSource->getName());
    return true;
}

bool MEditorUtilitySubsystem::canPaste(const MObject* /*target*/) const
{
    return !clipboard.entityXml.empty();
}

bool MEditorUtilitySubsystem::isPendingCut(MSpatialEntity* entity) const
{
    if (!clipboard.cutSource || !entity)
        return false;
    // Cheap: no scene lookup. A stale cutSource can't match a live entity
    // unless the address was reused, and then the worst case is a dim row.
    return MEntityClipboard::isSelfOrDescendant(entity, clipboard.cutSource);
}

bool MEditorUtilitySubsystem::paste(MObject* target, bool asChild)
{
    if (clipboard.entityXml.empty())
        return false;

    // One step: the pasted entities (recorded by the group) and, for a cut,
    // the source's delete.
    SEditorUndoScope scope(clipboard.cutSource ? "Cut / Paste" : "Paste");

    // A non-entity target (e.g. a selected asset) pastes at the end of the scene root.
    MSpatialEntity* source  = liveCutSource();
    MSpatialEntity* created = MEntityClipboard::paste(clipboard.entityXml, dynamic_cast<MSpatialEntity*>(target),
                                                      asChild, source);
    if (!created)
        return false;

    if (source)
    {
        MLOG(SString("Cut:: moved ") + source->getName());
        deleteObject(source);
    }

    // The cut is done; later pastes of the same clipboard are plain copies.
    clipboard.cutSource = nullptr;
    clipboard.cutScene  = nullptr;
    return true;
}

// ---- Delete ---------------------------------------------------------------------------

bool MEditorUtilitySubsystem::deleteObject(MObject* object)
{
    auto* entity = dynamic_cast<MSpatialEntity*>(object);
    if (!entity)
        return false;

    // Editor-internal entities (the scene camera, ...) are never deleted.
    if ((entity->getEntityFlags() & EEntityFlags::HideInEditor) == EEntityFlags::HideInEditor)
        return false;

    MLOG(SString("Delete:: ") + entity->getName());

    if (isRecording())
    {
        // Captures the subtree, clears the selection if it is inside, destroys it.
        auto command = std::make_unique<SEntityRemoveCommand>(entity->getGUID(), SString("Delete ") + entity->getName());
        if (command->removeNow())
        {
            pushCommand(std::move(command));
            return true;
        }
        // Couldn't be captured (e.g. not serialisable): delete without undo.
        MWARN(SString("Delete:: ") + entity->getName() + SString(" can't be undone"));
    }

    // The whole subtree goes - clear the selection if it is the entity or
    // anything under it, or the inspector keeps a freed pointer.
    if (auto* selected = dynamic_cast<MSpatialEntity*>(MEditorApplication::SelectedObject);
        selected && MEntityClipboard::isSelfOrDescendant(selected, entity))
        MEditorApplication::SelectedObject = nullptr;

    entity->destroy();
    return true;
}
