//
// diff_patch.h
//
// Text diffs and patches. Wraps Google's diff-match-patch (the STL port,
// leutloff/diff-match-patch-cpp-stl) so nothing else depends on its API.
//
//     const SString undoPatch = SDiffPatch::diff(after, before);   // store this
//     ...
//     SString restored;
//     if (SDiffPatch::patch(after, undoPatch, restored))
//         ... restored == before
//
// Patches are plain text, safe to store or log. Applying is fuzzy: a patch
// still applies when the text has drifted a little from the one it was made
// against, as long as each change can be located.
//

#ifndef METEOR_DIFF_PATCH_H
#define METEOR_DIFF_PATCH_H

#include "core/utils/sstring.h"

class SDiffPatch
{
public:
    // A patch that turns `from` into `to`. Empty when they are equal.
    [[nodiscard]] static SString diff(const SString& from, const SString& to);

    // Applies `patch` to `text`. Returns false (outText left empty) if any
    // part of the patch couldn't be applied. An empty patch returns `text`.
    static bool patch(const SString& text, const SString& patch, SString& outText);
};

#endif // METEOR_DIFF_PATCH_H
