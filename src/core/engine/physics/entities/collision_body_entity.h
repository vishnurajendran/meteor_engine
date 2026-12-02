//
// collision_body_entity.h
//

#ifndef COLLISION_BODY_ENTITY_H
#define COLLISION_BODY_ENTITY_H

#include <atomic>
#include <functional>

#include "core/engine/entities/spatial/spatial.h"
#include "core/engine/physics/callback/physics_callback_reciever.h"
#include "core/engine/physics/data/collision_data.h"
#include "core/engine/physics/interface/bodies/collision_body_interface.h"
#include "core/engine/physics/interface/physics_engine_interface.h"
#include "core/utils/delegate.h"

// MCollisionBodyEntity is the abstract base for all physics collision shapes.
// It owns every field and behaviour that is identical across box, sphere,
// cylinder, capsule, mesh, and convex hull bodies.
//
// Subclasses must implement:
//   createCollisionBody() - create the Jolt body and store it in a typed pointer
//   releaseBody()         - release the Jolt body and null the typed pointer
//   getBasePhysicsBody()  - return the typed pointer as ICollisionBody*
//
// Subclasses may override:
//   setupShapeCallbacks() - add field callbacks for shape-specific properties
//                           (radius, halfHeight, axis, meshAsset, etc.)
//                           Also used to replace the default bodyType onChange
//                           for shapes with constraints (e.g. mesh blocks Dynamic)
//   updateTransforms()    - call shape-specific sync (syncBounds, syncRadius...)
//   onDrawGizmo()         - draw the shape wireframe
//   onFixedUpdate()       - retry deferred body creation (mesh / convex hull)
SCRIPT_BIND_CLASS()
class MCollisionBodyEntity : public MSpatialEntity, public IPhysicsCallbackReceiver
{
    DEFINE_ABSTRACT_SPATIAL_CLASS(MCollisionBodyEntity)

    // ---- Common serialisable fields ----------------------------------------
    // Every collision shape exposes these in the inspector.
    DECLARE_FIELD(bodyType,          ECollisionBodyType, ECollisionBodyType::StaticBody)
    // Bound as Lua properties: each has an onChange callback that pushes the
    // new value to the live body (see setupCommonCallbacks).
    SCRIPT_BIND_PROP()
    DECLARE_FIELD(mass,              float,              10.0f)
    SCRIPT_BIND_PROP()
    DECLARE_FIELD(affectedByGravity, bool,               false)
    SCRIPT_BIND_PROP()
    DECLARE_FIELD(gravityScale,      float,              1.0f)
    SCRIPT_BIND_PROP()
    DECLARE_FIELD(isSensor,          bool,               false)
    DECLARE_FIELD(linearDamping,     float,              0.0f)
    DECLARE_FIELD(angularDamping,    float,              0.0f)
    DECLARE_FIELD(restitution,       float,              0.3f)
    DECLARE_FIELD(friction,          float,              0.6f)

    // Constraints (dynamic bodies): true = that world axis is frozen.
    SCRIPT_BIND_PROP()
    DECLARE_FIELD(freezePositionX,   bool,               false)
    SCRIPT_BIND_PROP()
    DECLARE_FIELD(freezePositionY,   bool,               false)
    SCRIPT_BIND_PROP()
    DECLARE_FIELD(freezePositionZ,   bool,               false)
    SCRIPT_BIND_PROP()
    DECLARE_FIELD(freezeRotationX,   bool,               false)
    SCRIPT_BIND_PROP()
    DECLARE_FIELD(freezeRotationY,   bool,               false)
    SCRIPT_BIND_PROP()
    DECLARE_FIELD(freezeRotationZ,   bool,               false)

    // 0 = Default. Clamped to [0, 31] in the physicsLayer onChange callback.
    SCRIPT_BIND_PROP()
    DECLARE_FIELD(physicsLayer,      int,                0)

    // Opt-in contact events. Off by default: most bodies (floors, walls,
    // props) never need them, and every contact a body receives is built and
    // queued on Jolt's worker threads, then dispatched on the main thread -
    // every physics step for "stay" events. Covers both the C++ delegates
    // below and the script messages (onCollisionEnter, onTriggerEnter, ...).
    // Only this body's own events: the other body in a contact decides for
    // itself, and is still reported as otherEntity either way.
    SCRIPT_BIND_PROP()
    DECLARE_FIELD(receiveCollisionEvents, bool,          false)
    SCRIPT_BIND_PROP()
    DECLARE_FIELD(receiveTriggerEvents,   bool,          false)

public:
    MCollisionBodyEntity()           = default;
    ~MCollisionBodyEntity() override = default;

    // ---- MSpatialEntity lifecycle ------------------------------------------

    void onCreate()                override;
    void onAwake()                 override;
    void onStart()                 override;
    void onUpdate(float deltaTime) override;
    void onFixedUpdate(float fixedDeltaTime) override;
    void onExit()                  override;
    void onPhysicsStepped(float fixedDeltaTime) override;
    void onPhysicsInterpolate(float alpha)      override;
    void onEnable()                override;
    void onDisable()               override;

    // ---- IPhysicsCallbackReceiver ------------------------------------------

    MSpatialEntity* getEntity() override { return this; }
    [[nodiscard]] bool wantsCollisionEvents() const override { return collisionEventsEnabled.load(std::memory_order_relaxed); }
    [[nodiscard]] bool wantsTriggerEvents()   const override { return triggerEventsEnabled.load(std::memory_order_relaxed); }
    void dispatchCollisionStart(const SCollisionData& data) override;
    void dispatchCollisionStay (const SCollisionData& data) override;
    void dispatchCollisionEnd  (const SCollisionData& data) override;
    void dispatchTriggerStart  (const SOverlapData&   data) override;
    void dispatchTriggerStay   (const SOverlapData&   data) override;
    void dispatchTriggerEnd    (const SOverlapData&   data) override;

    // ---- Events --------------------------------------------------------------
    // Any number of listeners: body->onCollisionStart.add(...) returns a
    // handle to unsubscribe with. Fired on the main thread - the physics
    // engine queues contacts during the step and dispatches them after.
    // Nothing fires unless receiveCollisionEvents / receiveTriggerEvents is on.

    TMulticastDelegate<const SCollisionData&> onCollisionStart;
    TMulticastDelegate<const SCollisionData&> onCollisionStay;
    TMulticastDelegate<const SCollisionData&> onCollisionEnd;
    TMulticastDelegate<const SOverlapData&>   onTriggerStart;
    TMulticastDelegate<const SOverlapData&>   onTriggerStay;
    TMulticastDelegate<const SOverlapData&>   onTriggerEnd;

    // ---- Body Type ----------------------------------------------------------
    SCRIPT_BIND_FUNC()
    ECollisionBodyType getBodyType() const
    {
        return bodyType.get();
    }

    SCRIPT_BIND_FUNC()
    void setBodyType(const ECollisionBodyType& type)
    {
        bodyType.set(type);
    }

    // ---- Damping accessors --------------------------------------------------

    SCRIPT_BIND_FUNC()
    float getLinearDamping() const
    {
        auto* b = getBasePhysicsBody();
        return b ? b->getLinearDamping() : linearDamping.get();
    }

    SCRIPT_BIND_FUNC()
    void setLinearDamping(float value)
    {
        linearDamping.set(value);
    }

    SCRIPT_BIND_FUNC()
    float getAngularDamping() const
    {
        auto* b = getBasePhysicsBody();
        return b ? b->getAngularDamping() : angularDamping.get();
    }

    SCRIPT_BIND_FUNC()
    void setAngularDamping(float value)
    {
        angularDamping.set(value);
    }

    // ---- Velocity accessors ------------------------------------------------
    SCRIPT_BIND_FUNC()
    SVector3 getLinearVelocity() const
    {
        auto* b = getBasePhysicsBody();
        return b ? b->getLinearVelocity() : SVector3{};
    }

    SCRIPT_BIND_FUNC()
    SVector3 getAngularVelocity() const
    {
        auto* b = getBasePhysicsBody();
        return b ? b->getAngularVelocity() : SVector3{};
    }

    SCRIPT_BIND_FUNC()
    void setLinearVelocity(const SVector3& velocity)
    {
        auto* b = getBasePhysicsBody();
        if (b) b->setLinearVelocity(velocity);
    }

    SCRIPT_BIND_FUNC()
    void setAngularVelocity(const SVector3& velocity)
    {
        auto* b = getBasePhysicsBody();
        if (b) b->setAngularVelocity(velocity);
    }

    // ---- Force application -------------------------------------------------
    SCRIPT_BIND_FUNC()
    void applyForce(const SVector3& force, EForceMode mode = EForceMode::Force)
    {
        auto* b = getBasePhysicsBody();
        if (b) b->applyForce(force, mode);
    }

    SCRIPT_BIND_FUNC()
    void applyForceAtPosition(const SVector3& force, const SVector3& worldPoint,
                              EForceMode mode = EForceMode::Force)
    {
        auto* b = getBasePhysicsBody();
        if (b) b->applyForceAtPosition(force, worldPoint, mode);
    }

    SCRIPT_BIND_FUNC()
    void applyTorque(const SVector3& torque, EForceMode mode = EForceMode::Force)
    {
        auto* b = getBasePhysicsBody();
        if (b) b->applyTorque(torque, mode);
    }

    // ---- Body state queries ------------------------------------------------

    SCRIPT_BIND_FUNC()
    bool isValidBody() const
    {
        auto* b = getBasePhysicsBody();
        return b && b->isValidBody();
    }

    SCRIPT_BIND_FUNC()
    SVector3 getCenterOfMass() const
    {
        auto* b = getBasePhysicsBody();
        return b ? b->getCenterOfMass() : SVector3{};
    }

    // ---- Constraint accessors ----------------------------------------------
    // true = the axis is free (the opposite of the freeze fields). Writes the
    // fields, so the change is saved and shows in the inspector.
    SCRIPT_BIND_FUNC()
    void setMovementConstraints(bool x, bool y, bool z)
    {
        freezePositionX = !x;
        freezePositionY = !y;
        freezePositionZ = !z;
    }

    SCRIPT_BIND_FUNC()
    void setRotationConstraints(bool x, bool y, bool z)
    {
        freezeRotationX = !x;
        freezeRotationY = !y;
        freezeRotationZ = !z;
    }

    // Return the subclass typed pointer as ICollisionBody*. Returns nullptr if
    // no body has been created yet.
    virtual ICollisionBody* getBasePhysicsBody() const = 0;

protected:
    // ---- Pure virtuals -----------------------------------------------------

    // Create the Jolt body and store it in the subclass typed pointer.
    // Called from onAwake and recreateBody. May complete without a body
    // (e.g. mesh/convex hull waiting for an asset) - that is valid.
    virtual void createCollisionBody() = 0;

    // Release the Jolt body via the engine factory and null the subclass pointer.
    virtual void releaseBody() = 0;

    // ---- Virtual with empty default ----------------------------------------

    // Called from onAwake after common callbacks are set up. Override to wire
    // shape-specific field callbacks (radius onChange, halfHeight onChange, etc.)
    // and to replace the default bodyType onChange for shapes with constraints.
    virtual void setupShapeCallbacks() {}

    // ---- Helpers for subclasses --------------------------------------------

    // Must be called after createCollisionBody (or tryBuildBody) successfully
    // produces a body. Registers the body with the engine and syncs all common
    // fields. Subclasses that defer creation (mesh / convex hull) must call this
    // from their onFixedUpdate retry path after a body is created.
    void onBodyCreated();

    // Unregisters and releases the current body, then calls createCollisionBody
    // and onBodyCreated. Used by the default bodyType onChange and by subclasses
    // that rebuild on asset change (meshAsset onChange).
    void recreateBody();

    // ---- State accessible to subclasses ------------------------------------

    IPhysicsEngineSubsystem* physicsEngine = nullptr;
    bool                     initialized   = false;

private:
    // Mirrors of receiveCollisionEvents / receiveTriggerEvents, read by Jolt
    // worker threads (wantsCollisionEvents) while the main thread may change
    // the fields - an atomic, so that isn't a data race.
    std::atomic<bool> collisionEventsEnabled{ false };
    std::atomic<bool> triggerEventsEnabled{ false };

    // Logs a warning if the script defines a physics message whose toggle
    // is off - otherwise the handler silently never runs.
    void warnAboutDisabledScriptMessages() const;

    // The script to send physics messages to: only between onStart and
    // onExit, so a script never hears about contacts before it has started
    // or after it has stopped (events still queued for a destroyed body).
    [[nodiscard]] IScriptInstance* getScriptForMessages() const;

    // Syncs all common ICollisionBody fields to the current body.
    // Only called when getBasePhysicsBody() != nullptr.
    void syncFieldsToBody();

    // Wires onChange callbacks for all common fields. Also wires the default
    // bodyType onChange (release + recreate), which shapes with constraints
    // (e.g. mesh) can override in setupShapeCallbacks().
    void setupCommonCallbacks();

    // Body pose after the last two physics steps. While simulating, the
    // entity is drawn at a blend of the two (onPhysicsInterpolate).
    SVector3    prevBodyPosition = SVector3(0.0f);
    SQuaternion prevBodyRotation = glm::identity<SQuaternion>();
    SVector3    currBodyPosition = SVector3(0.0f);
    SQuaternion currBodyRotation = glm::identity<SQuaternion>();
    bool        hasBodySnapshot  = false;   // false until a step has run for this body

    // Body types:
    //   Static    - fixed in the scene; never moves.
    //   Kinematic - follows the entity (scripts move it with setPosition / setRotation).
    //   Dynamic   - moved by physics; forces and gravity act on it.
    // Only dynamic bodies copy their pose back onto the entity.
    [[nodiscard]] bool isMovedByPhysics() const { return bodyType.get() == ECollisionBodyType::DynamicBody; }
    // Moves a kinematic body to the entity's pose before a step.
    void pushPoseToBody(float fixedDeltaTime);

    // Static bodies are fixed once play has started: position / rotation
    // setters are ignored with a warning (once per body). Until the first
    // physics step a spawned static entity can still be placed - that step
    // moves its body there once, then the pose is locked.
    bool canChangeTransform() override;
    bool staticPoseLocked = false;
    bool warnedStaticMove = false;

    // Gravity on or off and its scale are one Jolt setting (the gravity
    // factor): off = 0, on = the scale.
    void applyGravity();
    // Pushes mass and the freeze fields to the body.
    void applyMassAndConstraints();
};

#endif // COLLISION_BODY_ENTITY_H