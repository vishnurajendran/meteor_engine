//
// Created by Vishnu Rajendran on 2024-09-24.
//

#include "windowing.h"

#include <algorithm>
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

bool MWindow::setRenderResolution(SVector2 resolution)
{
    const sf::Vector2u size(static_cast<unsigned>((std::max)(1.0f, resolution.x)),
                            static_cast<unsigned>((std::max)(1.0f, resolution.y)));

    // Same depth buffer as the window; the pipeline renders into it the same way
    // it renders into the editor's scene view texture.
    sf::ContextSettings textureSettings;
    textureSettings.depthBits = 24;

    auto texture = std::make_unique<sf::RenderTexture>();
    if (!texture->resize(size, textureSettings))
    {
        MERROR(SString::format("Window:: could not create a {0}x{1} render texture; rendering at the window's size",
                               static_cast<int>(size.x), static_cast<int>(size.y)));
        return false;
    }
    // Smooth scaling when the window isn't the render size.
    texture->setSmooth(true);

    SRenderBuffer* buffer = nullptr;
    if (!SRenderBuffer::makeFromRenderTarget(texture.get(), buffer))
        return false;

    delete textureBuffer;
    renderTexture = std::move(texture);
    textureBuffer = buffer;
    MVERBOSE(SString::format("Window:: rendering at {0}x{1}, scaled to the window",
                             static_cast<int>(size.x), static_cast<int>(size.y)));
    return true;
}

SVector2 MWindow::getRenderResolution() const
{
    if (renderTexture)
        return { static_cast<float>(renderTexture->getSize().x), static_cast<float>(renderTexture->getSize().y) };
    return { static_cast<float>(coreWindow.getSize().x), static_cast<float>(coreWindow.getSize().y) };
}

sf::FloatRect MWindow::presentRect() const
{
    const sf::Vector2f window(static_cast<float>(coreWindow.getSize().x), static_cast<float>(coreWindow.getSize().y));
    const SVector2     render = getRenderResolution();
    if (window.x < 1.0f || window.y < 1.0f || render.x < 1.0f || render.y < 1.0f)
        return { { 0.0f, 0.0f }, window };

    const float        scale = (std::min)(window.x / render.x, window.y / render.y);   // parenthesised: windows.h defines min/max
    const sf::Vector2f size(render.x * scale, render.y * scale);
    return { { (window.x - size.x) * 0.5f, (window.y - size.y) * 0.5f }, size };
}

void MWindow::getWindowToRenderMapping(SVector2& origin, SVector2& scale) const
{
    if (!renderTexture)
    {
        origin = SVector2(0.0f);
        scale  = SVector2(1.0f);
        return;
    }
    const sf::FloatRect rect   = presentRect();
    const SVector2      render = getRenderResolution();
    origin = SVector2(rect.position.x, rect.position.y);
    scale  = SVector2(rect.size.x > 0.0f ? render.x / rect.size.x : 1.0f,
                      rect.size.y > 0.0f ? render.y / rect.size.y : 1.0f);
}

SVector2 MWindow::windowToRender(const sf::Vector2i windowPosition) const
{
    SVector2 origin, scale;
    getWindowToRenderMapping(origin, scale);
    return { (static_cast<float>(windowPosition.x) - origin.x) * scale.x,
             (static_cast<float>(windowPosition.y) - origin.y) * scale.y };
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

    // Fixed render resolution: the frame is in the texture; scale it into the
    // window with black bars.
    if (renderTexture)
    {
        renderTexture->display();
        (void)coreWindow.setActive(true);
        // The pipeline's raw GL calls leave state SFML doesn't know about.
        coreWindow.resetGLStates();
        coreWindow.clear(sf::Color::Black);

        const sf::FloatRect rect   = presentRect();
        const SVector2      render = getRenderResolution();
        sf::Sprite frame(renderTexture->getTexture());
        frame.setPosition(rect.position);
        frame.setScale({ rect.size.x / render.x, rect.size.y / render.y });
        coreWindow.draw(frame);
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
