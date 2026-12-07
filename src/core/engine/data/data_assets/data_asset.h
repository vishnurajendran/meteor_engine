//
// Created by ssj5v on 03-12-2026.
//

#ifndef DATA_ASSET_H
#define DATA_ASSET_H
#include "core/engine/assetmanagement/asset/asset.h"

// The base of all data asset classes (tables, ...): assets that hold data for
// gameplay code and scripts to read, loaded straight from their source file.
SCRIPT_BIND_CLASS()
class MDataAsset : public MAsset {
    DEFINE_OBJECT_SUBCLASS(MDataAsset)
public:
    explicit MDataAsset(const SString& path);
};

#endif //DATA_ASSET_H
