//
// editor_settings_window.h
//
// File / Editor Settings...: settings of the editor itself, shared by every
// project (theme colours, about; plugins later). Pages register with
// SETTINGS_GROUP_EDITOR.
//

#ifndef METEOR_ENGINE_EDITOR_SETTINGS_WINDOW_H
#define METEOR_ENGINE_EDITOR_SETTINGS_WINDOW_H

#include "settings_window.h"

class MEditorSettingsWindow : public MSettingsWindow
{
    DEFINE_OBJECT_SUBCLASS(MEditorSettingsWindow)

public:
    MEditorSettingsWindow();

protected:
    [[nodiscard]] SString getPageGroup() const override { return SETTINGS_GROUP_EDITOR; }
};

#endif // METEOR_ENGINE_EDITOR_SETTINGS_WINDOW_H
