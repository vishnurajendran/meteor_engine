#ifndef METEOR_FRAME_UTILS
#define METEOR_FRAME_UTILS

// ---- Per-frame values --------------------------------------------------------
// Set once per frame by the engine (MShaderGlobals) and readable in every
// stage of every scene shader - the vertex and fragment utils include this.
//
//   meteorTime()         game time in seconds; stops while the game is paused
//                        (in the editor it also runs outside Play, so animated
//                        materials move in the scene view)
//   meteorDeltaTime()    this frame's game time step (0 while paused)
//   meteorRealTime()     wall-clock seconds since start; never stops
//   meteorFrameIndex()   frame number (for per-frame noise / dithering)
//   meteorSinTime()      sin(t/8), sin(t/4), sin(t/2), sin(t)   t = meteorTime()
//   meteorCosTime()      the same with cos
//   meteorScreenSize()   size in pixels of the target being drawn
//   meteorTexelSize()    1 / meteorScreenSize()
//
// Prefer meteorSinTime() over sin(meteorTime()) for steady loops: it's
// computed on the CPU in double precision, so it stays smooth however long
// the game runs.

layout (std140, binding = 4) uniform MeteorFrameData
{
    vec4 _meteorTime;      // x game time, y game delta, z real time, w frame index
    vec4 _meteorSinTime;   // sin(t/8), sin(t/4), sin(t/2), sin(t)
    vec4 _meteorCosTime;   // cos(t/8), cos(t/4), cos(t/2), cos(t)
    vec4 _meteorScreen;    // width, height, 1/width, 1/height
};

float meteorTime()       { return _meteorTime.x; }
float meteorDeltaTime()  { return _meteorTime.y; }
float meteorRealTime()   { return _meteorTime.z; }
float meteorFrameIndex() { return _meteorTime.w; }
vec4  meteorSinTime()    { return _meteorSinTime; }
vec4  meteorCosTime()    { return _meteorCosTime; }
vec2  meteorScreenSize() { return _meteorScreen.xy; }
vec2  meteorTexelSize()  { return _meteorScreen.zw; }

// ---- Scrolling -----------------------------------------------------------------

// UVs moving at `speed` UV units per second (game time), e.g. a conveyor belt
// or flowing water: texture(_mainTex, meteorScrollUV(uv, vec2(0.0, 0.25))).
// Only the offset wraps (fract), so the texture needs Repeat wrapping, and
// there is no seam in the UVs themselves.
vec2 meteorScrollUV(vec2 uv, vec2 speed)
{
    return uv + fract(speed * meteorTime());
}

// UVs scrolled by `speed`, at `time` instead of game time (e.g. meteorRealTime()
// for UI-like effects that keep moving while paused).
vec2 meteorScrollUVAt(vec2 uv, vec2 speed, float time)
{
    return uv + fract(speed * time);
}

#endif // METEOR_FRAME_UTILS
