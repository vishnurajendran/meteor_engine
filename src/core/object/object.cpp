#include "object.h"
#include "core/object/gc.h"
#include "core/memory/mnew.h"
#include "core/utils/guid.h"
#include "core/utils/logger.h"
#include "core/engine/assetmanagement/asset/asset_reference_field.h"
#include "data/serialized_class_base.h"

MObject::MObject()
{
    guid = SGuid::newGUID();
    name = "MObject";
    MVERBOSE(SString::format("Created MObject {0} ({1})", name, guid));
}

SString MObject::getGUID() const
{
    return guid;
}

SString MObject::toString() const
{
    return name + STR(" (GUID: ") + guid + STR(")");
}

bool MObject::equals(const MObject* obj) const
{
    return obj && obj->guid == guid;
}

std::vector<SString> MObject::getReferences() const
{
    std::vector<SString> references;
    const auto* serialized = dynamic_cast<const SerializedClassBase*>(this);
    if (!serialized)
        return references;

    for (const FieldBase* field : serialized->getFields())
    {
        const auto* refField = dynamic_cast<const IAssetReferenceField*>(field);
        if (!refField)
            continue;
        SString ref = refField->getAssetReference();
        if (!ref.empty())
            references.push_back(std::move(ref));
    }
    return references;
}

void MObject::operator delete(void* ptr)
{
    // The destructor has already run, so the object's members (name, guid)
    // must not be read here.
    // Objects from mnew<T>() go back to their type pool; anything else
    // (plain `new`, or mnew before the memory subsystem started) goes back to
    // the global heap.
    MMemory::releaseObject(ptr);
}
