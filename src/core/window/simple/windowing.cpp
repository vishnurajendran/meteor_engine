//
// Created by Vishnu Rajendran on 2024-09-24.
//

#include "windowing.h"
#include "SFML/Window/Mouse.hpp"
#include <windows.h>
#include <GL/glew.h>
#include <winuser.h>

#include "core/engine/subsystem/subsystem_registry.h"
#include "core/graphics/core/render-pipeline/render_pipeline_manager_interface.h"

const int MWindow::DEFAULT_FPS = 60;
const SVector2 MWindow::DEFAULT_WINDOW_SIZE {800, 600};

void MWindow::close()
{
    coreWindow.close();
}

void MWindow::setVisible(bool visible)
{
    coreWindow.setVisible(visible);
    if (visible)
    {
        HWND hwnd = coreWindow.getNativeHandle(); // SFML lets you grab the native Win32 handle
        ShowWindow(hwnd, SW_SHOW); // Ensure it is shown
        SetForegroundWindow(hwnd); // Bring to foreground
        SetFocus(hwnd);
    }
}

bool MWindow::initialiseWindow(const SString& inTitle, SVector2 inSize, int inFps)
{
    this->name = SString("Window-") + inTitle;
    this->title = inTitle;
    this->windowSize = inSize;
    this->title = inTitle;
    this->targetFPS = inFps;

    // setup settings
    sf::ContextSettings settings;
    settings.majorVersion = 4;
    settings.minorVersion = 6;
    settings.depthBits = 24;
    this->settings = settings;

    const auto& size = sf::Vector2u(inSize.x, inSize.y);
    auto videoMode = sf::VideoMode(size, 32);
    if (fullscreen && !videoMode.isValid())
    {
        MWARN(SString::format("{0}x{1} is not a fullscreen mode on this display; using the desktop resolution",
                              static_cast<int>(inSize.x), static_cast<int>(inSize.y)));
        videoMode = sf::VideoMode::getDesktopMode();
        this->windowSize = SVector2(videoMode.size.x, videoMode.size.y);
    }
    coreWindow.create(videoMode, this->title.str(),
                      fullscreen ? sf::State::Fullscreen : sf::State::Windowed, this->settings);
    coreWindow.setFramerateLimit(this->targetFPS);

    auto apiVersion = SString::format("OpenGL v{0}.{1}", settings.majorVersion, settings.minorVersion);
    MVERBOSE(SString::format("INIT WINDOW {0} | {1}x{2} | {3} FPS | API {4}",
        inTitle,
        static_cast<int>(inSize.x),static_cast<int>(inSize.y),
        inFps,
        apiVersion
    ));

    if (!SRenderBuffer::makeFromRenderTarget(&coreWindow, renderBuffer))
    {
        MERROR(SString::format("Failed to create render buffer for window {0}", this->title));
    }

    // initialise glew.
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) {
        MERROR(STR("Failed to initialize GLEW" ));
        return false;
    }

    // update window title.
    coreWindow.setTitle(SString::format("{0} - {1}", this->title, apiVersion).c_str());

    auto* pipelineManagerInstance = MEngineSubsystemRegistry::getSubsystem<IRenderPipelineManagerSubsystem>();
    if (pipelineManagerInstance == nullptr) return false;

    auto* renderTarget = static_cast<sf::RenderTarget*>(&coreWindow);
    SRenderBuffer* buffer = nullptr;
    if (SRenderBuffer::makeFromRenderTarget(renderTarget, buffer))
    {
        pipelineManagerInstance->setRenderTarget(buffer);
    }
    else
        return false;

    return true;
}

bool MWindow::isOpen() const {
    return coreWindow.isOpen();
}

void MWindow::clear() {
    coreWindow.clear();
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void MWindow::update(float deltaTime) {

    // no fps value, make the window not update
    if(targetFPS <= 0)
    {
        MERROR("FPS must be greater than zero");
        return;
    }

    const sf::Time frameTime = sf::seconds(1.f / targetFPS);

    // poll event loop, unless the application already did this frame
    if (!eventsPolled)
        pollEvents();
    eventsPolled = false;

    if (!coreWindow.isOpen())
        return;

    coreWindow.clear();

    auto* pipelineManagerInstance = MEngineSubsystemRegistry::getSubsystem<IRenderPipelineManagerSubsystem>();
    if (pipelineManagerInstance != nullptr)
    {
        pipelineManagerInstance->preRender();
        pipelineManagerInstance->render();
        pipelineManagerInstance->postRender();
    }

    coreWindow.display();

    sf::Time elapsed = clock.getElapsedTime();
    sf::Time sleepTime = frameTime - elapsed;
    if (sleepTime > sf::Time::Zero) {
        sf::sleep(sleepTime);  // Sleep to limit the framerate
    }
    clock.restart();
}

void MWindow::pollEvents()
{
    eventsPolled = true;
    std::optional<sf::Event> event;
    while ((event = coreWindow.pollEvent()))
    {
        handleWindowEvents(event);

        // The close handler may have shut down the window. Stop polling
        // so we do not touch a closed RenderWindow on the next iteration.
        if (!coreWindow.isOpen()) break;

        onEvent.broadcast(*event);
    }
}

void MWindow::setCursorVisible(bool visible)
{
    coreWindow.setMouseCursorVisible(visible);
}

void MWindow::setCursorGrabbed(bool grabbed)
{
    coreWindow.setMouseCursorGrabbed(grabbed);
}

void MWindow::setCursorPosition(sf::Vector2i windowPosition)
{
    sf::Mouse::setPosition(windowPosition, coreWindow);
}

void MWindow::setSystemCursor(sf::Cursor::Type type)
{
    if (systemCursor && systemCursorType == type)
        return;
    // The window only keeps a reference: the cursor must stay alive while set.
    auto cursor = sf::Cursor::createFromSystem(type);
    if (!cursor)
        return;
    systemCursor     = std::move(cursor);
    systemCursorType = type;
    coreWindow.setMouseCursor(*systemCursor);
}

void MWindow::handleWindowEvents(const std::optional<sf::Event>& event)
{
    if (event.has_value()) {

        // close event
        if (event->is<sf::Event::Closed>())
        {
            close();
            return;
        }

        // resize event
        if (event->is<sf::Event::Resized>())
        {
            const auto size = coreWindow.getSize();
            // SFML keeps the view it was created with; match it to the new
            // size so anything drawn through SFML isn't stretched.
            coreWindow.setView(sf::View(sf::FloatRect({0.f, 0.f},
                                                      {static_cast<float>(size.x), static_cast<float>(size.y)})));
            // (Was a plain std::function called unchecked - resizing a window
            // nobody had set a callback on, e.g. the player's, crashed.)
            onResized.broadcast(SVector2(size.x, size.y));
            return;
        }
    }
}
