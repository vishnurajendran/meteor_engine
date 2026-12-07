//
// Created by Vishnu Rajendran on 2024-09-24.
//
#pragma once
#ifndef METEOR_ENGINE_WINDOWING_H
#define METEOR_ENGINE_WINDOWING_H


#include <memory>
#include <optional>

#include "SFML/Graphics.hpp"
#include "SFML/Window/Cursor.hpp"
#include "core/graphics/core/render-pipeline/buffers/render/renderbuffer.h"
#include "core/object/object.h"
#include "core/utils/delegate.h"
#include "core/utils/glmhelper.h"

class MWindow : public MObject {
    DEFINE_OBJECT_SUBCLASS(MWindow)
public:
    static const int DEFAULT_FPS;
    static const SVector2 DEFAULT_WINDOW_SIZE;

protected:
    int targetFPS = 0;
    sf::Clock clock;
    sf::ContextSettings settings;
    SString title = "Window Instance";
    sf::RenderWindow coreWindow;
    sf::Clock deltaClock;
    SVector2 windowSize;
    bool fullscreen = false;

private:
    SRenderBuffer* renderBuffer = nullptr;

    // Fixed render resolution (setRenderResolution): the frame is rendered
    // here, then scaled into the window.
    std::unique_ptr<sf::RenderTexture> renderTexture;
    SRenderBuffer*                     textureBuffer = nullptr;

    // Where the rendered frame goes in the window: as big as fits, aspect kept,
    // centred (black bars on the sides that are left).
    [[nodiscard]] sf::FloatRect presentRect() const;

    bool eventsPolled = false;                 // pollEvents() ran this frame
    std::optional<sf::Cursor> systemCursor;    // must outlive its use by the window
    sf::Cursor::Type systemCursorType = sf::Cursor::Type::Arrow;

protected:
    void handleWindowEvents(const std::optional<sf::Event>& event);

public:
    MWindow() = default;
    virtual ~MWindow() { delete textureBuffer; delete renderBuffer; }

    // Call before initialiseWindow(). Fullscreen uses the requested size if
    // the display supports it as a fullscreen mode, else the desktop mode.
    void setFullscreen(bool inFullscreen) { fullscreen = inFullscreen; }

    virtual bool initialiseWindow(const SString& inTitle, SVector2 inSize, int inFps);
    virtual void clear();

    // Handles the OS events queued since the last call, firing onEvent for
    // each. The player calls it at the start of the frame, so UI input lands
    // before gameplay reads input; update() polls only if this didn't run.
    virtual void pollEvents();

    // Renders the frame (and polls events first if pollEvents() wasn't called).
    virtual void update(float deltaTime);
    virtual bool isOpen() const;
    [[nodiscard]] bool hasFocus() const { return coreWindow.hasFocus(); }
    virtual void close();

    // Fired with the new size when the user resizes the window.
    TMulticastDelegate<SVector2> onResized;

    // Every OS event (input, focus, resize, ...) as it is polled.
    TMulticastDelegate<const sf::Event&> onEvent;

    // -- Cursor ------------------------------------------------------------------
    void setCursorVisible(bool visible);
    void setCursorGrabbed(bool grabbed);
    // Moves the OS cursor, in window pixels.
    void setCursorPosition(sf::Vector2i windowPosition);
    [[nodiscard]] sf::Vector2u getSize() const { return coreWindow.getSize(); }
    void setSystemCursor(sf::Cursor::Type type);
    void setVisible(bool visible);
    // What the render pipeline draws into: the offscreen texture at a fixed
    // render resolution, otherwise the window itself.
    SRenderBuffer* getRenderBuffer() { return textureBuffer ? textureBuffer : renderBuffer; }

    // -- Fixed render resolution ---------------------------------------------------
    // Renders at this size whatever the window's size (the player: its
    // resolution setting). The frame is drawn into an offscreen texture and
    // scaled into the window, aspect kept, with black bars where the window's
    // shape differs. Resizing the window only changes that scaling. Call after
    // initialiseWindow(), then give the pipeline getRenderBuffer(). Without it
    // the window renders at its own size (the editor).
    bool setRenderResolution(SVector2 resolution);
    [[nodiscard]] bool     hasFixedRenderResolution() const { return renderTexture != nullptr; }
    [[nodiscard]] SVector2 getRenderResolution() const;

    // Window pixels -> render pixels: render = (window - origin) * scale.
    // Identity without a fixed render resolution. Positions in the black bars
    // map outside 0..resolution.
    void getWindowToRenderMapping(SVector2& origin, SVector2& scale) const;
    [[nodiscard]] SVector2 windowToRender(sf::Vector2i windowPosition) const;
};

#endif //METEOR_ENGINE_WINDOWING_H
