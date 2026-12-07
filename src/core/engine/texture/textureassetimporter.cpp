//
// Created by ssj5v on 12-10-2024.
//

#include "textureassetimporter.h"
#include "textureasset.h"
#include "core/memory/mnew.h"

const bool MTextureAssetImporter::registered = []() {
    addImporter(mnew<MTextureAssetImporter>());
    return true;
}();

bool MTextureAssetImporter::canImport(SString fileExtension) {
    return fileExtension == "png" || fileExtension == "jpg" || fileExtension == "jpeg";
}

MAsset* MTextureAssetImporter::importAsset(SString path, const pugi::xml_document& metaData)
{
    // Check for import settings in the meta file:
    //   <asset_id id="...">
    //       <textureImport>
    //           <filterMin>linear</filterMin>
    //           ...
    //       </textureImport>
    //   </asset_id>
    auto settingsNode = metaData.child("asset_id").child("textureImport");

    // Lightweight: the image is not read here (see MTextureAsset::onLoad), so
    // a broken file is reported on first use rather than at import.
    return settingsNode
        ? mnew<MTextureAsset>(path, settingsNode)
        : mnew<MTextureAsset>(path);
}