//
// Created by ssj5v on 21-05-2026.
//

#ifndef CONTACT_LISTENER_H
#define CONTACT_LISTENER_H

#include <Jolt/Jolt.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <mutex>
#include <shared_mutex>
#include <unordered_map>
#include <unordered_set>
#include <vector>


#include "core/engine/physics/callback/physics_callback_reciever.h"
#include "core/engine/physics/data/collision_data.h"

// A single contact event queued during physicsSystem.Update() and dispatched
// on the main thread by MJoltPhysicsEngine::tick() after Update() returns.
struct SPendingContactEvent
{
    enum class EType
    {
        CollisionStart, CollisionStay, CollisionEnd,
        TriggerStart,   TriggerStay,   TriggerEnd
    };

    EType                     type;
    IPhysicsCallbackReceiver* receiver = nullptr;
    SCollisionData            collisionData;   // valid for Collision* events
    SOverlapData              overlapData;     // valid for Trigger* events
};

class MContactListener : public JPH::ContactListener
{
public:
    // Called by MJoltPhysicsEngine::init() once the registry is live.
    // Raw pointers are safe here — the engine owns the registry and outlives the listener.
    void init(const std::unordered_map<uint32_t, IPhysicsCallbackReceiver*>* reg,
              std::shared_mutex* regMutex)
    {
        receiverRegistry      = reg;
        receiverRegistryMutex = regMutex;
    }

    // -----------------------------------------------------------------------
    // JPH::ContactListener overrides — called from Jolt worker threads
    // -----------------------------------------------------------------------

    JPH::ValidateResult OnContactValidate(const JPH::Body&, const JPH::Body&,
                                          JPH::RVec3Arg,
                                          const JPH::CollideShapeResult&) override
    {
        return JPH::ValidateResult::AcceptAllContactsForThisBodyPair;
    }

    void OnContactAdded(const JPH::Body& inBody1, const JPH::Body& inBody2,
                        const JPH::ContactManifold& inManifold,
                        JPH::ContactSettings&) override
    {
        // Jolt reports contacts per sub-shape pair (one per mesh triangle or
        // compound child), but events are per body pair: Start only for the
        // pair's first sub-shape contact, otherwise it's a Stay.
        const uint64_t key = makePairKey(inBody1.GetID(), inBody2.GetID());
        bool first     = false;
        bool isTrigger = false;
        bool sendStay  = false;
        {
            std::lock_guard lock(stateMutex);
            SPairState& state = activePairs[key];
            // A dormant pair (its body slept) waking up is a continuation, not a Start.
            first = state.contactCount++ == 0 && !state.dormant;
            state.dormant = false;
            state.body1   = inBody1.GetID();
            state.body2   = inBody2.GetID();
            if (first)
                state.isTrigger = inBody1.IsSensor() || inBody2.IsSensor();
            isTrigger = state.isTrigger;
            sendStay  = markStayed(key, state);   // Start counts as this step's Stay
        }

        if (first)
            queueContact(inBody1, inBody2, inManifold, isTrigger,
                         isTrigger ? SPendingContactEvent::EType::TriggerStart
                                   : SPendingContactEvent::EType::CollisionStart);
        else if (sendStay)
            queueContact(inBody1, inBody2, inManifold, isTrigger,
                         isTrigger ? SPendingContactEvent::EType::TriggerStay
                                   : SPendingContactEvent::EType::CollisionStay);
    }

    void OnContactPersisted(const JPH::Body& inBody1, const JPH::Body& inBody2,
                            const JPH::ContactManifold& inManifold,
                            JPH::ContactSettings&) override
    {
        // One Stay per body pair per step, however many sub-shapes touch.
        const uint64_t key = makePairKey(inBody1.GetID(), inBody2.GetID());
        bool isTrigger = false;
        {
            std::lock_guard lock(stateMutex);
            const auto it = activePairs.find(key);
            if (it == activePairs.end()) return;   // never started - nothing to continue
            if (!markStayed(key, it->second)) return;
            isTrigger = it->second.isTrigger;
        }
        queueContact(inBody1, inBody2, inManifold, isTrigger,
                     isTrigger ? SPendingContactEvent::EType::TriggerStay
                               : SPendingContactEvent::EType::CollisionStay);
    }

    void OnContactRemoved(const JPH::SubShapeIDPair& inSubShapePair) override
    {
        // Bodies are locked here, and Jolt also calls this when a body merely
        // falls asleep. Decide after Update (resolveRemovals), when the bodies
        // can be inspected.
        std::lock_guard lock(stateMutex);
        removedThisStep.push_back(inSubShapePair);
    }

    // -----------------------------------------------------------------------
    // Called by MJoltPhysicsEngine::tick() on the main thread after Update(),
    // before drainPendingEvents. Turns this step's removals into End events -
    // except for bodies that only went to sleep: a body resting on the floor
    // (or inside a trigger) is still touching it. Such pairs stay "dormant"
    // and end only if the body wakes up somewhere else.
    // -----------------------------------------------------------------------

    void resolveRemovals(const JPH::BodyInterface& bodies)
    {
        std::vector<JPH::SubShapeIDPair> removed;
        {
            std::lock_guard lock(stateMutex);
            removed.swap(removedThisStep);
        }

        for (const JPH::SubShapeIDPair& pair : removed)
        {
            const uint64_t key = makePairKey(pair.GetBody1ID(), pair.GetBody2ID());
            const bool asleep  = isRestingPair(bodies, pair.GetBody1ID(), pair.GetBody2ID());
            bool ended = false;
            bool wasTrigger = false;
            {
                std::lock_guard lock(stateMutex);
                const auto it = activePairs.find(key);
                if (it == activePairs.end()) continue;
                if (--it->second.contactCount > 0) continue;   // other sub-shapes still touch
                if (asleep)
                {
                    it->second.dormant = true;                // keep it; no End
                    continue;
                }
                wasTrigger = it->second.isTrigger;
                activePairs.erase(it);
                ended = true;
            }
            if (ended)
                queueEnd(pair.GetBody1ID(), pair.GetBody2ID(), wasTrigger);
        }

        // Dormant pairs whose bodies are awake again but were not re-detected
        // this step have separated (or a body was destroyed).
        std::vector<std::pair<uint64_t, SPairState>> dormant;
        {
            std::lock_guard lock(stateMutex);
            for (const auto& [key, state] : activePairs)
                if (state.dormant && state.contactCount == 0)
                    dormant.emplace_back(key, state);
        }
        for (const auto& [key, state] : dormant)
        {
            if (isRestingPair(bodies, state.body1, state.body2)) continue;
            {
                std::lock_guard lock(stateMutex);
                const auto it = activePairs.find(key);
                if (it == activePairs.end() || !it->second.dormant || it->second.contactCount > 0) continue;
                activePairs.erase(it);
            }
            queueEnd(state.body1, state.body2, state.isTrigger);
        }
    }

    // -----------------------------------------------------------------------
    // Called by MJoltPhysicsEngine::tick() on the main thread after Update()
    // -----------------------------------------------------------------------

    void drainPendingEvents(std::vector<SPendingContactEvent>& out)
    {
        std::lock_guard lock(stateMutex);
        out = std::move(pendingEvents);
        pendingEvents.clear();

        // A new step: every pair may send one Stay again.
        for (const uint64_t key : stayedPairs)
            if (const auto it = activePairs.find(key); it != activePairs.end())
                it->second.stayedThisStep = false;
        stayedPairs.clear();
    }

private:
    // -----------------------------------------------------------------------
    // Helpers
    // -----------------------------------------------------------------------

    IPhysicsCallbackReceiver* lookupReceiver(uint32_t bodyIndex) const
    {
        if (!receiverRegistry) return nullptr;
        std::shared_lock lock(*receiverRegistryMutex);
        const auto it = receiverRegistry->find(bodyIndex);
        return (it != receiverRegistry->end()) ? it->second : nullptr;
    }

    // Order-independent key for a body pair — prevents duplicate entries for
    // (A,B) vs (B,A).
    static uint64_t makePairKey(JPH::BodyID id1, JPH::BodyID id2)
    {
        uint32_t a = id1.GetIndex();
        uint32_t b = id2.GetIndex();
        if (a > b) std::swap(a, b);
        return (static_cast<uint64_t>(a) << 32) | b;
    }

    // Per body pair (see makePairKey), while any of its sub-shapes touch.
    struct SPairState
    {
        int  contactCount   = 0;      // touching sub-shape pairs
        bool isTrigger      = false;  // decided when the pair starts
        bool stayedThisStep = false;  // Start / Stay already queued this step
        bool dormant        = false;  // contacts dropped because a body slept
        JPH::BodyID body1;
        JPH::BodyID body2;
    };

    // Both bodies still exist and neither is moving (static, or asleep).
    static bool isRestingPair(const JPH::BodyInterface& bodies, JPH::BodyID id1, JPH::BodyID id2)
    {
        auto resting = [&bodies](JPH::BodyID id)
        {
            if (id.IsInvalid() || !bodies.IsAdded(id)) return false;   // gone: the contact really ended
            return bodies.GetMotionType(id) == JPH::EMotionType::Static || !bodies.IsActive(id);
        };
        return resting(id1) && resting(id2);
    }

    void queueEnd(JPH::BodyID id1, JPH::BodyID id2, bool wasTrigger)
    {
        IPhysicsCallbackReceiver* recv1 = lookupReceiver(id1.GetIndex());
        IPhysicsCallbackReceiver* recv2 = lookupReceiver(id2.GetIndex());

        auto send = [this, wasTrigger](IPhysicsCallbackReceiver* self, IPhysicsCallbackReceiver* other)
        {
            if (!self) return;
            if (wasTrigger)
            {
                if (!self->wantsTriggerEvents()) return;
                SOverlapData d;
                d.thisEntity  = self->getEntity();
                d.otherEntity = other ? other->getEntity() : nullptr;
                pushEvent({ SPendingContactEvent::EType::TriggerEnd, self, {}, d });
            }
            else
            {
                if (!self->wantsCollisionEvents()) return;
                SCollisionData d;
                d.thisEntity  = self->getEntity();
                d.otherEntity = other ? other->getEntity() : nullptr;
                pushEvent({ SPendingContactEvent::EType::CollisionEnd, self, d, {} });
            }
        };
        send(recv1, recv2);
        send(recv2, recv1);
    }

    // Caller holds stateMutex. True the first time per step.
    bool markStayed(uint64_t key, SPairState& state)
    {
        if (state.stayedThisStep) return false;
        state.stayedThisStep = true;
        stayedPairs.push_back(key);
        return true;
    }

    void queueContact(const JPH::Body& body1, const JPH::Body& body2,
                      const JPH::ContactManifold& manifold, bool isTrigger,
                      SPendingContactEvent::EType type)
    {
        if (isTrigger) queueTriggerContact(body1, body2, manifold, type);
        else           queueCollisionContact(body1, body2, manifold, type);
    }

    void queueCollisionContact(const JPH::Body& body1, const JPH::Body& body2,
                               const JPH::ContactManifold& manifold,
                               SPendingContactEvent::EType type)
    {
        IPhysicsCallbackReceiver* recv1 = lookupReceiver(body1.GetID().GetIndex());
        IPhysicsCallbackReceiver* recv2 = lookupReceiver(body2.GetID().GetIndex());

        // Only receivers that opted in get an event. Checked first, so a
        // contact nobody listens to is never built or queued.
        const bool send1 = recv1 && recv1->wantsCollisionEvents();
        const bool send2 = recv2 && recv2->wantsCollisionEvents();
        if (!send1 && !send2) return;

        // Jolt: mWorldSpaceNormal is the direction to push body2 out, i.e. it
        // points from body1 toward body2. SCollisionData wants "from the other
        // body toward this body", so body1 gets it negated, body2 as is.
        const JPH::Vec3 n = manifold.mWorldSpaceNormal;

        const bool hasContacts = manifold.mRelativeContactPointsOn1.size() > 0;

        if (send1)
        {
            SCollisionData d;
            d.thisEntity    = recv1->getEntity();
            d.otherEntity   = recv2 ? recv2->getEntity() : nullptr;
            d.contactNormal = { -n.GetX(), -n.GetY(), -n.GetZ() };
            d.penetration   = manifold.mPenetrationDepth;
            if (hasContacts)
            {
                JPH::Vec3 cp = manifold.GetWorldSpaceContactPointOn1(0);
                d.contactPoint = { cp.GetX(), cp.GetY(), cp.GetZ() };
            }
            pushEvent({ type, recv1, d, {} });
        }

        if (send2)
        {
            SCollisionData d;
            d.thisEntity    = recv2->getEntity();
            d.otherEntity   = recv1 ? recv1->getEntity() : nullptr;
            d.contactNormal = { n.GetX(), n.GetY(), n.GetZ() };
            d.penetration   = manifold.mPenetrationDepth;
            if (hasContacts)
            {
                JPH::Vec3 cp = manifold.GetWorldSpaceContactPointOn2(0);
                d.contactPoint = { cp.GetX(), cp.GetY(), cp.GetZ() };
            }
            pushEvent({ type, recv2, d, {} });
        }
    }

    void queueTriggerContact(const JPH::Body& body1, const JPH::Body& body2,
                             const JPH::ContactManifold& manifold,
                             SPendingContactEvent::EType type)
    {
        IPhysicsCallbackReceiver* recv1 = lookupReceiver(body1.GetID().GetIndex());
        IPhysicsCallbackReceiver* recv2 = lookupReceiver(body2.GetID().GetIndex());

        const bool send1 = recv1 && recv1->wantsTriggerEvents();
        const bool send2 = recv2 && recv2->wantsTriggerEvents();
        if (!send1 && !send2) return;

        const bool hasContacts = manifold.mRelativeContactPointsOn1.size() > 0;

        if (send1)
        {
            SOverlapData d;
            d.thisEntity  = recv1->getEntity();
            d.otherEntity = recv2 ? recv2->getEntity() : nullptr;
            if (hasContacts)
            {
                JPH::Vec3 cp = manifold.GetWorldSpaceContactPointOn1(0);
                d.overlapPoint = { cp.GetX(), cp.GetY(), cp.GetZ() };
            }
            pushEvent({ type, recv1, {}, d });
        }

        if (send2)
        {
            SOverlapData d;
            d.thisEntity  = recv2->getEntity();
            d.otherEntity = recv1 ? recv1->getEntity() : nullptr;
            if (hasContacts)
            {
                JPH::Vec3 cp = manifold.GetWorldSpaceContactPointOn2(0);
                d.overlapPoint = { cp.GetX(), cp.GetY(), cp.GetZ() };
            }
            pushEvent({ type, recv2, {}, d });
        }
    }

    void pushEvent(SPendingContactEvent event)
    {
        std::lock_guard lock(stateMutex);
        pendingEvents.push_back(std::move(event));
    }

private:
    // Provided by the engine after construction — not owned here.
    const std::unordered_map<uint32_t, IPhysicsCallbackReceiver*>* receiverRegistry      = nullptr;
    std::shared_mutex*                                              receiverRegistryMutex = nullptr;

    // Single mutex covers both the event queue and the trigger pair set.
    // Separating them would require a lock-ordering discipline to avoid deadlocks.
    std::mutex stateMutex;

    std::vector<SPendingContactEvent>        pendingEvents;   // drained each tick
    std::unordered_map<uint64_t, SPairState> activePairs;     // body pairs in contact
    std::vector<uint64_t>                    stayedPairs;     // pairs to reset at the next drain
    std::vector<JPH::SubShapeIDPair>         removedThisStep; // resolved after Update (resolveRemovals)
};

#endif //CONTACT_LISTENER_H