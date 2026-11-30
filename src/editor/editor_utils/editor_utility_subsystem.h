//
// editor_utility_subsystem.h
//
// Undo / redo, copy / cut / paste and delete for the editor.
//
// -- Undo / redo ----------------------------------------------------------------
//
// The history is a list of commands (editor_undo_commands.h): Edit, Add,
// Remove, and Group. Ctrl+Z / Ctrl+Y (Edit/Undo, Edit/Redo) step through it.
// Most editing is recorded without the code doing it knowing:
//
//   - Inspector: any edit to the selected entity.
//   - Transform gizmo: one step per drag.
//   - Menu items and shortcuts run in an undo scope: entities they create
//     are recorded automatically.
//   - Delete, paste, cut, duplicate, hierarchy drag & drop, rename, enable.
//
// An Edit compares the entity's snapshot (entity_snapshot.h) before and after
// and stores the difference as two patches (SDiffPatch). To record one:
//
//     { UNDO_EDIT(entity, "Rename Cube");  entity->setName(...); }
//         // records at the end of the C++ scope, only if something changed
//     UNDO_BEGIN(this, entity, "Move Cube");  ...frames...  UNDO_END(this);
//         // an edit spanning frames (a drag)
//
// Structure:
//     UNDO_RECORD_ADDED(entity, "Create X");     // after creating it
//     UNDO_RECORD_REMOVED(entity, "Delete X");   // before other code destroys it
//     DELETE_OBJECT(entity);                     // a delete that records itself
//     UNDO_SCOPE("Paste");                       // one step until the end of the
//                                                // C++ scope; new entities recorded
//
// Nothing is recorded during play mode, and the history is cleared whenever
// the scene is closed (load, new scene, entering / leaving play mode): the
// entities and their GUIDs are rebuilt then.
//
// -- Copy / cut / paste --------------------------------------------------------
//
// Entities only, on an internal clipboard (the system clipboard is not
// touched). Paste builds new entities next to the target (or as its last
// child with asChild), or at the end of the scene root. Cut remembers the
// source and deletes it when the paste succeeds; later pastes are plain copies.
//

#pragma once
#ifndef METEOR_EDITOR_UTILITY_SUBSYSTEM_H
#define METEOR_EDITOR_UTILITY_SUBSYSTEM_H

#include <deque>
#include <memory>
#include <unordered_map>
#include <unordered_set>

#include "editor_undo_commands.h"
#include "entity_snapshot.h"
#include "core/engine/subsystem/subsystem_interface.h"
#include "core/engine/subsystem/subsystem_registry.h"
#include "core/object/object.h"
#include "core/utils/sstring.h"

class MScene;
class MSpatialEntity;

// ---- Macros ---------------------------------------------------------------------

#define EDITOR_UTILITY_CALL_(call)                                                                 \
    ([&]() -> bool {                                                                               \
        auto* editorUtility_ = MEngineSubsystemRegistry::getSubsystem<MEditorUtilitySubsystem>();  \
        return editorUtility_ && editorUtility_->call;                                             \
    }())

#define EDITOR_UNDO_CONCAT_(a, b) a##b
#define EDITOR_UNDO_NAME_(prefix, line) EDITOR_UNDO_CONCAT_(prefix, line)

#define UNDO_EDIT(entity, description)  SEditorEditScope EDITOR_UNDO_NAME_(undoEdit_, __LINE__)((entity), (description))
#define UNDO_BEGIN(owner, entity, description)   EDITOR_UTILITY_CALL_(beginEdit((owner), (entity), (description)))
#define UNDO_END(owner)                          EDITOR_UTILITY_CALL_(endEdit(owner))
#define UNDO_SCOPE(description)  SEditorUndoScope EDITOR_UNDO_NAME_(undoScope_, __LINE__)(description)
#define UNDO_RECORD_ADDED(entity, description)   EDITOR_UTILITY_CALL_(recordAdded((entity), (description)))
#define UNDO_RECORD_REMOVED(entity, description) EDITOR_UTILITY_CALL_(recordRemoved((entity), (description)))

#define COPY(object)  EDITOR_UTILITY_CALL_(copy(object))
#define CUT(object)   EDITOR_UTILITY_CALL_(cut(object))
// PASTE(target) or PASTE(target, asChild). target may be nullptr.
#define PASTE(...)    EDITOR_UTILITY_CALL_(paste(__VA_ARGS__))
// Not DELETE: windows.h defines that.
#define DELETE_OBJECT(object) EDITOR_UTILITY_CALL_(deleteObject(object))

// ---- Subsystem ----------------------------------------------------------------------

class MEditorUtilitySubsystem : public MObject, public IEngineSubSystem
{
    DEFINE_OBJECT_SUBCLASS(MEditorUtilitySubsystem)

public:
    static constexpr size_t MAX_HISTORY = 256;

    MEditorUtilitySubsystem();
    ~MEditorUtilitySubsystem() override;

    void init() override;
    void cleanup() override;

    // -- Recording --
    // False in play mode and while an undo / redo is being applied.
    [[nodiscard]] bool isRecording() const;

    // An edit of one entity: snapshot now, compare at endEdit and record if it
    // changed. One open edit per owner, and per entity.
    bool beginEdit(const void* owner, MSpatialEntity* entity, const SString& description);
    bool endEdit(const void* owner);
    void cancelEdit(const void* owner);
    [[nodiscard]] bool isEditOpen(const void* owner) const { return pendingEdits.contains(owner); }

    bool recordAdded(MSpatialEntity* entity, const SString& description);
    bool recordRemoved(MSpatialEntity* entity, const SString& description);

    // Everything recorded until the matching endGroup is one step. Nestable;
    // only the outermost counts. Entities created meanwhile are recorded when
    // it ends. Prefer UNDO_SCOPE.
    void beginGroup(const SString& description);
    void endGroup();

    // -- Undo / redo --
    bool undo();
    bool redo();

    [[nodiscard]] bool canUndo() const;
    [[nodiscard]] bool canRedo() const;

    // Empty when there is nothing to undo / redo.
    [[nodiscard]] SString getTopUndoDescription() const;
    [[nodiscard]] SString getTopRedoDescription() const;

    void clearHistory();

    // -- Clipboard --
    bool copy(MObject* object);
    bool cut(MObject* object);
    bool paste(MObject* target, bool asChild = false);

    [[nodiscard]] bool canPaste(const MObject* target) const;
    // True for the entity a pending cut will move (or one of its
    // descendants) - lets the hierarchy dim it.
    [[nodiscard]] bool isPendingCut(MSpatialEntity* entity) const;
    void clearClipboard();

    // -- Delete --
    // Deletes an entity and its children (undoable), clearing the selection
    // if it is among them. False for anything that isn't a deletable entity.
    bool deleteObject(MObject* object);

private:
    struct SPendingEdit
    {
        SString          guid;
        SString          description;
        SString          state;
        SEntityPlacement placement;
    };

    struct SClipboard
    {
        SString         entityXml;
        MSpatialEntity* cutSource = nullptr;
        MScene*         cutScene  = nullptr;
    };

    using History = std::deque<std::unique_ptr<IEditorCommand>>;

    [[nodiscard]] static bool isSimulating();

    // Into the open group, or onto the history (clearing redo).
    void pushCommand(std::unique_ptr<IEditorCommand> command);
    static void trimHistory(History& history);
    // Applies the top of `from` and moves it to `to`. Shared by undo / redo.
    bool step(History& from, History& to, bool isUndo);

    static void collectLiveEntities(MScene* scene, std::unordered_set<MSpatialEntity*>& out);

    // The pending cut's source while it is still in the active scene;
    // otherwise clears the cut and returns nullptr.
    MSpatialEntity* liveCutSource();

    History undoHistory;   // back = most recent
    History redoHistory;

    std::unordered_map<const void*, SPendingEdit> pendingEdits;

    // Open group (outermost beginGroup .. endGroup).
    int                                  groupDepth     = 0;
    bool                                 groupRecording = false;   // decided when the outermost group opened
    bool                                 groupDiscarded = false;   // history cleared while it was open
    MScene*                              groupScene     = nullptr;
    std::unique_ptr<SEditorCommandGroup> openGroup;
    std::unordered_set<MSpatialEntity*>  groupKnownEntities;       // alive at the start, or recorded since

    bool applyingHistory = false;

    SClipboard clipboard;
};

// UNDO_EDIT: an edit of one entity for the rest of the C++ scope.
class SEditorEditScope
{
public:
    SEditorEditScope(MSpatialEntity* entity, const SString& description);
    ~SEditorEditScope();

    SEditorEditScope(const SEditorEditScope&)            = delete;
    SEditorEditScope& operator=(const SEditorEditScope&) = delete;

private:
    MEditorUtilitySubsystem* subsystem = nullptr;
};

// UNDO_SCOPE: a group for the rest of the C++ scope.
class SEditorUndoScope
{
public:
    explicit SEditorUndoScope(const SString& description);
    ~SEditorUndoScope();

    SEditorUndoScope(const SEditorUndoScope&)            = delete;
    SEditorUndoScope& operator=(const SEditorUndoScope&) = delete;

private:
    MEditorUtilitySubsystem* subsystem = nullptr;
};

#endif // METEOR_EDITOR_UTILITY_SUBSYSTEM_H
