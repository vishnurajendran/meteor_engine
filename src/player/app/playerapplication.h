//
// Created by Vishnu Rajendran on 2024-09-24.
//
#pragma once

#ifndef METEOR_ENGINE_PLAYERAPPLICATION_H
#define METEOR_ENGINE_PLAYERAPPLICATION_H
#include <memory>

#include "core/utils/delegate.h"

#include "core/application/application.h"
#include "core/object/objectpointer.h"
#include "core/window/simple/windowing.h"


class IPhysicsEngineSubsystem;
class MPackagedAssetManager;
class MViewport;
class MWindowViewportHost;
enum EPlayerApplicationState
{
    Playing,
    Paused
};

class MPlayerApplication : public MApplication {
public:
    // application is always in play-state
    [[nodiscard]] bool isSimulating() const override { return true; };
    [[nodiscard]] bool isPlaying() const override { return playerState == EPlayerApplicationState::Playing; }
    [[nodiscard]] bool isPaused() const override { return playerState == EPlayerApplicationState::Paused; };
    [[nodiscard]] SString getEngineSettingsPath() const override { return "PlayerSettings.xml"; }

    void pause(const bool& pause) override;

private:
    DEFINE_OBJECT_SUBCLASS(MPlayerApplication)

private:
    // `package` is null when running from a project folder.
    void registerSubsystems(const std::shared_ptr<MPackagedAssetManager>& package);
    // Published game: the manifest's startup scene. Development: the
    // project's .mtproj startup scene.
    void loadStartupScene(const MPackagedAssetManager* package);
    // The game UI's viewport: the window, its input and cursor.
    void createUIViewport();
    // Window mouse events -> the input subsystem (SInput's mouse queries).
    void subscribeMouseInput();
    // Window resizes -> the render pipeline's buffers.
    void subscribeWindowResize();

public:
    MPlayerApplication();
    void initialise() override;
    void run() override;
    float getPhysicsStep() const;
    void tickPhysics(float deltaTime);
    void cleanup() override;
    [[nodiscard]] bool isRunning() const override;

private:
    EPlayerApplicationState playerState = EPlayerApplicationState::Playing;
    MObjectPtr<MWindow> window = nullptr;
    IRenderPipelineManagerSubsystem* pipelineManager= nullptr;
    IPhysicsEngineSubsystem* physicsEngineRef = nullptr;
    float physicsAccumulator = 0.0f;
    MSceneManager* sceneManagerRef = nullptr;

    std::unique_ptr<MWindowViewportHost> uiViewportHost;
    MViewport* uiViewport = nullptr;
    SScopedCallbackDelegateHandle windowEventSubscription;
    SScopedCallbackDelegateHandle mouseInputSubscription;
    SScopedCallbackDelegateHandle windowResizedSubscription;
};
#endif //METEOR_ENGINE_PLAYERAPPLICATION_H
