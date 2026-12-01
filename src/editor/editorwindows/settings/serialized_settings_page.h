//
// serialized_settings_page.h
//
// TSerializedSettingsPage<T>: a settings page for any SerializedClassBase.
// Draws every field it can (SFieldDrawer) and keeps Save / Revert working:
//
//   - the settings object is edited directly; the page remembers its state
//     at the last save (serialised text), so
//   - isDirty() compares the current state with that,
//   - revert() loads it back (firing the changed fields' callbacks),
//   - save() calls the page's saver, which writes the file.
//
// Subclasses hide fields (showField) and draw anything the field drawer
// can't (drawExtra); call markEdited() after changing the object there.
//

#ifndef METEOR_ENGINE_SERIALIZED_SETTINGS_PAGE_H
#define METEOR_ENGINE_SERIALIZED_SETTINGS_PAGE_H

#include <functional>
#include <utility>

#include "imgui.h"
#include "settings_page.h"
#include "data/serialized_class_base.h"
#include "editor/editorwindows/inspectordrawer/controls/field_drawer.h"

// Serialised state of a settings object, for comparing and restoring.
class SSettingsState
{
public:
    [[nodiscard]] static SString capture(SerializedClassBase& settings);
    // Loads `state` into `settings`, then notifies every field whose value changed.
    static bool restore(SerializedClassBase& settings, const SString& state);
};

template <typename T>
class TSerializedSettingsPage : public ISettingsPage
{
public:
    using Getter = std::function<T*()>;
    using Saver  = std::function<bool()>;

    TSerializedSettingsPage(SString title, int priority, Getter getter, Saver saver)
        : title(std::move(title)), priority(priority), getter(std::move(getter)), saver(std::move(saver))
    {
        if (T* settings = this->getter())
            savedState = SSettingsState::capture(*settings);
    }

    [[nodiscard]] SString getTitle() const override { return title; }
    [[nodiscard]] int     getPriority() const override { return priority; }

    void onDraw() override
    {
        T* settings = getter();
        if (!settings)
        {
            ImGui::TextDisabled("These settings are not loaded.");
            return;
        }

        for (FieldBase* field : settings->getFields())
        {
            if (!showField(*field) || !SFieldDrawer::canDraw(field))
                continue;
            ImGui::PushID(field);
            if (SFieldDrawer::draw(field))
                markEdited();
            ImGui::PopID();
        }
        drawExtra(*settings);
    }

    [[nodiscard]] bool isDirty() const override { return dirty; }

    bool save() override
    {
        T* settings = getter();
        if (!settings || !saver || !saver())
            return false;
        savedState = SSettingsState::capture(*settings);
        dirty      = false;
        return true;
    }

    void revert() override
    {
        if (T* settings = getter())
            SSettingsState::restore(*settings, savedState);
        dirty = false;
    }

protected:
    [[nodiscard]] virtual bool showField(const FieldBase& /*field*/) const { return true; }
    virtual void drawExtra(T& /*settings*/) {}

    // After any change to the settings object: re-checks whether it differs
    // from the saved state (an edit changed back counts as clean).
    void markEdited()
    {
        if (T* settings = getter())
            dirty = SSettingsState::capture(*settings) != savedState;
    }

private:
    SString title;
    int     priority = 0;
    Getter  getter;
    Saver   saver;
    SString savedState;
    bool    dirty = false;
};

#endif // METEOR_ENGINE_SERIALIZED_SETTINGS_PAGE_H
