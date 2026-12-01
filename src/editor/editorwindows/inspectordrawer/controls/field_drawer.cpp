//
// field_drawer.cpp
//

#include "field_drawer.h"

#include <algorithm>
#include <cctype>
#include <functional>
#include <typeindex>
#include <unordered_map>

#include "inspector_field.h"
#include "misc/cpp/imgui_stdlib.h"
#include "core/utils/field_engine_types.h"
#include "data/field.h"

// Per-type widget, drawn inside a field row (except vectors, which lay out
// their own row). Returns true if the value changed.
using FieldWidgetFn = std::function<bool(FieldBase*, const SString& label)>;

static const std::unordered_map<std::type_index, FieldWidgetFn>& widgets()
{
    static const std::unordered_map<std::type_index, FieldWidgetFn> map =
    {
        { std::type_index(typeid(Field<float>)), [](FieldBase* f, const SString&) {
            auto* tf  = static_cast<Field<float>*>(f);
            float val = tf->get();
            if (!MInspectorField::DragFloat("##v", &val, 0.01f, 0.0f, 0.0f, "%.3f")) return false;
            tf->set(val);
            return true;
        }},
        { std::type_index(typeid(Field<int>)), [](FieldBase* f, const SString&) {
            auto* tf = static_cast<Field<int>*>(f);
            int   val = tf->get();
            if (!MInspectorField::DragInt("##v", &val)) return false;
            tf->set(val);
            return true;
        }},
        { std::type_index(typeid(Field<bool>)), [](FieldBase* f, const SString&) {
            auto* tf  = static_cast<Field<bool>*>(f);
            bool  val = tf->get();
            if (!ImGui::Checkbox("##v", &val)) return false;
            tf->set(val);
            return true;
        }},
        { std::type_index(typeid(Field<std::string>)), [](FieldBase* f, const SString&) {
            auto*       tf  = static_cast<Field<std::string>*>(f);
            std::string val = tf->get();
            if (!ImGui::InputText("##v", &val)) return false;
            tf->set(val);
            return true;
        }},
        { std::type_index(typeid(Field<SVector3>)), [](FieldBase* f, const SString& label) {
            auto*    tf  = static_cast<Field<SVector3>*>(f);
            SVector3 val = tf->get();
            if (!SFieldDrawer::drawVector3(label, val)) return false;
            tf->set(val);
            return true;
        }},
        { std::type_index(typeid(Field<SVector2>)), [](FieldBase* f, const SString& label) {
            auto*    tf  = static_cast<Field<SVector2>*>(f);
            SVector2 val = tf->get();
            if (!SFieldDrawer::drawVector2(label, val)) return false;
            tf->set(val);
            return true;
        }},
    };
    return map;
}

static bool drawsOwnRow(const std::type_index& type)
{
    return type == std::type_index(typeid(Field<SVector3>)) || type == std::type_index(typeid(Field<SVector2>));
}

bool SFieldDrawer::canDraw(const FieldBase* field)
{
    return field && widgets().contains(std::type_index(typeid(*field)));
}

bool SFieldDrawer::draw(FieldBase* field, const SString& label)
{
    if (!field)
        return false;
    const std::type_index type(typeid(*field));
    const auto it = widgets().find(type);
    if (it == widgets().end())
        return false;

    const SString rowLabel = label.empty() ? SString(displayName(field->name)) : label;
    if (drawsOwnRow(type))
        return it->second(field, rowLabel);

    bool changed = false;
    START_FIELD_DRAW(rowLabel.c_str())
        changed = it->second(field, rowLabel);
    END_FIELD_DRAW()
    return changed;
}

std::string SFieldDrawer::displayName(const std::string& fieldName)
{
    if (fieldName.empty())
        return fieldName;

    std::string result;
    result += static_cast<char>(std::toupper(static_cast<unsigned char>(fieldName[0])));
    for (size_t i = 1; i < fieldName.size(); ++i)
    {
        if (std::isupper(static_cast<unsigned char>(fieldName[i])) && std::islower(static_cast<unsigned char>(fieldName[i - 1])))
            result += ' ';
        result += fieldName[i];
    }
    return result;
}

bool SFieldDrawer::drawAxisRow(const SString& label, float* components, int count)
{
    static constexpr const char* kBadges[] = { "X", "Y", "Z" };
    static const ImVec4 kColors[] = {
        ImVec4(0.75f, 0.12f, 0.12f, 1.0f),
        ImVec4(0.12f, 0.65f, 0.12f, 1.0f),
        ImVec4(0.12f, 0.25f, 0.75f, 1.0f),
    };

    bool changed = false;
    START_FIELD_DRAW(label.c_str())
        // Split the value column evenly between the axes.
        const float gap    = ImGui::GetStyle().ItemInnerSpacing.x;
        const float badgeW = ImGui::GetFrameHeight();
        const float cellW  = (ImGui::GetContentRegionAvail().x - gap * (count - 1)) / count;

        for (int i = 0; i < count; ++i)
        {
            if (i > 0)
                ImGui::SameLine(0.0f, gap);
            ImGui::PushID(i);
            drawLabelBox(kBadges[i], kColors[i], badgeW);
            ImGui::SameLine(0.0f, 2.0f);
            ImGui::SetNextItemWidth(std::max(cellW - badgeW - 2.0f, 1.0f));
            if (MInspectorField::DragFloat("##v", &components[i], 0.1f, 0.0f, 0.0f, "%.2f"))
                changed = true;
            ImGui::PopID();
        }
    END_FIELD_DRAW()
    return changed;
}

void SFieldDrawer::drawLabelBox(const char* label, ImVec4 boxColor, float boxWidth)
{
    const float frameH = ImGui::GetFrameHeight();
    ImDrawList* dl     = ImGui::GetWindowDrawList();
    const ImVec2 pos   = ImGui::GetCursorScreenPos();

    dl->AddRectFilled(pos, ImVec2(pos.x + boxWidth, pos.y + frameH), ImGui::ColorConvertFloat4ToU32(boxColor), 0.0f);

    const ImVec2 textSize = ImGui::CalcTextSize(label);
    const ImVec2 textPos(pos.x + (boxWidth - textSize.x) * 0.5f, pos.y + (frameH - textSize.y) * 0.5f);
    dl->AddText(textPos, IM_COL32_WHITE, label);

    ImGui::Dummy(ImVec2(boxWidth, frameH));
}
