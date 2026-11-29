//
// editor_utility_subsystem.cpp
//

#include "editor_utility_subsystem.h"

#include <algorithm>

#include "entity_clipboard.h"
#include "entity_duplicator.h"
// spatial.h before anything that pulls in scene.h (MObjectPtr<MSpatialEntity>
// needs the complete type).
#include "core/engine/entities/spatial/spatial.h"
#include "core/engine/scene/scene.h"
#include "core/engine/scene/scenemanager.h"
#include "core/engine/assetmanagement/asset/asset.h"
#include "core/engine/assetmanagement/assetmanager/asset_manager_subsystem.h"
#include "core/utils/logger.h"
#include "editor/app/editorapplication.h"

// ---- Lifetime ----------------------------------------------------------------------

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
    dataHandlers.clear();
}

// ---- Handlers --------------------------------------------------------------------------

bool MEditorUtilitySubsystem::registerDataHandler(ISerialisedDataHandler* handler)
{
    if (!handler || std::ranges::find(dataHandlers, handler) != dataHandlers.end())
        return false;
    dataHandlers.push_back(handler);
    return true;
}

bool MEditorUtilitySubsystem::unregisterDataHandler(ISerialisedDataHandler* handler)
{
    const auto it = std::ranges::find(dataHandlers, handler);
    if (it == dataHandlers.end())
        return false;
    dataHandlers.erase(it);
    return true;
}

ISerialisedDataHandler* MEditorUtilitySubsystem::findHandler(const MObject* object) const
{
    if (!object)
        return nullptr;
    // Newest first, so a specific handler overrides a generic one.
    for (auto it = dataHandlers.rbegin(); it != dataHandlers.rend(); ++it)
        if ((*it)->canHandle(object))
            return *it;
    return nullptr;
}

// ---- Object references ----------------------------------------------------------------

bool MEditorUtilitySubsystem::makeRef(const MObject* object, SObjectRef& outRef)
{
    if (const auto* asset = dynamic_cast<const MAsset*>(object))
    {
        outRef = { EObjectRefKind::Asset, asset->getAssetId() };
        return !outRef.id.empty();
    }
    if (dynamic_cast<const MSpatialEntity*>(object))
    {
        outRef = { EObjectRefKind::Entity, object->getGUID() };
        return true;
    }
    return false;
}

MObject* MEditorUtilitySubsystem::resolve(const SObjectRef& ref)
{
    if (ref.kind == EObjectRefKind::Asset)
    {
        auto* assetManager = MEngineSubsystemRegistry::getSubsystem<IAssetManagerSubsystem>();
        return assetManager ? assetManager->getAssetById<MAsset>(ref.id).get() : nullptr;
    }

    auto* sceneManager = MEngineSubsystemRegistry::getSubsystem<MSceneManager>();
    MScene* scene      = sceneManager ? sceneManager->getActiveScene() : nullptr;
    if (!scene)
        return nullptr;
    for (const auto& [key, entity] : scene->getAllEntities())
        if (entity.get() && entity->getGUID() == ref.id)
            return entity.get();
    return nullptr;
}

// ---- Undo / redo ----------------------------------------------------------------------

bool MEditorUtilitySubsystem::captureChange(MObject* object, const SString& key, const SString& description,
                                            SSerialisedChange& outChange) const
{
    if (!object)
        return false;

    ISerialisedDataHandler* handler = findHandler(object);
    if (!handler)
    {
        MWARN(SString("MEditorUtilitySubsystem:: no data handler for ") + object->getName());
        return false;
    }
    if (!makeRef(object, outChange.object))
    {
        MWARN(SString("MEditorUtilitySubsystem:: can't record changes to ") + object->getName() +
              SString(" (not an entity or asset)"));
        return false;
    }

    outChange.description = description;
    outChange.value       = handler->extractData(object, key);
    outChange.value.key   = key;
    return true;
}

void MEditorUtilitySubsystem::pushChange(std::deque<SSerialisedChange>& history, SSerialisedChange&& change)
{
    history.push_back(std::move(change));
    while (history.size() > MAX_HISTORY)
        history.pop_front();
}

bool MEditorUtilitySubsystem::recordUndo(MObject* object, const SString& key, const SString& description)
{
    SSerialisedChange change;
    if (!captureChange(object, key, description, change))
        return false;
    pushChange(undoHistory, std::move(change));
    redoHistory.clear();
    return true;
}

bool MEditorUtilitySubsystem::recordRedo(MObject* object, const SString& key, const SString& description)
{
    SSerialisedChange change;
    if (!captureChange(object, key, description, change))
        return false;
    pushChange(redoHistory, std::move(change));
    return true;
}

bool MEditorUtilitySubsystem::applyFromHistory(std::deque<SSerialisedChange>& from,
                                               std::deque<SSerialisedChange>& to, const char* actionName)
{
    if (from.empty())
        return false;

    SSerialisedChange change = std::move(from.back());
    from.pop_back();

    MObject* object = resolve(change.object);
    ISerialisedDataHandler* handler = findHandler(object);
    if (!object || !handler)
    {
        MWARN(SString::format("MEditorUtilitySubsystem:: {0} '{1}' skipped, its object no longer exists",
                              SString(actionName), change.description));
        return false;
    }

    // Current value goes to the other list, so this step can be reversed.
    SSerialisedChange reverse;
    reverse.object      = change.object;
    reverse.description = change.description;
    reverse.value       = handler->extractData(object, change.value.key);
    reverse.value.key   = change.value.key;

    if (!handler->applyData(object, change.value))
    {
        MWARN(SString::format("MEditorUtilitySubsystem:: {0} '{1}' failed to apply",
                              SString(actionName), change.description));
        return false;
    }

    object->markDirty();
    pushChange(to, std::move(reverse));
    MLOG(SString::format("{0}:: {1}", SString(actionName), change.description));
    return true;
}

bool MEditorUtilitySubsystem::undo()
{
    return applyFromHistory(undoHistory, redoHistory, "Undo");
}

bool MEditorUtilitySubsystem::redo()
{
    return applyFromHistory(redoHistory, undoHistory, "Redo");
}

SString MEditorUtilitySubsystem::getTopUndoDescription() const
{
    return undoHistory.empty() ? SString("") : undoHistory.back().description;
}

SString MEditorUtilitySubsystem::getTopRedoDescription() const
{
    return redoHistory.empty() ? SString("") : redoHistory.back().description;
}

void MEditorUtilitySubsystem::clearHistory()
{
    undoHistory.clear();
    redoHistory.clear();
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
    auto* sceneManager = MEngineSubsystemRegistry::getSubsystem<MSceneManager>();
    MScene* scene      = sceneManager ? sceneManager->getActiveScene() : nullptr;
    if (!scene || scene != clipboard.cutScene || !scene->getAllEntities().contains(clipboard.cutSource))
    {
        clipboard.cutSource = nullptr;
        clipboard.cutScene  = nullptr;
        return nullptr;
    }
    return clipboard.cutSource;
}

bool MEditorUtilitySubsystem::copyEntity(MSpatialEntity* entity, bool isCut)
{
    SString text = MEntityDuplicator::serialiseToText(entity);
    if (text.empty())
        return false;

    clipboard            = {};   // replaces whatever was copied, including a pending cut
    clipboard.kind       = EClipboardKind::Entity;
    clipboard.entityText = std::move(text);
    if (isCut)
    {
        auto* sceneManager  = MEngineSubsystemRegistry::getSubsystem<MSceneManager>();
        clipboard.cutSource = entity;
        clipboard.cutScene  = sceneManager ? sceneManager->getActiveScene() : nullptr;
    }
    MLOG(SString(isCut ? "Cut:: " : "Copy:: ") + entity->getName());
    return true;
}

bool MEditorUtilitySubsystem::copy(MObject* object)
{
    if (!object)
        return false;

    if (auto* entity = dynamic_cast<MSpatialEntity*>(object))
        return copyEntity(entity, false);

    ISerialisedDataHandler* handler = findHandler(object);
    if (!handler)
    {
        MWARN(SString("MEditorUtilitySubsystem:: can't copy ") + object->getName() + SString(", no data handler"));
        return false;
    }

    SSerialisedValue value = handler->extractData(object, ISerialisedDataHandler::KEY_WHOLE_OBJECT);
    if (value.data.empty())
        return false;
    value.key = ISerialisedDataHandler::KEY_WHOLE_OBJECT;

    clipboard          = {};
    clipboard.kind     = EClipboardKind::Object;
    clipboard.typeHash = object->typeInfo().hash;
    clipboard.typeName = SString(object->typeInfo().name);
    clipboard.value    = std::move(value);
    MLOG(SString("Copy:: ") + object->getName());
    return true;
}

bool MEditorUtilitySubsystem::cut(MObject* object)
{
    if (auto* entity = dynamic_cast<MSpatialEntity*>(object))
        return copyEntity(entity, true);

    // Assets and other objects can't be removed by a paste.
    if (object)
        MWARN(SString("MEditorUtilitySubsystem:: only entities can be cut, not ") + object->getName());
    return false;
}

bool MEditorUtilitySubsystem::canPaste(const MObject* target) const
{
    switch (clipboard.kind)
    {
        case EClipboardKind::Entity: return true;
        case EClipboardKind::Object: return target && target->typeInfo().hash == clipboard.typeHash;
        default:                     return false;
    }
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
    if (clipboard.kind == EClipboardKind::Entity)
    {
        // A non-entity target (e.g. a selected asset) pastes at the end of the scene root.
        MSpatialEntity* source  = liveCutSource();
        MSpatialEntity* created = MEntityClipboard::paste(clipboard.entityText,
                                                          dynamic_cast<MSpatialEntity*>(target), asChild, source);
        if (!created)
            return false;

        // The cut is done; later pastes of the same clipboard are plain copies.
        clipboard.cutSource = nullptr;
        clipboard.cutScene  = nullptr;
        return true;
    }

    if (clipboard.kind != EClipboardKind::Object || !target)
        return false;

    if (target->typeInfo().hash != clipboard.typeHash)
    {
        MWARN(SString::format("MEditorUtilitySubsystem:: can't paste a {0} onto a {1}",
                              clipboard.typeName, SString(target->typeInfo().name)));
        return false;
    }

    ISerialisedDataHandler* handler = findHandler(target);
    if (!handler)
        return false;

    const SString description = SString("Paste onto ") + target->getName();
    const bool    recorded    = recordUndo(target, clipboard.value.key, description);
    if (!handler->applyData(target, clipboard.value))
    {
        // Nothing changed: drop the entry just recorded.
        if (recorded && !undoHistory.empty())
            undoHistory.pop_back();
        return false;
    }

    target->markDirty();
    MLOG(description);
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

    // The whole subtree goes - clear the selection if it is the entity or
    // anything under it, or the inspector keeps a freed pointer.
    if (auto* selected = dynamic_cast<MSpatialEntity*>(MEditorApplication::SelectedObject);
        selected && MEntityClipboard::isSelfOrDescendant(selected, entity))
        MEditorApplication::SelectedObject = nullptr;

    MLOG(SString("Delete:: ") + entity->getName());
    entity->destroy();
    return true;
}
