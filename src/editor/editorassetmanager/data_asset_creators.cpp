//
// data_asset_creators.cpp
//
// Asset creators for data assets (asset_creator.h):
//
//   Create > Data > Data Table (.csv)   a table with a key column and one value
//                                       column; edit it in the Table Editor.
//

#include "asset_creator.h"
#include "asset_template_registry.h"
#include "editorassetmanager.h"
#include "core/engine/data/data_assets/table_data_asset.h"

namespace
{
    class MTableDataAssetCreator : public TAssetCreator<MTableDataAsset>
    {
    public:
        SString getExtension()   const override { return ".csv"; }
        SString getDisplayName() const override { return "Data Table"; }
        SString getMenuPath()    const override { return "Data/Data Table (.csv)"; }
        SString getDefaultName() const override { return "New_Table"; }

    protected:
        SString createTyped(MEditorAssetManager& manager, const SString& directory, const SString& name,
                            const SAssetInitialisationData&) override
        {
            SString stem = MAssetTemplateRegistry::toIdentifier(name.trimmed());
            if (stem.empty())
                stem = "Table";
            const SString path = manager.makeUniqueAssetPath(directory, stem, getExtension());

            // The first column is each row's key (MTableDataAsset::getValueByKey).
            const SString csv = MTableDataAsset::toCSV({ "Name", "Value" }, { { "Example", "0" } });
            return manager.writeAndImport(path, csv) ? path : SString();
        }
    };
}

REGISTER_ASSET_CREATOR(MTableDataAsset, MTableDataAssetCreator)
