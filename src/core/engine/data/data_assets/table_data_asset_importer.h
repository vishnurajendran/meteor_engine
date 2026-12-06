//
// table_data_asset_importer.h
//
// Imports .csv files as MTableDataAsset.
//

#ifndef TABLE_DATA_ASSET_IMPORTER_H
#define TABLE_DATA_ASSET_IMPORTER_H

#include "core/engine/assetmanagement/assetmanager/assetimporter.h"
#include "default_engine_icon_paths.h"

class MTableDataAssetImporter : public MAssetImporter {
    DEFINE_OBJECT_SUBCLASS(MTableDataAssetImporter)
private:
    static bool registered;
public:
    MTableDataAssetImporter() = default;
    ~MTableDataAssetImporter() override = default;

    bool canImport(SString fileExtension) override { return fileExtension == "csv"; }
    MAsset* importAsset(SString path, const pugi::xml_document& metaData) override;
    [[nodiscard]] SString getIconPath() const override { return SEngineAssetIconPaths::HIGHRES_TEX_ASSET_UI_TABLEDATA_ASSET; }
};

#endif //TABLE_DATA_ASSET_IMPORTER_H
