//
// editor_utility_subsystem.h
//
// Undo / redo and copy / cut / paste for the editor.
//
// -- Undo / redo ----------------------------------------------------------------
//
// History is a list of serialised values: "object X's field K was V". Before
// changing a value, record it:
//
//     UNDO_RECORD(light, "intensity", "Change Light Intensity");
//     light->setIntensity(newValue);
//
// For a continuous edit (slider drag, gizmo drag) record once, when the edit
// starts (ImGui::IsItemActivated()), not every frame.
//
// undo() reads the object's current value onto the redo list (REDO_RECORD),
// then applies the recorded one. redo() does the reverse. So one recorded
// value per change is enough: the "after" value is taken when it is undone.
//
// Objects are stored by ID, not pointer: entities by their session GUID
// (MObject::getGUID), assets by their asset ID. An entry whose object no
// longer exists is dropped when it is reached.
//
// Values are read and written by ISerialisedDataHandler implementations: one
// generic handler for serialized-class objects (key = field name), and one
// per asset type (key = a constant such as KEY_TEXTURE_FILTERING).
//
// -- Copy / cut / paste --------------------------------------------------------
//
// One internal clipboard, held here. The system clipboard is not touched, so
// the user's copied text is never replaced by serialised data.
//
//   Entities: copied as scene XML. Paste builds new entities (fresh GUIDs)
//     next to the target if it is an entity (or as its last child with
//     asChild), otherwise at the end of the scene root.
//   Other objects (assets): copied whole through their handler with
//     KEY_WHOLE_OBJECT; pasted onto an object of the same type, undoable.
//
// Cut (entities only) remembers the source and deletes it when the paste
// succeeds. Later pastes of the same clipboard are plain copies.
//
// Not covered yet: undo of structural changes (create, delete, reparent,
// cut/paste of entities). Those need detach-instead-of-destroy commands.
//

#pragma once
#ifndef METEOR_EDITOR_UTILITY_SUBSYSTEM_H
#define METEOR_EDITOR_UTILITY_SUBSYSTEM_H

#include <cstdint>
#include <deque>
#include <vector>

#include "core/engine/subsystem/subsystem_interface.h"
#include "core/engine/subsystem/subsystem_registry.h"
#include "core/object/object.h"
#include "core/utils/sstring.h"

class MScene;
class MSpatialEntity;

// ---- Macros ---------------------------------------------------------------------
//
// Each fetches the subsystem and calls it. They evaluate to false (and do
// nothing) if the subsystem isn't registered.

#define UNDO_RECORD(object, key, description)                                                     \
    ([&]() -> bool {                                                                               \
        auto* editorUtility_ = MEngineSubsystemRegistry::getSubsystem<MEditorUtilitySubsystem>();  \
        return editorUtility_ && editorUtility_->recordUndo((object), (key), (description));       \
    }())

// Called by undo() itself; only needed when applying an undo by hand.
#define REDO_RECORD(object, key, description)                                                     \
    ([&]() -> bool {                                                                               \
        auto* editorUtility_ = MEngineSubsystemRegistry::getSubsystem<MEditorUtilitySubsystem>();  \
        return editorUtility_ && editorUtility_->recordRedo((object), (key), (description));       \
    }())

#define COPY(object)                                                                               \
    ([&]() -> bool {                                                                               \
        auto* editorUtility_ = MEngineSubsystemRegistry::getSubsystem<MEditorUtilitySubsystem>();  \
        return editorUtility_ && editorUtility_->copy(object);                                     \
    }())

#define CUT(object)                                                                                \
    ([&]() -> bool {                                                                               \
        auto* editorUtility_ = MEngineSubsystemRegistry::getSubsystem<MEditorUtilitySubsystem>();  \
        return editorUtility_ && editorUtility_->cut(object);                                      \
    }())

// PASTE(target) or PASTE(target, asChild). target may be nullptr: entities are
// then pasted at the end of the scene root.
#define PASTE(...)                                                                                 \
    ([&]() -> bool {                                                                               \
        auto* editorUtility_ = MEngineSubsystemRegistry::getSubsystem<MEditorUtilitySubsystem>();  \
        return editorUtility_ && editorUtility_->paste(__VA_ARGS__);                               \
    }())

// Not DELETE: windows.h defines that.
#define DELETE_OBJECT(object)                                                                      \
    ([&]() -> bool {                                                                               \
        auto* editorUtility_ = MEngineSubsystemRegistry::getSubsystem<MEditorUtilitySubsystem>();  \
        return editorUtility_ && editorUtility_->deleteObject(object);                             \
    }())

// ---- Data handlers -------------------------------------------------------------------

// One serialised value of an object.
struct SSerialisedValue
{
    SString key;
    SString data;
};

// Reads and writes values of the object types it supports.
class ISerialisedDataHandler
{
public:
    // Key for copy / paste of the whole object.
    static constexpr const char* KEY_WHOLE_OBJECT = "*";

    virtual ~ISerialisedDataHandler() = default;

    [[nodiscard]] virtual bool canHandle(const MObject* object) const = 0;

    // Returns false if the key is unknown or the data can't be applied.
    virtual bool applyData(MObject* target, const SSerialisedValue& value) = 0;

    // Returns a value with empty data if the key is unknown.
    [[nodiscard]] virtual SSerialisedValue extractData(const MObject* source, const SString& key) const = 0;
};

// ---- Subsystem ----------------------------------------------------------------------

class MEditorUtilitySubsystem : public MObject, public IEngineSubSystem
{
    DEFINE_OBJECT_SUBCLASS(MEditorUtilitySubsystem)

public:
    static constexpr size_t MAX_HISTORY = 256;

    MEditorUtilitySubsystem() = default;
    ~MEditorUtilitySubsystem() override;

    void init() override;
    void cleanup() override;

    // Handlers are owned by the caller and must outlive their registration.
    // Later registrations take priority, so a specific handler can override
    // the generic serialized-class one.
    bool registerDataHandler(ISerialisedDataHandler* handler);
    bool unregisterDataHandler(ISerialisedDataHandler* handler);

    // -- Undo / redo --
    // Records the object's current value of `key`. recordUndo clears the redo
    // list (a new change makes it obsolete).
    bool recordUndo(MObject* object, const SString& key, const SString& description);
    bool recordRedo(MObject* object, const SString& key, const SString& description);

    bool undo();
    bool redo();

    [[nodiscard]] bool canUndo() const { return !undoHistory.empty(); }
    [[nodiscard]] bool canRedo() const { return !redoHistory.empty(); }

    // Empty when there is nothing to undo / redo.
    [[nodiscard]] SString getTopUndoDescription() const;
    [[nodiscard]] SString getTopRedoDescription() const;

    // Call on scene load and when play mode starts.
    void clearHistory();

    // -- Clipboard --
    bool copy(MObject* object);
    bool cut(MObject* object);
    bool paste(MObject* target, bool asChild = false);

    // Whether paste(target) would do something. Cheap: no parsing.
    [[nodiscard]] bool canPaste(const MObject* target) const;

    // True for the entity a pending cut will move (or one of its
    // descendants) - lets the hierarchy dim it.
    [[nodiscard]] bool isPendingCut(MSpatialEntity* entity) const;

    void clearClipboard();

    // -- Delete --
    // Deletes an entity and its children, clearing the selection if it is
    // among them. Not undoable yet. Returns false for anything that isn't a
    // deletable entity (assets are deleted from the asset window, which
    // asks for confirmation).
    bool deleteObject(MObject* object);

private:
    enum class EObjectRefKind : uint8_t { Entity, Asset };

    // Identifies an object without holding a pointer to it.
    struct SObjectRef
    {
        EObjectRefKind kind = EObjectRefKind::Entity;
        SString        id;
    };

    struct SSerialisedChange
    {
        SObjectRef       object;
        SString          description;
        SSerialisedValue value;
    };

    enum class EClipboardKind : uint8_t { None, Entity, Object };

    struct SClipboard
    {
        EClipboardKind kind = EClipboardKind::None;

        // Entity: scene XML, and the source when it was a cut.
        SString         entityText;
        MSpatialEntity* cutSource = nullptr;
        MScene*         cutScene  = nullptr;

        // Object: the whole-object value and the type it came from.
        uint64_t         typeHash = 0;   // MTypeInfo::hash
        SString          typeName;
        SSerialisedValue value;
    };

    [[nodiscard]] ISerialisedDataHandler* findHandler(const MObject* object) const;
    [[nodiscard]] static bool    makeRef(const MObject* object, SObjectRef& outRef);
    [[nodiscard]] static MObject* resolve(const SObjectRef& ref);

    bool captureChange(MObject* object, const SString& key, const SString& description,
                       SSerialisedChange& outChange) const;
    static void pushChange(std::deque<SSerialisedChange>& history, SSerialisedChange&& change);

    // The pending cut's source while it is still in the active scene;
    // otherwise clears the cut and returns nullptr.
    MSpatialEntity* liveCutSource();
    bool            copyEntity(MSpatialEntity* entity, bool isCut);

    // Pops from `from`, records the current value onto `to`, applies the popped value.
    bool applyFromHistory(std::deque<SSerialisedChange>& from, std::deque<SSerialisedChange>& to,
                          const char* actionName);

    std::deque<SSerialisedChange>        undoHistory;   // back = most recent
    std::deque<SSerialisedChange>        redoHistory;
    std::vector<ISerialisedDataHandler*> dataHandlers;

    SClipboard clipboard;
};

#endif // METEOR_EDITOR_UTILITY_SUBSYSTEM_H
