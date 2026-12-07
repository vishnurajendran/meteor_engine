//
// Created by Vishnu Rajendran on 2024-09-24.
//

#pragma once
#ifndef METEOR_ENGINE_APPLICATION_H
#define METEOR_ENGINE_APPLICATION_H
#include <chrono>
#include <cstdint>

#include "core/default_settings_paths.h"
#include "core/engine/scene/scenemanager.h"
#include "core/graphics/core/render-pipeline/render_pipeline_manager.h"

/// Defines the application for the meteor
SCRIPT_BIND_CLASS()
class MApplication : public MObject {
    DEFINE_OBJECT_SUBCLASS(MApplication)
public:
    MApplication() = default;
    virtual void initialise() { appInst = this; };
    virtual void run() = 0;
    virtual void cleanup() = 0;

    SCRIPT_BIND_FUNC()
    virtual void pause(const bool& pause) = 0;

    [[nodiscard]] virtual SString getEngineSettingsPath() const { return SString::format("{0}{1}", DEFAULT_SETTINGS_PATH, "EngineSettings.xml"); }

    /**
     * this is always true application is closed.
     * DO NOT USE THIS... ITS USED INTERNALLY AND DOES NOT REPRESENT SYSTEM STATE
     * @return true when the app is running.
     */
    [[nodiscard]] virtual bool isRunning() const = 0;

    /**
     * can be false even if simulating is true
     * @return true when application is paused
     */
    SCRIPT_BIND_FUNC()
    [[nodiscard]] virtual bool isPaused() const  = 0;

    /**
     * Playing depicts if the application is actively playing
     * @return true when application is playing, playing can be false even simulation is true
     */
    SCRIPT_BIND_FUNC()
    [[nodiscard]] virtual bool isPlaying() const = 0;

    /**
     * During simulation, scripts, audio and physics are active and running
     * @return true when simulating
     */
    SCRIPT_BIND_FUNC()
    [[nodiscard]] virtual bool isSimulating() const = 0;

    SCRIPT_BIND_FUNC_STATIC()
    static MApplication* getAppInstance() { return appInst; };

    // This frame's delta time (seconds, see startFrame) and its number,
    // counting up from 1. Read by systems that run once per frame but may be
    // called several times in one (MShaderGlobals).
    [[nodiscard]] float    getDeltaTime() const  { return deltaTime; }
    [[nodiscard]] uint64_t getFrameIndex() const { return frameIndex; }

private:
    std::chrono::steady_clock::time_point lastFrameStart;
    bool hasLastFrame = false;

protected:
    // Call first thing every frame. Sets deltaTime to the wall-clock time
    // since the previous frame started - work, frame-limit sleep and vsync
    // included - capped at MAX_DELTA_TIME. 0 on the first frame.
    void startFrame();

    // A frame longer than this (a breakpoint, dragging the window) counts as
    // this long, so the fixed-step physics loop doesn't try to catch up on
    // seconds of simulation at once.
    static constexpr float MAX_DELTA_TIME = 0.25f;

protected:
    float    deltaTime  = 0.0f;   // seconds
    uint64_t frameIndex = 0;      // incremented by startFrame()
    static MApplication* appInst;
};
#endif //METEOR_ENGINE_APPLICATION_H
