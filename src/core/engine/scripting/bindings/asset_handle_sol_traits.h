//
// asset_handle_sol_traits.h
//
// Sol2 traits for TAssetHandle<MAsset> (MAssetHandle in Lua). Kept apart from
// asset_bindings.h so the generated binding shards can include it cheaply:
// like sstring_sol_traits.h, it must be seen before any binding code that
// passes asset handles to or from Lua.
//

#pragma once
#ifndef METEOR_ASSET_HANDLE_SOL_TRAITS_H
#define METEOR_ASSET_HANDLE_SOL_TRAITS_H

#include <sol/sol.hpp>
#include "core/engine/assetmanagement/asset/asset.h"
#include "core/engine/assetmanagement/asset/asset_handle.h"

// TAssetHandle has operator-> and operator*, so sol2 treats it as pointer-like
// and its automatic operators (==, tostring, ...) dereference it to MAsset,
// which has none - a compile error. Turn them off; the binding in
// asset_bindings.h defines == (same GUID) and tostring itself.
namespace sol {
    template <>
    struct is_automagical<TAssetHandle<MAsset>> : std::false_type {};
}

#endif // METEOR_ASSET_HANDLE_SOL_TRAITS_H
