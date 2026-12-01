//
// project_settings_window.h
//
// Edit / Project Settings...: the open project's settings (product, physics,
// engine). Pages register with SETTINGS_GROUP_PROJECT.
//

#ifndef METEOR_ENGINE_PROJECT_SETTINGS_WINDOW_H
#define METEOR_ENGINE_PROJECT_SETTINGS_WINDOW_H

#include "settings_window.h"

class MProjectSettingsWindow : public MSettingsWindow
{
    DEFINE_OBJECT_SUBCLASS(MProjectSettingsWindow)

public:
    MProjectSettingsWindow();

protected:
    [[nodiscard]] SString getPageGroup() const override { return SETTINGS_GROUP_PROJECT; }
};

#endif // METEOR_ENGINE_PROJECT_SETTINGS_WINDOW_H
