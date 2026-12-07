//
// asset_reference_field.h
//
// Implemented by fields that hold an asset reference (Field<TAssetRef<T>>),
// so code can find an object's references by walking its fields without
// knowing each field's asset type. MObject::getReferences() uses it.
//

#ifndef ASSET_REFERENCE_FIELD_H
#define ASSET_REFERENCE_FIELD_H

#include "core/utils/sstring.h"

class IAssetReferenceField
{
public:
    virtual ~IAssetReferenceField() = default;

    // "guid:<id>", the bare path if only the path is known, or "" if the
    // field is empty. Does not resolve or load the asset.
    [[nodiscard]] virtual SString getAssetReference() const = 0;
};

#endif // ASSET_REFERENCE_FIELD_H
