//
// engine_version.h
//
// The engine version, e.g. "0.1.0". Set in CMakeLists.txt:
//     project(meteor_engine VERSION 0.1.0)
//

#ifndef METEOR_ENGINE_VERSION_H
#define METEOR_ENGINE_VERSION_H

#ifndef METEOR_ENGINE_VERSION
#define METEOR_ENGINE_VERSION "dev"   // built without CMake's definition
#endif

inline constexpr const char* ENGINE_VERSION = METEOR_ENGINE_VERSION;

#endif // METEOR_ENGINE_VERSION_H
