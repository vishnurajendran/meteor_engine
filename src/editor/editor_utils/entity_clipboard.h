//
// entity_clipboard.h
//
// The placement half of pasting entities: builds entities from serialised
// scene XML next to (or under) an anchor. Finishing a cut (deleting the
// source) is left to the caller, so it can be recorded for undo.
//
// Holds no state. The clipboard itself lives in MEditorUtilitySubsystem -
// use COPY / CUT / PASTE (editor_utility_subsystem.h). Nothing is put on the
// system clipboard.
//

#ifndef ENTITY_CLIPBOARD_H
#define ENTITY_CLIPBOARD_H

#include <vector>

#include "core/utils/sstring.h"

class MSpatialEntity;
class MScene;

class MEntityClipboard
{
public:
    // Builds entities from `text` and selects the first. With `anchor`:
    //   asChild = false - as a sibling right after `anchor`
    //   asChild = true  - as the last child of `anchor`
    // Without one, at the end of the scene root.
    //
    // `cutSource` is the entity a cut is moving, or nullptr. A paste into it
    // lands next to it instead, and its name doesn't count as taken. It is
    // not deleted here.
    //
    // Returns the first pasted entity, or nullptr.
    static MSpatialEntity* paste(const SString& text, MSpatialEntity* anchor, bool asChild,
                                 MSpatialEntity* cutSource);

    [[nodiscard]] static bool isSelfOrDescendant(MSpatialEntity* entity, const MSpatialEntity* ancestor);

private:
    static MScene*         activeScene();
    static int             indexOf(const std::vector<MSpatialEntity*>& list, const MSpatialEntity* entity);
};

#endif // ENTITY_CLIPBOARD_H
