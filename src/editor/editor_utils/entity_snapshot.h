//
// entity_snapshot.h
//
// What the undo history needs to know about an entity:
//
//   capture / apply - the entity's own state (fields, name, enabled,
//     transform, script tuning; not its children) as XML text, restored in
//     place so the entity keeps its pointer and GUID.
//   placement / moveTo - where it sits in the hierarchy (parent + index).
//   findEntity - the live entity with a GUID.
//
// apply() loads the fields straight into the entity, which doesn't run their
// onChange callbacks, so afterwards every field whose value changed is told
// (FieldBase::notifyChanged): physics bodies rebuild their shape, audio
// sources reload, and so on. Enabled goes through setEnabled so children and
// components react too.
//

#ifndef METEOR_ENTITY_SNAPSHOT_H
#define METEOR_ENTITY_SNAPSHOT_H

#include <vector>

#include "core/utils/sstring.h"

class MScene;
class MSpatialEntity;

// Where an entity sits: under parentGuid (empty = scene root), at index
// among its siblings.
struct SEntityPlacement
{
    SString parentGuid;
    int     index = -1;

    bool operator==(const SEntityPlacement& other) const
    {
        return parentGuid == other.parentGuid && index == other.index;
    }
    bool operator!=(const SEntityPlacement& other) const { return !(*this == other); }
};

class SEntitySnapshot
{
public:
    [[nodiscard]] static SString capture(MSpatialEntity* entity);
    static bool apply(MSpatialEntity* entity, const SString& state);

    [[nodiscard]] static SEntityPlacement placementOf(MSpatialEntity* entity);
    // False if the parent no longer exists (or is the entity itself / below it).
    static bool moveTo(MSpatialEntity* entity, const SEntityPlacement& placement);

    [[nodiscard]] static MScene* activeScene();
    // The live entity with this GUID (not one being destroyed), or nullptr.
    [[nodiscard]] static MSpatialEntity* findEntity(const SString& guid);
    // `root` and its descendants, parents before children - the order scene
    // XML is written and read in.
    static void collectSubtree(MSpatialEntity* root, std::vector<MSpatialEntity*>& out);
};

#endif // METEOR_ENTITY_SNAPSHOT_H
