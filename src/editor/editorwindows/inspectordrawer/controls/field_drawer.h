//
// field_drawer.h
//
// Draws DECLARE_FIELD members as inspector rows ("Label | widget"), for any
// SerializedClassBase: the entity inspector's generic fields, settings pages,
// and anything else that wants a field UI without writing one.
//
//     for (FieldBase* field : settings->getFields())
//         if (SFieldDrawer::canDraw(field))
//         {
//             ImGui::PushID(field);
//             SFieldDrawer::draw(field);
//             ImGui::PopID();
//         }
//
// Values are written back through Field::set, so onChange callbacks fire.
// Supported: float, int, bool, std::string, SVector2, SVector3.
//

#ifndef METEOR_ENGINE_FIELD_DRAWER_H
#define METEOR_ENGINE_FIELD_DRAWER_H

#include <string>

#include "imgui.h"
#include "core/utils/glmhelper.h"
#include "core/utils/sstring.h"

struct FieldBase;

class SFieldDrawer
{
public:
    [[nodiscard]] static bool canDraw(const FieldBase* field);

    // Draws one field as a row. `label` defaults to displayName(field->name).
    // Returns true if the value changed. Unsupported types draw nothing.
    static bool draw(FieldBase* field, const SString& label = SString(""));

    // "dopplerStrength" -> "Doppler Strength"
    [[nodiscard]] static std::string displayName(const std::string& fieldName);

    // A row of `count` (2 or 3) X / Y / Z badge-prefixed drag floats.
    static bool drawAxisRow(const SString& label, float* components, int count);
    static bool drawVector3(const SString& label, SVector3& value) { return drawAxisRow(label, &value.x, 3); }
    static bool drawVector2(const SString& label, SVector2& value) { return drawAxisRow(label, &value.x, 2); }

    // A coloured box with a centred label, one frame high (the axis badges).
    static void drawLabelBox(const char* label, ImVec4 boxColor, float boxWidth);
};

#endif // METEOR_ENGINE_FIELD_DRAWER_H
