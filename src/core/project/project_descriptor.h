//
// project_descriptor.h
//
// The <name>.mtproj file at the root of every project.
//
// Written by the launcher when it creates a project; read by the editor
// (and later the player / packager). Format:
//
//   <?xml version="1.0"?>
//   <project formatVersion="1" name="MyGame" id="{guid}" engineVersion="">
//     <assetFolders>
//       <folder path="assets/"/>
//     </assetFolders>
//     <alwaysPackFolders>
//       <folder path="assets/resources/"/>
//     </alwaysPackFolders>
//     <startupScene path="assets/scenes/main.scml"/>
//     <publish version="1.0.0" buildNumber="1" publisher="" outputDirectory="" maxPakSizeMB="512"
//              packEverything="false">
//       <scenes><scene path="assets/scenes/main.scml"/></scenes>
//     </publish>
//   </project>
//
// Only `name` is required. Missing values fall back to the defaults below,
// so a launcher can start with a minimal file and the engine fills in the
// rest on save.
//

#ifndef PROJECT_DESCRIPTOR_H
#define PROJECT_DESCRIPTOR_H

#include <filesystem>
#include <vector>

#include "core/utils/sstring.h"

struct SProjectDescriptor
{
    static constexpr int CURRENT_FORMAT_VERSION = 1;

    int                  formatVersion = CURRENT_FORMAT_VERSION;
    SString              name;
    SString              id;             // GUID, stable across renames/moves
    SString              engineVersion;  // informational for now
    std::vector<SString> assetFolders = { "assets/" };   // relative to the project root
    // Always included in a published game, referenced or not - the only place
    // scripts can reliably look assets up by path (MAssetManager.find).
    std::vector<SString> alwaysPackFolders = { "assets/resources/" };
    SString              startupScene;   // asset path, optional

    // Product / publish settings: edited in Project Settings > Product and in
    // the Publish Game dialog (each writes back here).
    SString              version = "1.0.0";
    int                  buildNumber = 1;
    SString              publisher;
    SString              publishOutputDirectory;
    int                  maxPakSizeMB = 512;

    // Publish window: scenes ticked on its Scenes page. Unset (a project
    // never published with the new window): every scene is ticked.
    std::vector<SString> publishScenes;
    bool                 publishScenesSet = false;
    // Pack every project file instead of what the ticked scenes need.
    bool                 publishPackEverything = false;

    // Load from / save to a .mtproj file. load() leaves defaults for anything
    // missing and returns false only if the file is unreadable or not a
    // <project> document.
    bool load(const std::filesystem::path& file);
    bool save(const std::filesystem::path& file) const;

    // Descriptor for a folder opened without a .mtproj (name = folder name).
    static SProjectDescriptor makeDefault(const std::filesystem::path& projectRoot);
};

#endif // PROJECT_DESCRIPTOR_H
