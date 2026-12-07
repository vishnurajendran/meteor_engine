//
// Created by ssj5v on 20-04-2026.
//

#ifndef ENGINE_SETTINGS_H
#define ENGINE_SETTINGS_H

#include "core/object/object.h"
#include "data/serialized_class_base.h"
#include "core/utils/field_engine_types.h"

// How game UI (RmlUi) scales with the screen. UI is designed at the reference
// resolution; values written in `dp` are multiplied by the ratio below, `px`
// values are not.
enum class EUIScaleMode : int
{
    ConstantPixelSize = 0,   // ratio 1: dp == px at every screen size
    MatchWidth        = 1,   // screen width  / reference width
    MatchHeight       = 2,   // screen height / reference height
    Shrink            = 3,   // the smaller of the two: the whole reference layout always fits
    Expand            = 4,   // the larger of the two: the layout fills the screen, may overflow
};

class MEngineSettings : public SerializedClassBase, public MObject {
    DEFINE_OBJECT_SUBCLASS(MEngineSettings);

    // Window and presentation
    DECLARE_FIELD(resX, int, 800);
    DECLARE_FIELD(resY, int, 600);
    DECLARE_FIELD(fps, int, 60);

    // Shadow
    DECLARE_FIELD(shadowResolution, int, 4096);

    // Physics
    DECLARE_FIELD(maxPhysicsTempAllocSize, int, 1024 * 1024 * 10);
    DECLARE_FIELD(physicsTickRate, float, 60.0f);
    DECLARE_FIELD(maxPhysicsBodies, int, 1024);
    DECLARE_FIELD(numPhysicsBodyMutexes, int, 0); // no-limit
    DECLARE_FIELD(maxPhysicsBodyPairs, int, 1024);
    DECLARE_FIELD(maxPhysicsContactConstraints, int, 1024);
    // Gravity is a project setting: MPhysicsSettings::gravity.

    // Asset eviction (MAssetManager::evictUnusedAssets). Read every check, so
    // edits apply without a restart. A lazy asset is unloaded when no handle
    // or asset reference holds it and it hasn't been used for the idle time.
    DECLARE_FIELD(assetEvictionEnabled, bool, true);
    DECLARE_FIELD(assetEvictionInterval, float, 30.0f);   // seconds between checks
    DECLARE_FIELD(assetEvictionIdleTime, float, 60.0f);   // seconds unused before an asset may go
    // Only evict while loaded lazy assets take more than this (MB), coldest
    // first, down to the budget. Textures used through materials are kept
    // alive by being drawn, not held, so an off-screen one can go: the budget
    // stops that churn while memory is plentiful. 0: evict every unused asset
    // as soon as it has been idle long enough.
    DECLARE_FIELD(assetMemoryBudgetMB, int, 4096);

    // UI scaling (Project Settings > UI). Applied live, see MViewport::computeDpRatio.
    DECLARE_FIELD(uiScaleMode, EUIScaleMode, EUIScaleMode::ConstantPixelSize);
    DECLARE_FIELD(uiReferenceWidth, int, 1920);
    DECLARE_FIELD(uiReferenceHeight, int, 1080);
};



#endif //ENGINE_SETTINGS_H
