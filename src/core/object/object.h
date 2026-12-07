//
// object.h
//
#pragma once
#ifndef METEOR_ENGINE_OBJECT_H
#define METEOR_ENGINE_OBJECT_H

#include <vector>

#include "core/utils/sstring.h"
#include "object_class_macros.h" // DEFINE_MOBJECT_CLASS
#include "core/engine/scripting/script_binding_macros.h"

SCRIPT_BIND_CLASS()
class MObject
{
    DEFINE_OBJECT_CLASS(MObject)  // introduces virtual MTypeInfo typeInfo() const

public:
    MObject();
    virtual ~MObject() = default;

    SCRIPT_BIND_FUNC()
    SString getGUID() const;

    SCRIPT_BIND_FUNC()
    virtual SString toString() const;

    SCRIPT_BIND_FUNC()
    virtual bool equals(const MObject* obj) const;

    // Assets this object refers to, each as "guid:<id>" (or a bare asset path
    // for a reference that was never resolved). Never loads anything.
    // Default: every asset-reference field (DECLARE_FIELD with a TAssetRef) of
    // objects that are SerializedClassBase - entities, materials, settings.
    // Override to add references kept outside fields; call the base first.
    // Used by the editor's reference visualizer.
    [[nodiscard]] virtual std::vector<SString> getReferences() const;

    static void operator delete(void* ptr);

    SCRIPT_BIND_FUNC()
    void setName(const SString& newName) { name = newName; }

    SCRIPT_BIND_FUNC()
    SString getName() const { return name; }

    // Call markDirty() when the object's state changes and needs saving.
    // The editor uses isDirty() to show `*` indicators and to determine
    // which assets to save on Ctrl+Shift+S.
    SCRIPT_BIND_FUNC()
    void markDirty()         { dirty = true; }

    SCRIPT_BIND_FUNC()
    void clearDirty()        { dirty = false; }

    SCRIPT_BIND_FUNC()
    bool isDirty() const { return dirty; }

    // Editor undo only: an entity rebuilt by undoing its delete takes back
    // its old GUID, so history entries recorded against it still find it.
    void internal_setGUID(const SString& newGuid) { guid = newGuid; }

protected:
    SString guid;
    SString name;

private:
    bool dirty = false;
};

#endif // METEOR_ENGINE_OBJECT_H