//
// shader_globals.cpp
//

#include <GL/glew.h>
#include "shader_globals.h"

#include <cmath>

#include "core/application/application.h"

unsigned int MShaderGlobals::ubo       = 0;
uint64_t     MShaderGlobals::lastFrame = 0;
double       MShaderGlobals::gameTime  = 0.0;
double       MShaderGlobals::realTime  = 0.0;
float        MShaderGlobals::gameDelta = 0.0f;

void MShaderGlobals::update(const SVector2& resolution)
{
    // Once per application frame, even if several pipelines render in it.
    if (const MApplication* app = MApplication::getAppInstance())
    {
        const uint64_t frame = app->getFrameIndex();
        if (frame != lastFrame)
        {
            lastFrame = frame;
            const float delta = app->getDeltaTime();
            realTime += delta;
            gameDelta = app->isPaused() ? 0.0f : delta;
            gameTime += gameDelta;
        }
    }

    // sin/cos on the CPU in double: in a shader, sin(t) of a large float t
    // gets visibly steppy after a few hours.
    const double t = gameTime;
    SData data;
    data.time    = SVector4(static_cast<float>(gameTime), gameDelta, static_cast<float>(realTime),
                            static_cast<float>(lastFrame));
    data.sinTime = SVector4(static_cast<float>(std::sin(t / 8.0)), static_cast<float>(std::sin(t / 4.0)),
                            static_cast<float>(std::sin(t / 2.0)), static_cast<float>(std::sin(t)));
    data.cosTime = SVector4(static_cast<float>(std::cos(t / 8.0)), static_cast<float>(std::cos(t / 4.0)),
                            static_cast<float>(std::cos(t / 2.0)), static_cast<float>(std::cos(t)));
    const float w = resolution.x > 0.0f ? resolution.x : 1.0f;
    const float h = resolution.y > 0.0f ? resolution.y : 1.0f;
    data.screen  = SVector4(w, h, 1.0f / w, 1.0f / h);

    if (ubo == 0)
    {
        glGenBuffers(1, &ubo);
        glBindBuffer(GL_UNIFORM_BUFFER, ubo);
        glBufferData(GL_UNIFORM_BUFFER, sizeof(SData), nullptr, GL_DYNAMIC_DRAW);
    }
    else
    {
        glBindBuffer(GL_UNIFORM_BUFFER, ubo);
    }
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(SData), &data);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
    glBindBufferBase(GL_UNIFORM_BUFFER, SHADER_GLOBALS_BINDING, ubo);
}

void MShaderGlobals::release()
{
    if (ubo != 0)
    {
        glDeleteBuffers(1, &ubo);
        ubo = 0;
    }
}
