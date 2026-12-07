//
// Created by Vishnu Rajendran on 2024-09-24.
//

#include "editorapplication.h"
#include "core/engine_version.h"
#include <cstdlib>
#include <optional>
#include <string>
#include <cstdint>
#include <cmath>
#include <algorithm>
#include "core/utils/meteor_paths.h"

#include <windows.h>

#include "core/default_settings_paths.h"
#include "core/engine/camera/viewmanagement.h"
#include "core/engine/composition/composition_utility.h"
#include "core/engine/input/impl_sfml/sfml_input.h"
#include "core/engine/audio/impl_miniaudio/audio_engine.h"
#include "core/engine/domain/engine_domain_subsystem.h"
#include "core/engine/scripting/lua/lua_script_context.h"
#include "core/engine/engine_statics.h"
#include "core/engine/gizmos/gizmos.h"
#include "core/engine/jobs/job_system.h"
#include "core/engine/animation/animation_subsystem.h"
#include "core/engine/physics/impl/engine/jolt_physics_engine.h"
#include "core/engine/subsystem/subsystem_registry.h"
#include "core/engine/ui/render/ui_render_stage.h"
#include "core/engine/ui/viewport/viewport_subsystem.h"
#include "core/graphics/core/render-pipeline/render_queue.h"
#include "editor/editorassetmanager/editorassetmanager.h"
#include "editor/editorrenderstages/gizmos/gizmo_stage.h"
#include "editor/editorscenemanager/editorscenemanager.h"
#include "editor/editorwindows/registry/editor_subwindow_registry.h"
#include "editor/helper/scene_io.h"
#include "editor/settings/editor_settings.h"
#include "editor/window/imgui/imguiwindow.h"
#include "editor/window/menubar/menubartree.h"
#include "simulation_manager.h"

#include "core/profiling/profiler.h"
#include "core/engine/scripting/lua/lua_scripting_engine.h"
#include "core/engine/scripting/interface/scripting_engine_interface.h"
#include "core/utils/guid.h"
#include "editor/publishing/game_publisher.h"
#include "editor/editor_utils/editor_utility_subsystem.h"
#include "core/memory/mnew.h"

MObject* MEditorApplication::SelectedObject = nullptr;

MEditorApplication::MEditorApplication() : MApplication(){
    name = STR("MeteoriteEditor");
}


void MEditorApplication::run() {
    if(window == nullptr)
        return;

    START_PROFILING_SAMPLE(DefaultProfileKeys::APPLICATION_RUN)

    startFrame();
    window->clear();

    // A scene change a script asked for last frame - before anything ticks.
    if (sceneManagerRef)
        sceneManagerRef->processPendingLoad();

    // Asset eviction: unloads unused lazy assets every few seconds. Here,
    // between frames, so nothing is mid-way through using one.
    if (assetManagerRef)
        assetManagerRef->tick(deltaTime);

    const bool canTickPhysics = physicsEngineRef && physicsEngineRef->canTick();
    const bool canSimulate = simulationState == EEditorSimulationState::Simulating;

    // tick physics.
    if (canSimulate)
    {
        START_PROFILING_SAMPLE(DefaultProfileKeys::APPLICATION_PHYSICS)
        if (simulationState && canTickPhysics)
           tickPhysics(deltaTime);
        STOP_PROFILING_SAMPLE(DefaultProfileKeys::APPLICATION_PHYSICS)
    }

    // tick scene manager
    if (sceneManagerRef)
    {
        START_PROFILING_SAMPLE(DefaultProfileKeys::APPLICATION_SCENE_UPDATE)
        sceneManagerRef->update(deltaTime);
        // Poses and skinning: after every onTick (a playClip there shows this
        // frame), before onLateTick (followers see this frame's bones).
        if (auto* animation = MEngineSubsystemRegistry::getSubsystem<MAnimationSubsystem>())
            animation->update(deltaTime);
        // after every onTick, so followers (cameras) see this frame's poses
        sceneManagerRef->lateUpdate(deltaTime);
        STOP_PROFILING_SAMPLE(DefaultProfileKeys::APPLICATION_SCENE_UPDATE)
    }

    // Game UI: onWidgetTick (after onLateTick, so a HUD shows this frame's
    // final values), then layout. Input reached it at the end of last frame.
    if (auto* ui = MEngineSubsystemRegistry::getSubsystem<MViewportSubsystem>())
        ui->update(deltaTime);

    // While a publish runs, nothing may change the project: file watcher
    // events wait (they are handled once it finishes), and so do script
    // index syncing and script recompiles below.
    const bool publishing = MGamePublisher::isPublishing();

    // tick asset manager
    if (assetManagerRef && !publishing)
        assetManagerRef->tickHotReload();

    // keep VS Code's import() index in step with the project's scripts
    if (!publishing)
        projectManager.syncScriptIndex();

    // Script refresh: whenever a script changes, the editor domain recompiles
    // every script (a frame budget at a time) to report errors before Play.
    // Only while stopped - during play the runtime domain is on top, and the
    // refresh catches up once Stop removes it.
    if (simulationState == EEditorSimulationState::Stopped && !publishing)
    {
        auto* domains = MEngineSubsystemRegistry::getSubsystem<MEngineDomainSubsystem>();
        if (auto* domain = domains ? domains->getCurrentActiveDomain() : nullptr)
            domain->getScriptContext().refreshStep(SCRIPT_REFRESH_BUDGET_MS);
    }

    window->update(deltaTime);

    STOP_PROFILING_SAMPLE(DefaultProfileKeys::APPLICATION_RUN)
}

void MEditorApplication::cleanup() {
    MLOG(STR("[Cleanup] Begin"));

    // Close the scene while every subsystem its entities use is still alive.
    // The scene manager itself is deleted by the subsystem registry.
    if (sceneManagerRef)
        sceneManagerRef->closeActiveScene();
    sceneManagerRef = nullptr;
    MLOG(STR("[Cleanup] Scene closed"));

    MLOG(STR("[Cleanup] Cleaning render pipeline"));
    if (pipelineManager)
        pipelineManager->cleanup();
    MLOG(STR("[Cleanup] Render pipeline cleaned"));

    MLOG(STR("[Cleanup] Cleaning asset manager"));
    if (assetManagerRef)
        assetManagerRef->cleanup();
    MLOG(STR("[Cleanup] Asset manager cleaned"));

    MLOG(STR("[Cleanup] Closing window"));
    if (window != nullptr)
        window->close();
    MLOG(STR("[Cleanup] Window closed"));

    // The layout was saved when the window closed; now drop the windows.
    MEditorSubWindowRegistry::shutdown();
    MLOG(STR("[Cleanup] Editor windows released"));

    window = nullptr;
    MLOG(STR("[Cleanup] Window released"));

    MEngineStatics::saveAll();
    MLOG(STR("[Cleanup] Complete"));
}

void MEditorApplication::registerSubsystems()
{
    // Input - depends on nothing; scripts and shortcuts read it every frame
    MEngineSubsystemRegistry::registerSubsystem<IInputSubsystem, MSfmlInputSubsystem>();

    // Job system — worker threads for MParallel::forEach. Registered early so
    // it is cleaned up (threads joined) after everything that might use it.
    MEngineSubsystemRegistry::registerSubsystem<MJobSystem>();

    // Asset Manager
    assetManagerRef = dynamic_cast<MEditorAssetManager*>(
        MEngineSubsystemRegistry::registerSubsystem<IAssetManagerSubsystem, MEditorAssetManager>());

    // Render pipeline, does not autoInit - we need to delay this.
    pipelineManager =
        MEngineSubsystemRegistry::registerSubsystem<IRenderPipelineManagerSubsystem, MRenderPipelineManager>(false);

    // Cameras - before the scene manager, whose empty scene creates the editor camera
    MEngineSubsystemRegistry::registerSubsystem<MViewManagement>();

    // Audio System
    audioEngineRef = MEngineSubsystemRegistry::registerSubsystem<IAudioEngineSubsystem, MMiniAudioEngineSubsystem>();

    // Init Physics engine
    physicsEngineRef = MEngineSubsystemRegistry::registerSubsystem<IPhysicsEngineSubsystem, MJoltPhysicsEngine>();

    // Animation - pose evaluation and skinning. Driven by the application
    // between the scene's update and lateUpdate, not ticked.
    MEngineSubsystemRegistry::registerSubsystem<MAnimationSubsystem>();

    // Engine domains - creates DOMAIN_0, the editor's script sandbox
    MEngineSubsystemRegistry::registerSubsystem<MEngineDomainSubsystem>();

    // Init Scripting Engine
    MEngineSubsystemRegistry::registerSubsystem<IScriptingEngineSubsystem, MLuaScriptingEngineSubsystem>();

    // Game UI - widgets hold script instances, so after scripting. Its viewport
    // is the Scene view, created with that window; RmlUi starts on first use.
    MEngineSubsystemRegistry::registerSubsystem<MViewportSubsystem>();

    // Editor Simulation Manager, we will register as the concrete class for now. in the future, if
    // we need to explose APIs for this system, then wire that through an interface.
    simulationManagerSubsystem = MEngineSubsystemRegistry::registerSubsystem<MEditorSimulationManagerSubsystem, MEditorSimulationManagerSubsystem>(false);

    // Undo / redo and copy / paste (UNDO_RECORD, COPY, PASTE, ...). Looks up
    // the scene manager and asset manager only when used.
    MEngineSubsystemRegistry::registerSubsystem<MEditorUtilitySubsystem>();

}

void MEditorApplication::notifySimulationStateChange()
{
    onSimulationStateChanged.broadcast(simulationState);
}

void MEditorApplication::tickPhysics(float deltaTime)
{
    const auto fixedStep = getPhysicsStep();
    physicsAccumulator += deltaTime;
    // Cap accumulation to avoid a spiral-of-death after a hitch.
    constexpr float maxAccumulation = 0.2f;
    if (physicsAccumulator > maxAccumulation)
        physicsAccumulator = maxAccumulation;

    // Each physics step runs onFixedTick first (so forces land on that step),
    // then the step, then lets body entities record the pose it produced.
    while (physicsAccumulator >= fixedStep)
    {
        if (sceneManagerRef)
        {
            // records the last step's cost when several run in one frame
            START_PROFILING_SAMPLE(DefaultProfileKeys::APPLICATION_SCENE_FIXED_UPDATE)
            sceneManagerRef->fixedUpdate(fixedStep);
            STOP_PROFILING_SAMPLE(DefaultProfileKeys::APPLICATION_SCENE_FIXED_UPDATE)
        }

        physicsEngineRef->tick(fixedStep);
        physicsAccumulator -= fixedStep;

        if (sceneManagerRef)
            sceneManagerRef->postPhysicsStep(fixedStep);
    }

    // The leftover time says how far this frame is between the last two
    // steps. Body entities blend their last two poses by it, before any
    // onTick reads them.
    if (sceneManagerRef)
        sceneManagerRef->interpolatePhysics(physicsAccumulator / fixedStep);
}

void MEditorApplication::initialise() {

    MApplication::initialise();

    // Read the .mtproj and make sure the project folders exist before any
    // settings are loaded or saved (they live under .engine_data/settings).
    projectManager.prepare();

    // init engine settings.
    MEngineStatics::loadSettings<MEditorSettings>(SSettingsPaths
    {
        .engineSettingsPath = getEngineSettingsPath(),
        .physicsSettingsPath = DEFAULT_PHYSICS_SETTINGS_PATH
    });

    registerSubsystems();

    splashProgress = 0.05f;   // settings and subsystems are done
    std::thread splashThread(&MEditorApplication::showSplashScreen, this);

    //appRunning = true;
    MVERBOSE(STR("Initialising Editor"));
    window = mnew<MImGuiWindow>();
    const auto winX = MEngineStatics::getEngineSettings()->resX.get();
    const auto winY = MEngineStatics::getEngineSettings()->resY.get();
    const auto fps= MEngineStatics::getEngineSettings()->fps.get();
    window->initialiseWindow(STR("Meteorite Editor - ") + projectManager.getDescriptor().name, SVector2(winX, winY), fps);
    splashProgress = 0.10f;
    windowResizedSubscription = window->onResized.add([](const SVector2& size)
    {
        MVERBOSE(STR("Meteorite:: Resized Window"));
        MEngineStatics::getEngineSettings()->resX.set(size.x);
        MEngineStatics::getEngineSettings()->resY.set(size.y);
        MEngineStatics::saveAll();
    });

    // call intialise before use
    window->setGraphicsCall([this]()
    {
        if (pipelineManager == nullptr) return;

        pipelineManager->preRender();
        pipelineManager->render();
        pipelineManager->postRender();
    });

    if(window == nullptr){
        MERROR(STR("Invalid Window Type"));
        return;
    }
    if(!window->isOpen()) {
        MERROR(STR("Failed to open window"));
        return;
    }
    window->setVisible(false);
    loadPrerequisites();

    // Load first, so that it can log everything from here on out.
    // Every window registered with EDITOR_REGISTER_SUBWINDOW, plus their
    // Window menu entries; restores the last layout. Before buildTree().
    MEditorSubWindowRegistry::init();
    MVERBOSE(STR("Loaded Editor Windows"));
    splashProgress = 0.95f;

    MMenubarTreeNode::buildTree();
    MVERBOSE(STR("Built Menubar Items"));

    MGizmos::enableGizmos(true);

    splashProgress = 1.0f;
    window->setVisible(true);
    splashShowing = false;
    splashThread.join();

    // post-load
    // Last opened scene (stored per project), else the project's startup scene.
    SString startScene;
    if (const auto settings = dynamic_cast<MEditorSettings*>(MEngineStatics::getEngineSettings()))
        startScene = SString(settings->lastOpenedScene.get());
    if (startScene.empty())
        startScene = projectManager.getDescriptor().startupScene;
    if (startScene.empty())
        return;

    MVERBOSE(SString::format("[MEditorApplication]::Loading scene {0}", startScene));
    sceneManagerRef->loadSceneImmediate(startScene);

}

bool MEditorApplication::isRunning() const
{
    if (window == nullptr)
        return false;

    return window->isOpen();
}

float MEditorApplication::getPhysicsStep() const
{
    const auto* settings = MEngineStatics::getEngineSettings();
    const float tickRate  = settings ? settings->physicsTickRate.get() : 60.0f;
    return 1.0f / tickRate;
}

// ---- Splash screen --------------------------------------------------------------
//
//  +--------------------------------------------------------------+
//  |                      splash.png artwork                      |
//  |  METEOR ENGINE                                               |
//  |  METEORITE EDITOR                                            |
//  |--------------------------------------------------------------|
//  |                                                          [x] |  quit
//  ...
//  |  Loading step (latest log line)...   MyProject  ·  v0.1.0    |  status band
//  |==========================>                                   |  load progress
//  +--------------------------------------------------------------+

static constexpr unsigned SPLASH_WIDTH   = 960;
static constexpr unsigned SPLASH_HEIGHT  = 540;
static constexpr float    SPLASH_BAND_H  = 34.0f;   // status band at the bottom
static constexpr float    SPLASH_BAR_H   = 3.0f;    // progress bar along the bottom edge
static constexpr float    SPLASH_PAD_X   = 32.0f;   // matches the artwork's title margin
static constexpr float    SPLASH_FADE_S  = 0.25f;
static const sf::Color    SPLASH_ACCENT(90, 205, 220);   // the streaks' cyan
static constexpr float    SPLASH_CLOSE_SIZE = 28.0f;     // quit button, top right

// One line of log text: newlines and runs of spaces collapsed.
static std::string splashStatusLine(const SString& message)
{
    std::string line;
    bool        space = false;
    for (const char c : message.str())
    {
        if (c == '\n' || c == '\r' || c == '\t' || c == ' ')
        {
            space = !line.empty();
            continue;
        }
        if (space)
            line += ' ';
        line += c;
        space = false;
    }
    return line;
}

// Sets UTF-8 `value`, shortened with "..." until it fits `maxWidth` pixels.
static void splashFitText(sf::Text& text, const std::string& value, float maxWidth)
{
    const auto setUtf8 = [&text](const std::string& utf8) {
        text.setString(sf::String::fromUtf8(utf8.begin(), utf8.end()));
    };

    setUtf8(value);
    if (text.getLocalBounds().size.x <= maxWidth)
        return;

    std::string shortened = value;
    while (!shortened.empty())
    {
        // Drop one whole character: continuation bytes (10xxxxxx), then its lead byte.
        while (!shortened.empty() && (static_cast<unsigned char>(shortened.back()) & 0xC0) == 0x80)
            shortened.pop_back();
        if (!shortened.empty())
            shortened.pop_back();

        setUtf8(shortened + "...");
        if (text.getLocalBounds().size.x <= maxWidth)
            return;
    }
}

void MEditorApplication::showSplashScreen()
{
    sf::RenderWindow splashWindow(sf::VideoMode(sf::Vector2u(SPLASH_WIDTH, SPLASH_HEIGHT)), "Meteorite-Splash", sf::Style::None);
    splashWindow.setFramerateLimit(60);

    // Centred on the main screen.
    const sf::Vector2u desktop = sf::VideoMode::getDesktopMode().size;
    splashWindow.setPosition(sf::Vector2i((static_cast<int>(desktop.x) - static_cast<int>(SPLASH_WIDTH)) / 2,
                                          (static_cast<int>(desktop.y) - static_cast<int>(SPLASH_HEIGHT)) / 2));

    splashWindow.setActive(true);
    splashWindow.setVisible(true);
    splashWindow.requestFocus();

    //Hack to force to top
    HWND hwnd = splashWindow.getNativeHandle();  // SFML lets you grab the native Win32 handle
    ShowWindow(hwnd, SW_SHOW);               // Ensure it is shown
    SetForegroundWindow(hwnd);               // Bring to foreground
    SetFocus(hwnd);

    const sf::Vector2f size(static_cast<float>(SPLASH_WIDTH), static_cast<float>(SPLASH_HEIGHT));

    // Quit button: closes the editor right away, even mid-load.
    const sf::FloatRect closeRect({ size.x - SPLASH_CLOSE_SIZE - 8.0f, 8.0f }, { SPLASH_CLOSE_SIZE, SPLASH_CLOSE_SIZE });
    sf::RectangleShape  closeHover(closeRect.size);
    closeHover.setPosition(closeRect.position);
    closeHover.setFillColor(sf::Color(200, 40, 40, 200));
    sf::RectangleShape closeStroke({ 12.0f, 1.5f });
    closeStroke.setOrigin({ 6.0f, 0.75f });
    closeStroke.setPosition(closeRect.position + closeRect.size * 0.5f);

    // Artwork, stretched to the window.
    sf::Texture splashTexture;
    const bool  hasArtwork = splashTexture.loadFromFile(ENGINE_PATH("meteor_assets/splash.png").str());
    splashTexture.setSmooth(true);
    sf::Sprite artwork(splashTexture);
    if (hasArtwork)
        artwork.setScale({ size.x / static_cast<float>(splashTexture.getSize().x),
                           size.y / static_cast<float>(splashTexture.getSize().y) });

    // Status band: darkens the bottom of the artwork so the text reads.
    sf::RectangleShape band({ size.x, SPLASH_BAND_H });
    band.setPosition({ 0.0f, size.y - SPLASH_BAND_H });
    band.setFillColor(sf::Color(4, 8, 12, 200));

    sf::RectangleShape bandLine({ size.x, 1.0f });
    bandLine.setPosition({ 0.0f, size.y - SPLASH_BAND_H });
    bandLine.setFillColor(sf::Color(255, 255, 255, 18));

    // Load progress along the bottom edge (splashProgress, eased so it glides).
    sf::RectangleShape barTrack({ size.x, SPLASH_BAR_H });
    barTrack.setPosition({ 0.0f, size.y - SPLASH_BAR_H });
    barTrack.setFillColor(sf::Color(255, 255, 255, 12));

    sf::RectangleShape barFill({ 0.0f, SPLASH_BAR_H });
    barFill.setPosition({ 0.0f, size.y - SPLASH_BAR_H });
    barFill.setFillColor(SPLASH_ACCENT);
    float shownProgress = 0.0f;

    // Faint 1px frame, so the borderless window has an edge on dark desktops.
    sf::RectangleShape frame({ size.x - 2.0f, size.y - 2.0f });
    frame.setPosition({ 1.0f, 1.0f });
    frame.setFillColor(sf::Color::Transparent);
    frame.setOutlineThickness(1.0f);
    frame.setOutlineColor(sf::Color(255, 255, 255, 28));

    // Black overlay for the fade in / out.
    sf::RectangleShape fade(size);
    fade.setFillColor(sf::Color::Black);

    sf::Font   font;
    const bool hasFont = font.openFromFile(ENGINE_PATH("meteor_assets/fonts/open-sans/OpenSans-Regular.ttf").str());

    const float textY = size.y - SPLASH_BAND_H + (SPLASH_BAND_H - SPLASH_BAR_H) * 0.5f;

    // Right side of the band: project and engine version.
    sf::Text project(font, "", 12);
    project.setFillColor(sf::Color(255, 255, 255, 120));
    const SString projectName = projectManager.getDescriptor().name;
    const std::string version = std::string("v") + ENGINE_VERSION;
    const std::string right = projectName.empty() ? version : projectName.str() + "   \xC2\xB7   " + version;   // UTF-8 middle dot
    project.setString(sf::String::fromUtf8(right.begin(), right.end()));
    const sf::FloatRect projectBounds = project.getLocalBounds();
    project.setOrigin({ projectBounds.position.x + projectBounds.size.x, projectBounds.position.y + projectBounds.size.y * 0.5f });
    project.setPosition({ size.x - SPLASH_PAD_X, textY });

    sf::Text status(font, "", 12);
    status.setFillColor(sf::Color(255, 255, 255, 200));
    const float statusMaxWidth = size.x - SPLASH_PAD_X * 3.0f - projectBounds.size.x;

    // Draws one frame; `fadeAlpha` 0 = fully visible, 1 = black.
    const auto drawFrame = [&](float dt, float fadeAlpha) {
        splashWindow.clear(sf::Color(6, 10, 14));
        if (hasArtwork)
            splashWindow.draw(artwork);

        splashWindow.draw(band);
        splashWindow.draw(bandLine);

        if (hasFont)
        {
            splashFitText(status, splashStatusLine(MLogger::getLastMessage()), statusMaxWidth);
            const sf::FloatRect bounds = status.getLocalBounds();
            status.setOrigin({ bounds.position.x, bounds.position.y + bounds.size.y * 0.5f });
            status.setPosition({ SPLASH_PAD_X, textY });
            splashWindow.draw(status);
            splashWindow.draw(project);
        }

        const float target = std::clamp(splashProgress.load(), 0.0f, 1.0f);
        shownProgress += (target - shownProgress) * std::min(1.0f, dt * 8.0f);
        barFill.setSize({ size.x * shownProgress, SPLASH_BAR_H });
        splashWindow.draw(barTrack);
        splashWindow.draw(barFill);

        // Quit button: red on hover.
        const sf::Vector2f mouse(sf::Mouse::getPosition(splashWindow));
        if (closeRect.contains(mouse))
            splashWindow.draw(closeHover);
        closeStroke.setFillColor(closeRect.contains(mouse) ? sf::Color::White : sf::Color(255, 255, 255, 170));
        closeStroke.setRotation(sf::degrees(45.0f));
        splashWindow.draw(closeStroke);
        closeStroke.setRotation(sf::degrees(-45.0f));
        splashWindow.draw(closeStroke);

        splashWindow.draw(frame);

        if (fadeAlpha > 0.0f)
        {
            fade.setFillColor(sf::Color(0, 0, 0, static_cast<std::uint8_t>(std::clamp(fadeAlpha, 0.0f, 1.0f) * 255.0f)));
            splashWindow.draw(fade);
        }
        splashWindow.display();
    };

    sf::Clock clock;
    sf::Clock frameClock;
    while (splashShowing && splashWindow.isOpen())
    {
        while (const std::optional<sf::Event> event = splashWindow.pollEvent())
        {
            const auto* click = event->getIf<sf::Event::MouseButtonPressed>();
            if (click && click->button == sf::Mouse::Button::Left && closeRect.contains(sf::Vector2f(click->position)))
            {
                // The main thread is mid-load and can't be stopped cleanly:
                // end the process now. Nothing has been edited yet, so
                // nothing is lost.
                MLOG("Editor closed from the splash screen");
                std::quick_exit(0);
            }
        }

        const float seconds = clock.getElapsedTime().asSeconds();
        drawFrame(frameClock.restart().asSeconds(), 1.0f - seconds / SPLASH_FADE_S);   // fade in
    }

    // Ready: let the bar reach the end, then fade out.
    if (splashWindow.isOpen())
    {
        shownProgress = std::max(shownProgress, 0.98f);
        sf::Clock fadeOut;
        while (fadeOut.getElapsedTime().asSeconds() < SPLASH_FADE_S)
        {
            while (splashWindow.pollEvent()) {}
            drawFrame(frameClock.restart().asSeconds(), fadeOut.getElapsedTime().asSeconds() / SPLASH_FADE_S);
        }
    }

    splashWindow.close();
}

void MEditorApplication::loadPrerequisites()
{
    // Project folder + engine install (meteor_assets/), project templates,
    // __PROJECT_NAME__. Must happen before the first refresh.
    projectManager.applyToAssetManager(*assetManagerRef);

    // Assets are most of the startup: 10% .. 75% of the splash bar.
    assetManagerRef->setRefreshProgressCallback([this](float done) { splashProgress = 0.10f + 0.65f * done; });
    assetManagerRef->refresh();
    assetManagerRef->setRefreshProgressCallback(nullptr);

    pipelineManager->init(); // manual init
    splashProgress = 0.82f;
    pipelineManager->getPipeline()->addStage<MGizmoStage>();
    pipelineManager->getPipeline()->addStage<MUIRenderStage>();   // game UI during Play, over gizmos

    // setup scene manager
    // Registering runs init(), which opens an empty scene.
    sceneManagerRef = static_cast<MEditorSceneManager*>(
        MEngineSubsystemRegistry::registerSubsystem<MSceneManager, MEditorSceneManager>());
    sceneLoadedSubscription = sceneManagerRef->onSceneLoaded.add([](MScene*) { SelectedObject = nullptr; });

    // Resetting a composition instance replaces its entities - move the
    // selection to the new root if it pointed anywhere inside the old one,
    // otherwise it would dangle once the scene frees the old entities.
    // (Was assigned in every inspector drawer's constructor; subscribing
    // there would now add a duplicate listener per drawer.)
    instanceReplacedSubscription = MCompositionUtility::onInstanceReplaced.add(
        [](MSpatialEntity* oldRoot, MSpatialEntity* newRoot)
        {
            auto* selected = dynamic_cast<MSpatialEntity*>(SelectedObject);
            for (MSpatialEntity* e = selected; e; e = e->getParent())
            {
                if (e == oldRoot)
                {
                    SelectedObject = newRoot;
                    return;
                }
            }
        });

    if (simulationManagerSubsystem)
        simulationManagerSubsystem->init();
    splashProgress = 0.90f;
}

bool MEditorApplication::canStartSimulation(SString& outReason) const
{
    if (MGamePublisher::isPublishing())
    {
        outReason = "A publish is in progress";
        return false;
    }

    auto* domains = MEngineSubsystemRegistry::getSubsystem<MEngineDomainSubsystem>();
    auto* domain  = domains ? domains->getCurrentActiveDomain() : nullptr;
    if (!domain)
        return true;

    // Before Play the editor domain is on top.
    const auto& scripts = domain->getScriptContext();
    if (scripts.isRefreshing())
    {
        outReason = "Scripts are compiling";
        return false;
    }
    if (scripts.getErrorCount() > 0)
    {
        outReason = SString::format("{0} script(s) failed to compile - see the console",
                                    SString::fromInt(static_cast<int>(scripts.getErrorCount())));
        return false;
    }
    return true;
}

void MEditorApplication::startSimulation()
{
    if (isSimulating())
        return;
    if (isPaused())
    {
        resumeSimulation();
        return;
    }

    // Every way into Play goes through here, not just the button.
    SString reason;
    if (!canStartSimulation(reason))
    {
        MWARN(SString("Cannot start play mode: ") + reason);
        return;
    }

    simulationState = EEditorSimulationState::Simulating;
    notifySimulationStateChange();
}

void MEditorApplication::stopSimulation()
{
    if (simulationState == EEditorSimulationState::Stopped)
        return;
    simulationState = EEditorSimulationState::Stopped;
    notifySimulationStateChange();
}

void MEditorApplication::pauseSimulation()
{
    // Only a running game can pause.
    if (simulationState != EEditorSimulationState::Simulating)
        return;
    simulationState = EEditorSimulationState::SimulationPaused;
    notifySimulationStateChange();
}

void MEditorApplication::resumeSimulation()
{
    if (simulationState != EEditorSimulationState::SimulationPaused)
        return;
    simulationState = EEditorSimulationState::Simulating;
    notifySimulationStateChange();
}

void MEditorApplication::pause(const bool& pause)
{
    if (pause)
        pauseSimulation();
    else
        resumeSimulation();
}

void MEditorApplication::exit()
{
    MEngineStatics::saveAll();
    auto editorApp = dynamic_cast<MEditorApplication*>(appInst);
    if (editorApp != nullptr)
        editorApp->window->close();
}

MCameraEntity* MEditorApplication::getSceneCamera()
{
    auto editorApp = dynamic_cast<MEditorApplication*>(appInst);
    if (editorApp == nullptr)
        return nullptr;

    return editorApp->sceneManagerRef->getEditorSceneCamera();
}



#if EDITOR_APPLICATION
MApplication* getAppInstance(){
    MVERBOSE("Creating Editor Application instance");
    return mnew<MEditorApplication>();
}
#endif
