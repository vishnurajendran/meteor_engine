//
// table_data_asset_importer.cpp
//

#include "table_data_asset_importer.h"

#include "table_data_asset.h"
#include "core/memory/mnew.h"
#include "core/utils/logger.h"

bool MTableDataAssetImporter::registered = []() {
    addImporter(mnew<MTableDataAssetImporter>());
    return true;
}();

MAsset* MTableDataAssetImporter::importAsset(SString path, const pugi::xml_document& /*metaData*/)
{
    auto* asset = mnew<MTableDataAsset>(path);
    if (!asset->isValid())
    {
        MERROR("MTableDataAssetImporter::importAsset(): invalid table " + path);
        delete asset;
        return nullptr;
    }
    return asset;
}
