//
// editor_settings_window.cpp
//

#include "editor_settings_window.h"

#include "editor/editorwindows/registry/editor_subwindow_registry.h"

EDITOR_REGISTER_SUBWINDOW("Editor Settings", "File/Editor Settings...", MEditorSettingsWindow)

MEditorSettingsWindow::MEditorSettingsWindow()
    : MSettingsWindow(700, 480)
{
    title = "Editor Settings";
}
