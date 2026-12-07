//
// shader_globals.h
//
// MShaderGlobals - per-frame values every shader can read, in one uniform
// buffer at binding SHADER_GLOBALS_BINDING. The GLSL side is
// meteor_assets/shader_utils/meteor_frame_utils.glsl (included by the vertex
// and fragment utils, so every scene shader has it):
//
//   meteorTime()        game time, seconds - stops while the game is paused
//   meteorDeltaTime()   this frame's game delta (0 while paused)
//   meteorRealTime()    wall-clock seconds since start - never stops
//   meteorFrameIndex()  frame number
//   meteorSinTime() / meteorCosTime()   sin/cos of t/8, t/4, t/2, t
//   meteorScreenSize() / meteorTexelSize()   the render target being drawn
//
// Times advance once per application frame, however many pipelines render
// in it. In the editor they run outside Play too, so animated materials move
// in the scene view; pausing freezes game time.
//

#ifndef METEOR_SHADER_GLOBALS_H
#define METEOR_SHADER_GLOBALS_H

#include <cstdint>

#include "core/utils/glmhelper.h"

class MShaderGlobals
{
public:
    // UBO binding point (lights use 1-3; 0 is what unbound blocks default to).
    static constexpr int SHADER_GLOBALS_BINDING = 4;

    // Advances the clocks (once per application frame) and uploads the block
    // for a target of `resolution` pixels, then binds it. Call before drawing.
    static void update(const SVector2& resolution);

    // Deletes the buffer. Needs the GL context that created it.
    static void release();

    [[nodiscard]] static double getGameTime() { return gameTime; }
    [[nodiscard]] static double getRealTime() { return realTime; }

private:
    // std140: four vec4s, matching MeteorFrameData in meteor_frame_utils.glsl.
    struct SData
    {
        SVector4 time;      // game time, delta time, real time, frame index
        SVector4 sinTime;   // sin(t/8), sin(t/4), sin(t/2), sin(t)
        SVector4 cosTime;   // cos(...)
        SVector4 screen;    // width, height, 1/width, 1/height
    };
    static_assert(sizeof(SData) == 64, "MeteorFrameData is four vec4s (std140)");

    static unsigned int ubo;
    static uint64_t     lastFrame;
    static double       gameTime;
    static double       realTime;
    static float        gameDelta;
};

#endif // METEOR_SHADER_GLOBALS_H
