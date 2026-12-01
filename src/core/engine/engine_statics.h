//
// Created by ssj5v on 20-04-2026.
//

#ifndef ENGINE_STATICS_H
#define ENGINE_STATICS_H

#include "core/object/object.h"
#include "core/utils/fileio.h"
#include "core/utils/logger.h"
#include "settings/engine_settings.h"
#include "settings/physics_settings.h"
#include "settings/player_settings.h"
#include "core/memory/mnew.h"

struct SSettingsPaths
{
    SString engineSettingsPath;
    SString physicsSettingsPath;
};

class MEngineStatics : public MObject {
    DEFINE_OBJECT_SUBCLASS(MEngineStatics)

private:
    // ---- Engine settings ---------------------------------------------------

    template<typename T>
    static void loadEngineSettings(const SString& path)
    {
        static_assert(std::is_base_of<MEngineSettings, T>::value,
                      "T must derive from MEngineSettings");

        if (engineSettings)
            delete engineSettings;

        engineSettingsPath = path;
        engineSettings     = mnew<T>();
        // No path: defaults only, never saved (the player fills these from
        // the project's settings instead).
        if (path.empty())
            return;
        if (FileIO::hasFile(path))
            engineSettings->deserialiseFromFile(path);
        else
            MWARN(SString::format("MEngineStatics:: Failed to load engine settings file: {0}", path));
    }

    // Loads (or reloads) the physics settings from `path`. Creates fresh
    // settings with defaults if the file does not exist yet - they are still
    // available immediately so the rest of the engine can proceed.
    static void loadPhysicsSettings(const SString& path)
    {
        if (physicsSettings)
            delete physicsSettings;

        physicsSettingsFilePath = path;
        physicsSettings         = mnew<MPhysicsSettings>();

        if (FileIO::hasFile(path))
            physicsSettings->deserialiseFromFile(path);
        else
            MWARN(SString::format(
                "MEngineStatics:: Physics settings file not found at '{0}' - using defaults. "
                "The file will be created on next save.", path));

        migrateLegacyGravity(path);
    }

    // Gravity used to be in the engine settings file. If the physics settings
    // file has none yet, take the old value from there (saved into the physics
    // settings on the next save).
    static void migrateLegacyGravity(const SString& physicsPath);

    // public API Access for load and saves.
public:

    template<typename T>
    static void loadSettings(const SSettingsPaths& paths)
    {
        loadEngineSettings<T>(paths.engineSettingsPath);
        // Packaged builds pass no physics path and use the embedded copy
        // instead (loadPhysicsSettingsFromXml).
        if (!paths.physicsSettingsPath.empty())
            loadPhysicsSettings(paths.physicsSettingsPath);
    }

    // ---- Packaged builds ---------------------------------------------------
    // Physics settings are baked into the .manifest at publish time. They are
    // loaded from memory and never written back to disk, so players cannot
    // change them.

    // Replaces the physics layers with the embedded document.
    static bool loadPhysicsSettingsFromXml(const SString& xml);

    // Applies the project's engine settings (rendering, physics) from an
    // engine settings document onto the active engine settings. Window
    // settings (resolution, fps) in it are ignored; those come from the
    // player settings.
    static bool applyProjectSettingsFromXml(const SString& xml);

    // ---- Player settings -----------------------------------------------------
    // Loads PlayerSettings.xml (writing it with defaults if missing) and
    // applies its window settings to the engine settings. Call after the
    // engine settings are loaded.
    static void loadPlayerSettings(const SString& path);
    static MPlayerSettings* getPlayerSettings() { return playerSettings; }

    // ---- Publishing (editor) -------------------------------------------------
    // The active settings as XML documents, for embedding in a build.
    static SString physicsSettingsToXml();
    static SString engineSettingsToXml();


    static void saveAll();
    // Write one settings file (false if not loaded or it has no path, e.g. in
    // a packaged build).
    static bool saveEngineSettings();
    static bool savePhysicsSettings();
    // Returns the active engine settings, or nullptr if one has not been
    // loaded yet.
    static MEngineSettings* getEngineSettings() { return engineSettings; }

    // Returns the active physics settings (gravity, layers, collision matrix),
    // or nullptr if they have not been loaded yet.
    static MPhysicsSettings* getPhysicsSettings() { return physicsSettings; }

private:
    static MEngineSettings*    engineSettings;
    static SString             engineSettingsPath;

    static MPhysicsSettings*   physicsSettings;
    static SString             physicsSettingsFilePath;

    static MPlayerSettings*     playerSettings;
    static SString              playerSettingsPath;
};

#endif // ENGINE_STATICS_H