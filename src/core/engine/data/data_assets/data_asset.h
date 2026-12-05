//
// Created by ssj5v on 03-12-2026.
//

#ifndef SERIALIZED_OBJECT_H
#define SERIALIZED_OBJECT_H
#include "core/engine/assetmanagement/asset/asset.h"
#include "core/object/object.h"
#include "data/serialized_class_base.h"

class MDataAsset : public MAsset, SerializedClassBase {
public:
    bool requestReload() override;

private:

};

#endif //SERIALIZED_OBJECT_H
