//
// settings_page.h
//
// A page in a settings window (MProjectSettingsWindow, MEditorSettingsWindow).
//
// A page registers itself with the window group it belongs to, so adding one
// needs no change to any window:
//
//     // physics_settings_page.cpp
//     EDITOR_REGISTER_SETTINGS_PAGE(SETTINGS_GROUP_PROJECT, MPhysicsSettingsPage)
//
// Pages edit a working copy of their settings: Save writes it, Revert throws
// the edits away. Most pages derive from TSerializedSettingsPage<T>, which
// draws a settings object's fields automatically.
//

#ifndef METEOR_ENGINE_SETTINGS_PAGE_H
#define METEOR_ENGINE_SETTINGS_PAGE_H

#include <functional>
#include <memory>
#include <vector>

#include "core/utils/sstring.h"

inline constexpr const char* SETTINGS_GROUP_PROJECT = "Project";
inline constexpr const char* SETTINGS_GROUP_EDITOR  = "Editor";

class ISettingsPage
{
public:
    virtual ~ISettingsPage() = default;

    [[nodiscard]] virtual SString getTitle() const = 0;
    // Order in the window's tab list: lower first, then by title.
    [[nodiscard]] virtual int getPriority() const { return 0; }

    // The page became the visible one.
    virtual void onShow() {}
    virtual void onDraw() = 0;

    // Unsaved edits. Read-only pages keep the defaults.
    [[nodiscard]] virtual bool isDirty() const { return false; }
    virtual bool save() { return true; }
    virtual void revert() {}

    // Saved changes on this page only take effect after an editor restart.
    [[nodiscard]] virtual bool requiresRestart() const { return false; }
};

class MSettingsPageRegistry
{
public:
    using Factory = std::function<std::unique_ptr<ISettingsPage>()>;

    static bool registerPage(const SString& group, Factory factory);

    // A new instance of every page in `group`, in tab order.
    [[nodiscard]] static std::vector<std::unique_ptr<ISettingsPage>> createPages(const SString& group);

private:
    struct SEntry
    {
        SString group;
        Factory factory;
    };
    static std::vector<SEntry>& entries();
};

#define EDITOR_REGISTER_SETTINGS_PAGE(Group, PageClass)                                     \
    [[maybe_unused]] static const bool meteorSettingsPageRegistered_##PageClass =           \
        MSettingsPageRegistry::registerPage(Group, []() -> std::unique_ptr<ISettingsPage> { \
            return std::make_unique<PageClass>();                                           \
        });

#endif // METEOR_ENGINE_SETTINGS_PAGE_H
