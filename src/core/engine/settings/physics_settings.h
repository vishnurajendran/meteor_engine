//
// physics_settings.h
//

#ifndef PHYSICS_SETTINGS_H
#define PHYSICS_SETTINGS_H

#include <cstdint>
#include "core/object/object.h"
#include "core/utils/field_engine_types.h"
#include "data/serialized_class_base.h"
#include "core/utils/sstring.h"

// MPhysicsSettings stores the project's physics settings: gravity, the 32
// physics layer name slots and the collision matrix. Saved as a standalone
// XML file (project/.engine_data/settings/PhysicsSettings.xml).
//
// (Engine-side limits - tick rate, max bodies, allocator sizes - stay in
// MEngineSettings.)
//
// XML format:
//   <root>
//     <gravity>0 -9.8 0</gravity>
//     <layerNames>
//       <item>Default</item>
//       <item>Player</item>
//       ...32 items...
//     </layerNames>
//     <collisionMatrix>
//       <item>1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1</item>
//       <item>1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0</item>
//       ...32 rows...
//     </collisionMatrix>
//   </root>
//
// Row i in collisionMatrix is "which layers does layer i collide with".
// The matrix must be symmetric - if layer A collides with layer B then
// layer B must also collide with layer A. The pair filter AND-gates both
// directions as a safety net, so an asymmetric matrix results in the
// stricter of the two directions being used.
//
// Default: all layers collide with all layers (all 1s).
class MPhysicsSettings : public SerializedClassBase, public MObject
{
    DEFINE_OBJECT_SUBCLASS(MPhysicsSettings)

    DECLARE_FIELD(gravity, SVector3, SVector3(0.0f, -9.8f, 0.0f))
    DECLARE_LIST_FIELD(layerNames,       SString, {})
    DECLARE_LIST_FIELD(collisionMatrix,  SString, {})

public:
    MPhysicsSettings();
    ~MPhysicsSettings() override = default;

    // ---- Layer names -------------------------------------------------------

    [[nodiscard]] const SString& getLayerName(unsigned int index) const;
    [[nodiscard]] unsigned int   getIndexForName(const SString& name) const;

    // ---- Collision matrix --------------------------------------------------

    // Returns a pointer to 32 uint32_t bitmasks. Bit N of parsedMasks[layer]
    // is set if layer should collide with N. Valid for the lifetime of this
    // object. Updated on construction and on every deserialise.
    [[nodiscard]] const uint32_t* getParsedCollisionMasks() const { return parsedMasks; }

    // Returns true if layerA and layerB should collide according to the matrix.
    [[nodiscard]] bool shouldLayersCollide(unsigned int layerA, unsigned int layerB) const;

    // ---- Editing (settings window) -------------------------------------------

    void setLayerName(unsigned int index, const SString& name);
    // Sets both directions, keeping the matrix symmetric; the parsed masks
    // (read live by the physics engine) are rebuilt.
    void setLayersCollide(unsigned int layerA, unsigned int layerB, bool collide);

protected:
    void onDeserialise(const pugi::xml_node& node) override;

private:
    // Generates the default all-collide row string: "1 1 1 1 ... 1" (32 ones).
    static SString defaultRow();

    // Parses all 32 collisionMatrix strings into parsedMasks[32].
    void rebuildParsedMasks();

    // Cached bitmasks parsed from collisionMatrix strings.
    // parsedMasks[i] bit N = 1 means layer i collides with layer N.
    uint32_t parsedMasks[32] = {};
};

#endif // PHYSICS_SETTINGS_H