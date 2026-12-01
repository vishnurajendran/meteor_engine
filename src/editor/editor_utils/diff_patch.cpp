//
// diff_patch.cpp
//

#include "diff_patch.h"

#include <string>

#include "diff_match_patch.h"

using SDiffMatchPatch = diff_match_patch<std::string>;

SString SDiffPatch::diff(const SString& from, const SString& to)
{
    if (from == to)
        return SString("");

    SDiffMatchPatch dmp;
    auto patches = dmp.patch_make(from.str(), to.str());
    return SString(dmp.patch_toText(patches));
}

bool SDiffPatch::patch(const SString& text, const SString& patch, SString& outText)
{
    outText = SString("");
    if (patch.empty())
    {
        outText = text;
        return true;
    }

    SDiffMatchPatch dmp;
    try
    {
        auto patches = dmp.patch_fromText(patch.str());
        auto result  = dmp.patch_apply(patches, text.str());
        for (const bool applied : result.second)
            if (!applied)
                return false;
        outText = SString(result.first);
        return true;
    }
    catch (...)
    {
        // patch_fromText throws on malformed patch text.
        return false;
    }
}
