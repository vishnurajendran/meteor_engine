//
// entity_snapshot.cpp
//

#include "entity_snapshot.h"

#include <algorithm>
#include <sstream>
#include <string>

#include "pugixml.hpp"

#include "entity_clipboard.h"
// spatial.h before anything that pulls in scene.h (MObjectPtr<MSpatialEntity>
// needs the complete type).
#include "core/engine/entities/spatial/spatial.h"
#include "core/engine/scene/scene.h"
#include "core/engine/scene/scenemanager.h"

static constexpr const char* STATE_NODE = "entity_state";

static std::string toText(const pugi::xml_document& doc)
{
    std::ostringstream out;
    doc.save(out, "  ");   // one node per line: patches stay small and readable
    return out.str();
}

// One field on its own, as text: compared before / after a restore.
static std::string fieldText(const FieldBase* field)
{
    pugi::xml_document doc;
    pugi::xml_node     node = doc.append_child("f");
    field->write(node);
    return toText(doc);
}

// ---- State ---------------------------------------------------------------------------

SString SEntitySnapshot::capture(MSpatialEntity* entity)
{
    if (!entity)
        return SString("");

    pugi::xml_document doc;
    pugi::xml_node     node = doc.append_child(STATE_NODE);
    entity->serialiseToNode(node);
    return SString(toText(doc));
}

bool SEntitySnapshot::apply(MSpatialEntity* entity, const SString& state)
{
    if (!entity)
        return false;

    pugi::xml_document doc;
    if (!doc.load_string(state.c_str()))
        return false;
    const pugi::xml_node node = doc.child(STATE_NODE);
    if (!node)
        return false;

    // Enabled first, through setEnabled: loading only sets the flag, and
    // children / components wouldn't hear about it.
    const bool enabled = node.attribute("enabled").as_bool(entity->getEnabled());
    if (enabled != entity->getEnabled())
        entity->setEnabled(enabled);

    const auto& fields = entity->getFields();
    std::vector<std::string> before;
    before.reserve(fields.size());
    for (const auto* field : fields)
        before.push_back(fieldText(field));

    entity->deserialiseFromNode(node);

    for (size_t i = 0; i < fields.size(); ++i)
        if (fieldText(fields[i]) != before[i])
            fields[i]->notifyChanged();

    return true;
}

// ---- Placement ------------------------------------------------------------------------

SEntityPlacement SEntitySnapshot::placementOf(MSpatialEntity* entity)
{
    SEntityPlacement placement;
    if (!entity)
        return placement;

    if (MSpatialEntity* parent = entity->getParent())
    {
        placement.parentGuid = parent->getGUID();
        const auto& siblings = parent->getChildren();
        const auto  it       = std::ranges::find(siblings, entity);
        placement.index      = it == siblings.end() ? -1 : static_cast<int>(it - siblings.begin());
    }
    else if (MScene* scene = activeScene())
    {
        const auto& roots = scene->getRootEntities();
        const auto  it    = std::ranges::find(roots, entity);
        placement.index   = it == roots.end() ? -1 : static_cast<int>(it - roots.begin());
    }
    return placement;
}

bool SEntitySnapshot::moveTo(MSpatialEntity* entity, const SEntityPlacement& placement)
{
    if (!entity)
        return false;

    if (!placement.parentGuid.empty())
    {
        MSpatialEntity* parent = findEntity(placement.parentGuid);
        if (!parent || MEntityClipboard::isSelfOrDescendant(parent, entity))
            return false;
        // insertChildAt clamps to [0, count]; -1 means the end.
        const int count = static_cast<int>(parent->getChildren().size());
        parent->insertChildAt(entity, placement.index < 0 ? count : placement.index);
        return true;
    }

    MScene* scene = activeScene();
    if (!scene)
        return false;
    const int count = static_cast<int>(scene->getRootEntities().size());
    scene->insertRootEntityAt(entity, placement.index < 0 ? count : placement.index);
    return true;
}

// ---- Lookup ---------------------------------------------------------------------------

MScene* SEntitySnapshot::activeScene()
{
    auto* sceneManager = MEngineSubsystemRegistry::getSubsystem<MSceneManager>();
    return sceneManager ? sceneManager->getActiveScene() : nullptr;
}

MSpatialEntity* SEntitySnapshot::findEntity(const SString& guid)
{
    MScene* scene = activeScene();
    if (!scene || guid.empty())
        return nullptr;
    for (const auto& [key, ptr] : scene->getAllEntities())
    {
        MSpatialEntity* entity = ptr.get();
        if (entity && !entity->hasExited() && !scene->isMarkedForDestroy(entity) && entity->getGUID() == guid)
            return entity;
    }
    return nullptr;
}

void SEntitySnapshot::collectSubtree(MSpatialEntity* root, std::vector<MSpatialEntity*>& out)
{
    if (!root)
        return;
    out.push_back(root);
    for (auto* child : root->getChildren())
        collectSubtree(child, out);
}
