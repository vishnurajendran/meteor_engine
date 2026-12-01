//
// editor_theme_colors.cpp
//

#include "editor_theme_colors.h"

#include <cstdio>
#include <filesystem>
#include <sstream>
#include <string>

#include "pugixml.hpp"

#include "core/utils/logger.h"
#include "core/utils/meteor_paths.h"

static constexpr const char* ROOT_NODE  = "theme_colors";
static constexpr const char* COLOR_NODE = "color";

SString SEditorThemeColors::getPath()
{
    return ENGINE_PATH("editor_settings/EditorThemeColors.xml");
}

SEditorThemeColors::Colors SEditorThemeColors::fromStyle(const ImGuiStyle& style)
{
    Colors colors;
    for (int i = 0; i < ImGuiCol_COUNT; ++i)
        colors[i] = style.Colors[i];
    return colors;
}

bool SEditorThemeColors::load(Colors& colors)
{
    const SString path = getPath();
    std::error_code ec;
    if (!std::filesystem::exists(path.str(), ec))
        return false;

    pugi::xml_document doc;
    if (!doc.load_file(path.c_str()))
    {
        MWARN(SString("Editor theme colours:: could not read ") + path);
        return false;
    }

    for (const pugi::xml_node node : doc.child(ROOT_NODE).children(COLOR_NODE))
    {
        const std::string name = node.attribute("name").as_string();
        for (int i = 0; i < ImGuiCol_COUNT; ++i)
        {
            if (name != ImGui::GetStyleColorName(i))
                continue;
            ImVec4 color = colors[i];
            std::istringstream in(node.attribute("value").as_string());
            in >> color.x >> color.y >> color.z >> color.w;
            if (in)
                colors[i] = color;
            break;
        }
    }
    return true;
}

bool SEditorThemeColors::save(const Colors& colors)
{
    const SString path = getPath();
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path.str()).parent_path(), ec);

    pugi::xml_document doc;
    pugi::xml_node     root = doc.append_child(ROOT_NODE);
    for (int i = 0; i < ImGuiCol_COUNT; ++i)
    {
        char value[64];
        std::snprintf(value, sizeof(value), "%.3f %.3f %.3f %.3f", colors[i].x, colors[i].y, colors[i].z, colors[i].w);
        pugi::xml_node node = root.append_child(COLOR_NODE);
        node.append_attribute("name")  = ImGui::GetStyleColorName(i);
        node.append_attribute("value") = value;
    }

    if (!doc.save_file(path.c_str()))
    {
        MERROR(SString("Editor theme colours:: could not write ") + path);
        return false;
    }
    return true;
}

bool SEditorThemeColors::apply()
{
    ImGuiStyle& style  = ImGui::GetStyle();
    Colors      colors = fromStyle(style);
    if (!load(colors))
        return false;
    for (int i = 0; i < ImGuiCol_COUNT; ++i)
        style.Colors[i] = colors[i];
    return true;
}
