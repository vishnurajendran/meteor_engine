//
// editor_theme_colors.h
//
// The editor's own colour edits on top of its theme (Editor Settings >
// General). Editor-wide - one file for every project, in the engine folder:
//
//     <engine>/editor_settings/EditorThemeColors.xml
//     <theme_colors>
//       <color name="WindowBg" value="0.10 0.10 0.12 1.00"/>
//       ...
//     </theme_colors>
//
// Colours are matched by ImGui's style colour name, so the file survives
// ImGui adding or reordering colours. MEditorThemes::applyTheme applies them
// after the base theme, at startup: edits take effect on the next start.
//

#ifndef METEOR_ENGINE_EDITOR_THEME_COLORS_H
#define METEOR_ENGINE_EDITOR_THEME_COLORS_H

#include <array>

#include "imgui.h"
#include "core/utils/sstring.h"

class SEditorThemeColors
{
public:
    using Colors = std::array<ImVec4, ImGuiCol_COUNT>;

    [[nodiscard]] static SString getPath();

    // Overwrites the colours the file names; others are left as they are.
    // False if there is no (readable) file.
    static bool load(Colors& colors);
    static bool save(const Colors& colors);

    // Loads the file into ImGui's current style. False if there is none.
    static bool apply();

    [[nodiscard]] static Colors fromStyle(const ImGuiStyle& style);
};

#endif // METEOR_ENGINE_EDITOR_THEME_COLORS_H
