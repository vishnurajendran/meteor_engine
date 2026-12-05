//
// engine_settings_page.cpp
//
// Project Settings > Engine: the engine settings fields - editor window,
// shadows, physics engine limits. Read at startup, so changes apply after a
// restart. The editor's own state stored in the same file (MEditorSettings:
// theme name, last scene, camera) is not shown.
//

#include <string>
#include <unordered_set>

#include "core/engine/engine_statics.h"
#include "editor/editorwindows/settings/serialized_settings_page.h"

class MEngineSettingsPage final : public TSerializedSettingsPage<MEngineSettings>
{
public:
    MEngineSettingsPage()
        : TSerializedSettingsPage("Engine", 30, &MEngineStatics::getEngineSettings,
                                  &MEngineStatics::saveEngineSettings)
    {
    }

    [[nodiscard]] bool requiresRestart() const override { return true; }

protected:
    // Only fields MEngineSettings itself declares, minus the UI ones (UI page).
    [[nodiscard]] bool showField(const FieldBase& field) const override
    {
        if (field.name.rfind("ui", 0) == 0)
            return false;
        static const std::unordered_set<std::string> engineFields = [] {
            std::unordered_set<std::string> names;
            MEngineSettings defaults;
            for (const FieldBase* f : defaults.getFields())
                names.insert(f->name);
            return names;
        }();
        return engineFields.contains(field.name);
    }
};

EDITOR_REGISTER_SETTINGS_PAGE(SETTINGS_GROUP_PROJECT, MEngineSettingsPage)
