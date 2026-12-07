//
// Created by ssj5v on 27-09-2024.
//

#ifndef TEXTASSET_H
#define TEXTASSET_H
#include "core/engine/assetmanagement/asset/asset.h"

SCRIPT_BIND_CLASS()
class MTextAsset : public MAsset {
    DEFINE_OBJECT_SUBCLASS(MTextAsset)
private:
    SString text;
public:
    MTextAsset(const SString& path);

    SCRIPT_BIND_FUNC()
    SString getText() const;

    void setText(const SString& newText);
    bool save() override;

    bool requestReload() override { valid = loadFromSource(); return valid; }
private:
    bool loadFromSource();
};



#endif //TEXTASSET_H
