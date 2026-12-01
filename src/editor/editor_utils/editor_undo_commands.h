//
// editor_undo_commands.h
//
// The steps the editor's undo history is made of (see MEditorUtilitySubsystem).
//
//   SEntityEditCommand   - an entity's state changed. Stores two patches of
//                          its snapshot text (SDiffPatch): after -> before for
//                          undo, before -> after for redo. Patches apply to
//                          whatever the entity is at that moment. Its
//                          hierarchy placement is stored as plain values.
//   SEntityAddCommand    - an entity subtree was created: undo removes it.
//   SEntityRemoveCommand - an entity subtree was deleted: undo restores it.
//   SEditorCommandGroup  - several commands as one step (UNDO_SCOPE).
//
// Entities are referred to by GUID, never by pointer. A removed entity is
// rebuilt with its original GUIDs, so older steps still find it.
//

#pragma once
#ifndef METEOR_EDITOR_UNDO_COMMANDS_H
#define METEOR_EDITOR_UNDO_COMMANDS_H

#include <memory>
#include <vector>

#include "entity_snapshot.h"
#include "core/utils/sstring.h"

class MSpatialEntity;

// One undoable step. undo() / redo() return false when the step can't be
// applied (its entity no longer exists, or a patch didn't fit); the history
// then drops it.
class IEditorCommand
{
public:
    virtual ~IEditorCommand() = default;

    virtual bool undo() = 0;
    virtual bool redo() = 0;
    [[nodiscard]] virtual SString getDescription() const = 0;
};

class SEntityEditCommand final : public IEditorCommand
{
public:
    SEntityEditCommand(SString guid, SString description, SString undoPatch, SString redoPatch,
                       SEntityPlacement before, SEntityPlacement after);

    bool undo() override { return applyStep(undoPatch, before); }
    bool redo() override { return applyStep(redoPatch, after); }
    [[nodiscard]] SString getDescription() const override { return description; }

private:
    bool applyStep(const SString& patch, const SEntityPlacement& placement) const;

    SString          guid;
    SString          description;
    SString          undoPatch;   // after -> before
    SString          redoPatch;   // before -> after
    SEntityPlacement before;
    SEntityPlacement after;
};

// An entity subtree that can be taken out of the scene and put back: shared
// by Add and Remove.
class SEntityLifecycle
{
public:
    explicit SEntityLifecycle(SString rootGuid) : rootGuid(std::move(rootGuid)) {}

    // Stores the subtree's XML, placement and GUIDs. Returns the entity, or nullptr.
    MSpatialEntity* capture();
    // capture(), then destroys the subtree.
    bool remove();
    // Rebuilds the captured subtree at its placement, with the original GUIDs.
    bool restore();

private:
    SString              rootGuid;
    SString              xml;
    SEntityPlacement     placement;
    std::vector<SString> guids;   // subtree, parents before children
};

class SEntityAddCommand final : public IEditorCommand
{
public:
    SEntityAddCommand(SString rootGuid, SString description)
        : lifecycle(std::move(rootGuid)), description(std::move(description)) {}

    bool undo() override { return lifecycle.remove(); }
    bool redo() override { return lifecycle.restore(); }
    [[nodiscard]] SString getDescription() const override { return description; }

private:
    SEntityLifecycle lifecycle;
    SString          description;
};

class SEntityRemoveCommand final : public IEditorCommand
{
public:
    SEntityRemoveCommand(SString rootGuid, SString description)
        : lifecycle(std::move(rootGuid)), description(std::move(description)) {}

    // Captures and destroys the entity now (a recorded delete).
    bool removeNow() { return lifecycle.remove(); }
    // Captures only: for code that destroys the entity itself, right after.
    bool captureNow() { return lifecycle.capture() != nullptr; }

    bool undo() override { return lifecycle.restore(); }
    bool redo() override { return lifecycle.remove(); }
    [[nodiscard]] SString getDescription() const override { return description; }

private:
    SEntityLifecycle lifecycle;
    SString          description;
};

class SEditorCommandGroup final : public IEditorCommand
{
public:
    explicit SEditorCommandGroup(SString description) : description(std::move(description)) {}

    void add(std::unique_ptr<IEditorCommand> command);
    [[nodiscard]] bool   isEmpty() const { return commands.empty(); }
    [[nodiscard]] size_t size() const    { return commands.size(); }

    // Takes the commands out, e.g. to push a group of one as itself.
    std::vector<std::unique_ptr<IEditorCommand>> release() { return std::move(commands); }

    // Undo runs the commands newest first, redo oldest first. True if any applied.
    bool undo() override;
    bool redo() override;
    [[nodiscard]] SString getDescription() const override { return description; }

private:
    SString                                      description;
    std::vector<std::unique_ptr<IEditorCommand>> commands;
};

#endif // METEOR_EDITOR_UNDO_COMMANDS_H
