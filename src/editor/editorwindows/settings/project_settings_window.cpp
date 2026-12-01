//
// project_settings_window.cpp
//

#include "project_settings_window.h"

#include "editor/editorwindows/registry/editor_subwindow_registry.h"

EDITOR_REGISTER_SUBWINDOW("Project Settings", "Edit/Project Settings...", MProjectSettingsWindow)

MProjectSettingsWindow::MProjectSettingsWindow()
    : MSettingsWindow(760, 520)
{
    title = "Project Settings";
}
