#ifndef JOLT_BASE_COLLISION_MACROS_H
#define JOLT_BASE_COLLISION_MACROS_H

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Body/BodyLockInterface.h>
#include "core/engine/physics/interface/bodies/collision_body_interface.h"

namespace JPH {
    class BodyInterface;
    class PhysicsSystem;
}

#define DECLARE_BASE_COLLISION_BODY() \
public: \
    [[nodiscard]] bool        isValidBody()         const override { return !joltBodyID.IsInvalid(); } \
    [[nodiscard]] SVector3    getBodySyncPosition() const override { return internalPosition; } \
    [[nodiscard]] SQuaternion getBodySyncRotation() const override { return internalRotation; } \
    [[nodiscard]] SVector3    getLinearVelocity()   const override { return internalLinearVelocity; } \
    [[nodiscard]] SVector3    getAngularVelocity()  const override { return internalAngularVelocity; } \
    [[nodiscard]] SVector3    getCenterOfMass()     const override; \
    [[nodiscard]] float       getLinearDamping()    const override; \
    [[nodiscard]] float       getAngularDamping()   const override; \
\
    void physicsTick(const float& fixedDeltaTime) override; \
\
    void setBodyType(const ECollisionBodyType& type)    override; \
    void enableGravity(const bool& enable)              override; \
    void setGravity(const float& gravity)               override; \
    void setMass(const float& mass)                     override; \
    void setMovementConstraints(bool x, bool y, bool z) override; \
    void setRotationConstraints(bool x, bool y, bool z) override; \
    void setIsSensor(bool sensor)                       override; \
    void setLinearDamping(float drag)                   override; \
    void setAngularDamping(float drag)                  override; \
    void setLinearVelocity(const SVector3& linearVelocity)  override; \
    void setAngularVelocity(const SVector3& angularVelocity) override; \
    void setPositionAndRotation(const SVector3& position, \
                                const SQuaternion& rotation) override; \
    void moveKinematic(const SVector3& position, const SQuaternion& rotation, float deltaTime) override; \
\
    void applyForce(const SVector3& force, EForceMode mode) override; \
    void applyForceAtPosition(const SVector3& force, const SVector3& worldPoint, EForceMode mode) override; \
    void applyTorque(const SVector3& torque, EForceMode mode) override; \
\
    [[nodiscard]] uint32_t getJoltBodyIndex() const override { return joltBodyID.GetIndex(); } \
    [[nodiscard]] JPH::BodyID getBodyID() const override { return joltBodyID; } \
\
protected: \
    void syncPositionAndRotation(); \
    /* Mass, inertia and allowed axes in one Jolt call. Run after anything */ \
    /* that resets them: mass / constraint changes and SetShape(..., true). */ \
    void applyMassProperties(); \
\
    JPH::BodyInterface& joltBodyInterface; \
    JPH::PhysicsSystem& joltPhysicsSystem; \
    JPH::BodyID         joltBodyID; \
\
    SVector3    internalPosition        = {}; \
    SQuaternion internalRotation        = {}; \
    SVector3    internalLinearVelocity  = {}; \
    SVector3    internalAngularVelocity = {}; \
\
    bool  moveAllowed[3]   = { true, true, true }; \
    bool  rotateAllowed[3] = { true, true, true }; \
    float bodyMass         = 0.0f;  /* 0: the shape's own (density) mass */ \
    bool  warnedAllLocked  = false;

#define INIT_BASE_COLLISION_BODY(bodyInterface, physicsSystem, bodyId) \
    joltBodyInterface(bodyInterface), \
    joltPhysicsSystem(physicsSystem), \
    joltBodyID(bodyId)

#define IMPLEMENT_BASE_COLLISION_BODY(ClassName) \
void ClassName::syncPositionAndRotation() \
{ \
    if (!isValidBody()) \
        return; \
    JPH::RVec3 jphPosition; \
    JPH::RVec3 jphLinearVelocity; \
    JPH::RVec3 jphAngularVelocity; \
    JPH::Quat  jphRotation; \
    joltBodyInterface.GetPositionAndRotation(joltBodyID, jphPosition, jphRotation); \
    joltBodyInterface.GetLinearAndAngularVelocity(joltBodyID, jphLinearVelocity, jphAngularVelocity); \
    internalPosition        = { jphPosition.GetX(),        jphPosition.GetY(),        jphPosition.GetZ() }; \
    internalRotation        = { jphRotation.GetW(),         jphRotation.GetX(),         jphRotation.GetY(),         jphRotation.GetZ() }; \
    internalLinearVelocity  = { jphLinearVelocity.GetX(),  jphLinearVelocity.GetY(),  jphLinearVelocity.GetZ() }; \
    internalAngularVelocity = { jphAngularVelocity.GetX(), jphAngularVelocity.GetY(), jphAngularVelocity.GetZ() }; \
} \
void ClassName::physicsTick(const float& fixedDeltaTime) \
{ \
    if (!isValidBody()) \
        return; \
    /* Axis locks are Jolt allowed-DOFs (applyMassProperties) - the solver */ \
    /* honours them inside the step, so nothing to clamp here. */ \
    syncPositionAndRotation(); \
} \
void ClassName::setBodyType(const ECollisionBodyType& type) \
{ \
    if (!isValidBody()) { \
        MERROR(#ClassName "::setBodyType - called on an invalid body"); \
        return; \
    } \
    JPH::EMotionType motionType; \
    switch (type) { \
    case ECollisionBodyType::StaticBody:    motionType = JPH::EMotionType::Static;    break; \
    case ECollisionBodyType::DynamicBody:   motionType = JPH::EMotionType::Dynamic;   break; \
    case ECollisionBodyType::KinematicBody: motionType = JPH::EMotionType::Kinematic; break; \
    default:                                motionType = JPH::EMotionType::Static;    break; \
    } \
    joltBodyInterface.SetMotionType(joltBodyID, motionType, JPH::EActivation::Activate); \
    applyMassProperties(); \
} \
void ClassName::enableGravity(const bool& enable) \
{ \
    if (!isValidBody()) { \
        return; \
    } \
    joltBodyInterface.SetGravityFactor(joltBodyID, enable ? 1.0f : 0.0f); \
} \
void ClassName::setGravity(const float& gravity) \
{ \
    if (!isValidBody()) { \
        return; \
    } \
    joltBodyInterface.SetGravityFactor(joltBodyID, gravity); \
} \
void ClassName::setMass(const float& mass) \
{ \
    if (mass <= 0.0f) { \
        return; \
    } \
    bodyMass = mass; \
    applyMassProperties(); \
} \
void ClassName::applyMassProperties() \
{ \
    if (!isValidBody()) { \
        return; \
    } \
    JPH::BodyLockWrite lock(joltPhysicsSystem.GetBodyLockInterface(), joltBodyID); \
    if (!lock.Succeeded()) { \
        return; \
    } \
    JPH::Body& body = lock.GetBody(); \
    /* Static has no motion; kinematic follows moveKinematic - mass and */ \
    /* axis locks only mean something for dynamic bodies. */ \
    JPH::MotionProperties* mp = body.GetMotionPropertiesUnchecked(); \
    if (!mp || !body.IsDynamic()) { \
        return; \
    } \
    uint32_t dofs = 0; \
    if (moveAllowed[0])   dofs |= uint32_t(JPH::EAllowedDOFs::TranslationX); \
    if (moveAllowed[1])   dofs |= uint32_t(JPH::EAllowedDOFs::TranslationY); \
    if (moveAllowed[2])   dofs |= uint32_t(JPH::EAllowedDOFs::TranslationZ); \
    if (rotateAllowed[0]) dofs |= uint32_t(JPH::EAllowedDOFs::RotationX); \
    if (rotateAllowed[1]) dofs |= uint32_t(JPH::EAllowedDOFs::RotationY); \
    if (rotateAllowed[2]) dofs |= uint32_t(JPH::EAllowedDOFs::RotationZ); \
    if (dofs == 0) { \
        /* Jolt can't run a dynamic body with no free axis (EAllowedDOFs::None). */ \
        if (!warnedAllLocked) { \
            warnedAllLocked = true; \
            MWARN(#ClassName ": every axis is frozen - use a static or kinematic body. Keeping the previous constraints."); \
        } \
        return; \
    } \
    warnedAllLocked = false; \
    JPH::MassProperties props = body.GetShape()->GetMassProperties(); \
    if (bodyMass > 0.0f && props.mMass > 0.0f) { \
        props.ScaleToMass(bodyMass);   /* mass and inertia together */ \
    } \
    mp->SetMassProperties(static_cast<JPH::EAllowedDOFs>(dofs), props); \
    /* Drop velocity already on a newly locked axis. */ \
    mp->SetLinearVelocity(mp->GetLinearVelocity()); \
    mp->SetAngularVelocity(mp->GetAngularVelocity()); \
} \
void ClassName::setMovementConstraints(bool x, bool y, bool z) \
{ \
    moveAllowed[0] = x; \
    moveAllowed[1] = y; \
    moveAllowed[2] = z; \
    applyMassProperties(); \
} \
void ClassName::setRotationConstraints(bool x, bool y, bool z) \
{ \
    rotateAllowed[0] = x; \
    rotateAllowed[1] = y; \
    rotateAllowed[2] = z; \
    applyMassProperties(); \
} \
void ClassName::setIsSensor(const bool sensor) \
{ \
    if (!isValidBody()) { \
        MERROR(#ClassName "::setIsSensor - called on an invalid body"); \
        return; \
    } \
    JPH::BodyLockWrite lock(joltPhysicsSystem.GetBodyLockInterface(), joltBodyID); \
    if (!lock.Succeeded()) { \
        MERROR(#ClassName "::setIsSensor - failed to acquire write lock"); \
        return; \
    } \
    lock.GetBody().SetIsSensor(sensor); \
} \
void ClassName::setLinearDamping(const float drag) \
{ \
    if (!isValidBody()) { \
        MERROR(#ClassName "::setLinearDamping - called on an invalid body"); \
        return; \
    } \
    if (drag < 0.0f) { \
        return; \
    } \
    JPH::BodyLockWrite lock(joltPhysicsSystem.GetBodyLockInterface(), joltBodyID); \
    if (!lock.Succeeded()) { \
        return; \
    } \
    JPH::MotionProperties* mp = lock.GetBody().GetMotionPropertiesUnchecked(); \
    if (!mp) { \
        return; \
    } \
    mp->SetLinearDamping(drag); \
} \
float ClassName::getLinearDamping() const \
{ \
    if (!isValidBody()) return 0.0f; \
    JPH::BodyLockRead lock(joltPhysicsSystem.GetBodyLockInterface(), joltBodyID); \
    if (!lock.Succeeded()) return 0.0f; \
    const JPH::MotionProperties* mp = lock.GetBody().GetMotionPropertiesUnchecked(); \
    if (!mp) return 0.0f; \
    return mp->GetLinearDamping(); \
} \
float ClassName::getAngularDamping() const \
{ \
    if (!isValidBody()) return 0.0f; \
    JPH::BodyLockRead lock(joltPhysicsSystem.GetBodyLockInterface(), joltBodyID); \
    if (!lock.Succeeded()) return 0.0f; \
    const JPH::MotionProperties* mp = lock.GetBody().GetMotionPropertiesUnchecked(); \
    if (!mp) return 0.0f; \
    return mp->GetAngularDamping(); \
} \
void ClassName::setAngularDamping(const float drag) \
{ \
    if (!isValidBody()) { \
        MERROR(#ClassName "::setAngularDamping - called on an invalid body"); \
        return; \
    } \
    if (drag < 0.0f) { \
        return; \
    } \
    JPH::BodyLockWrite lock(joltPhysicsSystem.GetBodyLockInterface(), joltBodyID); \
    if (!lock.Succeeded()) { \
        return; \
    } \
    JPH::MotionProperties* mp = lock.GetBody().GetMotionPropertiesUnchecked(); \
    if (!mp) { \
        return; \
    } \
    mp->SetAngularDamping(drag); \
} \
void ClassName::setLinearVelocity(const SVector3& linearVelocity) \
{ \
    if (!isValidBody()) return; \
    const JPH::Vec3 vel(linearVelocity.x, linearVelocity.y, linearVelocity.z); \
    joltBodyInterface.SetLinearVelocity(joltBodyID, vel); \
} \
void ClassName::setAngularVelocity(const SVector3& angularVelocity) \
{ \
    if (!isValidBody()) return; \
    const JPH::Vec3 vel(angularVelocity.x, angularVelocity.y, angularVelocity.z); \
    joltBodyInterface.SetAngularVelocity(joltBodyID, vel); \
} \
void ClassName::setPositionAndRotation(const SVector3& position, const SQuaternion& rotation) \
{ \
    if (!isValidBody()) { \
        MERROR(#ClassName "::setPositionAndRotation - called on an invalid body"); \
        return; \
    } \
    const JPH::RVec3 jphPos(position.x, position.y, position.z); \
    const JPH::Quat  jphRot(rotation.x, rotation.y, rotation.z, rotation.w); \
    joltBodyInterface.SetPositionAndRotation(joltBodyID, jphPos, jphRot, JPH::EActivation::Activate); \
} \
void ClassName::moveKinematic(const SVector3& position, const SQuaternion& rotation, float deltaTime) \
{ \
    if (!isValidBody() || deltaTime <= 0.0f) return; \
    if (joltBodyInterface.GetMotionType(joltBodyID) != JPH::EMotionType::Kinematic) return; \
    const JPH::RVec3 jphPos(position.x, position.y, position.z); \
    const JPH::Quat  jphRot = JPH::Quat(rotation.x, rotation.y, rotation.z, rotation.w).Normalized(); \
    joltBodyInterface.MoveKinematic(joltBodyID, jphPos, jphRot, deltaTime); \
} \
SVector3 ClassName::getCenterOfMass() const \
{ \
    if (!isValidBody()) return {}; \
    const JPH::RVec3 com = joltBodyInterface.GetCenterOfMassPosition(joltBodyID); \
    return { com.GetX(), com.GetY(), com.GetZ() }; \
} \
void ClassName::applyForce(const SVector3& force, EForceMode mode) \
{ \
    if (!isValidBody()) return; \
    if (joltBodyInterface.GetMotionType(joltBodyID) == JPH::EMotionType::Static) \
    { \
        MWARN(SString::format("{0}::applyForce — called on a Static body; force has no effect", #ClassName)); \
        return; \
    } \
    const JPH::Vec3 jphForce(force.x, force.y, force.z); \
    switch (mode) \
    { \
    case EForceMode::Force: \
        joltBodyInterface.AddForce(joltBodyID, jphForce); \
        break; \
    case EForceMode::Impulse: \
        joltBodyInterface.AddImpulse(joltBodyID, jphForce); \
        break; \
    case EForceMode::Acceleration: \
    { \
        float invMass = 0.0f; \
        { \
            JPH::BodyLockRead lock(joltPhysicsSystem.GetBodyLockInterface(), joltBodyID); \
            if (!lock.Succeeded()) return; \
            const JPH::MotionProperties* mp = lock.GetBody().GetMotionPropertiesUnchecked(); \
            if (!mp) return; \
            invMass = mp->GetInverseMass(); \
        } \
        if (invMass <= 0.0f) return; \
        joltBodyInterface.AddForce(joltBodyID, jphForce * (1.0f / invMass)); \
        break; \
    } \
    case EForceMode::VelocityChange: \
        joltBodyInterface.AddLinearVelocity(joltBodyID, jphForce); \
        break; \
    } \
} \
void ClassName::applyForceAtPosition(const SVector3& force, const SVector3& worldPoint, EForceMode mode) \
{ \
    if (!isValidBody()) return; \
    if (joltBodyInterface.GetMotionType(joltBodyID) == JPH::EMotionType::Static) \
    { \
        MWARN(SString::format("{0}::applyForceAtPosition — called on a Static body; force has no effect", #ClassName)); \
        return; \
    } \
    const JPH::Vec3  jphForce(force.x, force.y, force.z); \
    const JPH::RVec3 jphPoint(worldPoint.x, worldPoint.y, worldPoint.z); \
    switch (mode) \
    { \
    case EForceMode::Force: \
        joltBodyInterface.AddForce(joltBodyID, jphForce, jphPoint); \
        break; \
    case EForceMode::Impulse: \
        joltBodyInterface.AddImpulse(joltBodyID, jphForce, jphPoint); \
        break; \
    case EForceMode::Acceleration: \
    { \
        float invMass = 0.0f; \
        { \
            JPH::BodyLockRead lock(joltPhysicsSystem.GetBodyLockInterface(), joltBodyID); \
            if (!lock.Succeeded()) return; \
            const JPH::MotionProperties* mp = lock.GetBody().GetMotionPropertiesUnchecked(); \
            if (!mp) return; \
            invMass = mp->GetInverseMass(); \
        } \
        if (invMass <= 0.0f) return; \
        joltBodyInterface.AddForce(joltBodyID, jphForce * (1.0f / invMass), jphPoint); \
        break; \
    } \
    case EForceMode::VelocityChange: \
        MWARN(SString::format("{0}::applyForceAtPosition — VelocityChange has no point-of-application variant in Jolt; falling back to Impulse at the given point", #ClassName)); \
        joltBodyInterface.AddImpulse(joltBodyID, jphForce, jphPoint); \
        break; \
    } \
} \
void ClassName::applyTorque(const SVector3& torque, EForceMode mode) \
{ \
    if (!isValidBody()) return; \
    if (joltBodyInterface.GetMotionType(joltBodyID) == JPH::EMotionType::Static) \
    { \
        MWARN(SString::format("{0}::applyTorque — called on a Static body; torque has no effect", #ClassName)); \
        return; \
    } \
    const JPH::Vec3 jphTorque(torque.x, torque.y, torque.z); \
    switch (mode) \
    { \
    case EForceMode::Force: \
        joltBodyInterface.AddTorque(joltBodyID, jphTorque); \
        break; \
    case EForceMode::Impulse: \
        joltBodyInterface.AddAngularImpulse(joltBodyID, jphTorque); \
        break; \
    case EForceMode::Acceleration: \
    { \
        float invMass = 0.0f; \
        { \
            JPH::BodyLockRead lock(joltPhysicsSystem.GetBodyLockInterface(), joltBodyID); \
            if (!lock.Succeeded()) return; \
            const JPH::MotionProperties* mp = lock.GetBody().GetMotionPropertiesUnchecked(); \
            if (!mp) return; \
            invMass = mp->GetInverseMass(); \
        } \
        if (invMass <= 0.0f) return; \
        joltBodyInterface.AddTorque(joltBodyID, jphTorque * (1.0f / invMass)); \
        break; \
    } \
    case EForceMode::VelocityChange: \
    { \
        const JPH::Vec3 current = joltBodyInterface.GetAngularVelocity(joltBodyID); \
        joltBodyInterface.SetAngularVelocity(joltBodyID, current + jphTorque); \
        break; \
    } \
    } \
}

#endif // JOLT_BASE_COLLISION_MACROS_H