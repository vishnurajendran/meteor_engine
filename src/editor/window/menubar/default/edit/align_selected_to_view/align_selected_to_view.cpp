//
// Created by ssj5v on 22-01-2025.
//

#include "align_selected_to_view.h"
#include "core/engine/camera/camera_spatial_entity.h"
#include "editor/app/editorapplication.h"
#include "editor/window/menubar/menubartree.h"
#include "core/memory/mnew.h"
#include "editor/editor_utils/editor_utility_subsystem.h"

bool MAlignObjectToViewMenubarItem::registered = []()
{
    MMenubarTreeNode::registerItem(mnew<MAlignObjectToViewMenubarItem>());
    return true;
}();

SString MAlignObjectToViewMenubarItem::getPath() const
{
    return "Edit/Align object to view";
}

void MAlignObjectToViewMenubarItem::onSelect()
{
    const auto camera = MEditorApplication::getSceneCamera();
    const auto selected = MEditorApplication::SelectedObject;
    if (selected == nullptr)
        return;
    if (camera == nullptr)
        return;

    auto spatial = dynamic_cast<MSpatialEntity*>(selected);
    if (spatial == nullptr) return;

    UNDO_EDIT(spatial, SString("Align ") + spatial->getName() + " to View");
    spatial->setWorldPosition(camera->getWorldPosition());
    spatial->setWorldRotation(camera->getWorldRotation());
}
