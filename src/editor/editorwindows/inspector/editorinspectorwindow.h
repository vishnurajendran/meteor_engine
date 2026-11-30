//
// Created by Vishnu Rajendran on 2024-09-25.
//
#pragma once
#ifndef METEOR_ENGINE_EDITORINSPECTORWINDOW_H
#define METEOR_ENGINE_EDITORINSPECTORWINDOW_H

#include "editor/window/imgui/imguisubwindow.h"

class MSpatialEntity;

class MEditorInspectorWindow : public MImGuiSubWindow {
public:

private:
    DEFINE_OBJECT_SUBCLASS(MEditorInspectorWindow)
public:
    MEditorInspectorWindow();
    MEditorInspectorWindow(int x, int y);
    ~MEditorInspectorWindow() override;
    void onGui(float deltaTime) override;

private:
    // Undo for every inspector edit, whatever the drawer: the entity is
    // snapshotted when an interaction starts in this window (mouse press /
    // release over it or one of its popups, or a key while it has focus) and
    // compared once no widget is active any more. Only real changes are
    // recorded - one step per drag, text edit or click.
    void beginEditIfInteracting(MSpatialEntity* entity);
    void endEditIfIdle();
    void endEdit();
};


#endif //METEOR_ENGINE_EDITORINSPECTORWINDOW_H
