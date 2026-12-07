//
// Created by ssj5v on 12-10-2024.
//

#include "textureasset.h"

#include "GL/glew.h"
#include "SFML/Graphics/Image.hpp"
#include "core/engine/assetmanagement/source/asset_sources.h"
#include "core/utils/logger.h"
#include "pugixml.hpp"
#include <algorithm>
#include <vector>

// -- String <-> enum helpers (file-local) ----------------------------------------

static const char* filterMinToString(ETextureFilterMin f)
{
    switch (f) {
        case ETextureFilterMin::Nearest:              return "nearest";
        case ETextureFilterMin::Linear:               return "linear";
        case ETextureFilterMin::NearestMipmapNearest: return "nearest_mipmap_nearest";
        case ETextureFilterMin::LinearMipmapNearest:  return "linear_mipmap_nearest";
        case ETextureFilterMin::NearestMipmapLinear:  return "nearest_mipmap_linear";
        case ETextureFilterMin::LinearMipmapLinear:   return "linear_mipmap_linear";
    }
    return "linear";
}

static ETextureFilterMin stringToFilterMin(const char* s)
{
    SString str(s);
    if (str == "nearest")                return ETextureFilterMin::Nearest;
    if (str == "nearest_mipmap_nearest") return ETextureFilterMin::NearestMipmapNearest;
    if (str == "linear_mipmap_nearest")  return ETextureFilterMin::LinearMipmapNearest;
    if (str == "nearest_mipmap_linear")  return ETextureFilterMin::NearestMipmapLinear;
    if (str == "linear_mipmap_linear")   return ETextureFilterMin::LinearMipmapLinear;
    return ETextureFilterMin::Linear;
}

static const char* filterMagToString(ETextureFilterMag f)
{
    switch (f) {
        case ETextureFilterMag::Nearest: return "nearest";
        case ETextureFilterMag::Linear:  return "linear";
    }
    return "linear";
}

static ETextureFilterMag stringToFilterMag(const char* s)
{
    if (SString(s) == "nearest") return ETextureFilterMag::Nearest;
    return ETextureFilterMag::Linear;
}

static const char* wrapToString(ETextureWrap w)
{
    switch (w) {
        case ETextureWrap::Repeat:         return "repeat";
        case ETextureWrap::MirroredRepeat: return "mirrored_repeat";
        case ETextureWrap::ClampToEdge:    return "clamp_to_edge";
        case ETextureWrap::ClampToBorder:  return "clamp_to_border";
    }
    return "repeat";
}

static ETextureWrap stringToWrap(const char* s)
{
    SString str(s);
    if (str == "mirrored_repeat") return ETextureWrap::MirroredRepeat;
    if (str == "clamp_to_edge")   return ETextureWrap::ClampToEdge;
    if (str == "clamp_to_border") return ETextureWrap::ClampToBorder;
    return ETextureWrap::Repeat;
}

static const char* compressionToString(ETextureCompression c)
{
    switch (c) {
        case ETextureCompression::None: return "none";
        case ETextureCompression::DXT1: return "dxt1";
        case ETextureCompression::DXT5: return "dxt5";
    }
    return "none";
}

static ETextureCompression stringToCompression(const char* s)
{
    SString str(s);
    if (str == "dxt1") return ETextureCompression::DXT1;
    if (str == "dxt5") return ETextureCompression::DXT5;
    return ETextureCompression::None;
}

static const char* typeToString(ETextureType t)
{
    return t == ETextureType::UI ? "ui" : "default";
}

static ETextureType stringToType(const char* s)
{
    return SString(s) == "ui" ? ETextureType::UI : ETextureType::Default;
}

// -- GL enum helpers -----------------------------------------------------------

static GLenum toGLFilterMin(ETextureFilterMin f)
{
    switch (f) {
        case ETextureFilterMin::Nearest:              return GL_NEAREST;
        case ETextureFilterMin::Linear:               return GL_LINEAR;
        case ETextureFilterMin::NearestMipmapNearest: return GL_NEAREST_MIPMAP_NEAREST;
        case ETextureFilterMin::LinearMipmapNearest:  return GL_LINEAR_MIPMAP_NEAREST;
        case ETextureFilterMin::NearestMipmapLinear:  return GL_NEAREST_MIPMAP_LINEAR;
        case ETextureFilterMin::LinearMipmapLinear:   return GL_LINEAR_MIPMAP_LINEAR;
    }
    return GL_LINEAR;
}

static GLenum toGLFilterMag(ETextureFilterMag f)
{
    switch (f) {
        case ETextureFilterMag::Nearest: return GL_NEAREST;
        case ETextureFilterMag::Linear:  return GL_LINEAR;
    }
    return GL_LINEAR;
}

static GLenum toGLWrap(ETextureWrap w)
{
    switch (w) {
        case ETextureWrap::Repeat:         return GL_REPEAT;
        case ETextureWrap::MirroredRepeat: return GL_MIRRORED_REPEAT;
        case ETextureWrap::ClampToEdge:    return GL_CLAMP_TO_EDGE;
        case ETextureWrap::ClampToBorder:  return GL_CLAMP_TO_BORDER;
    }
    return GL_REPEAT;
}

static bool needsMipmaps(ETextureFilterMin f)
{
    return f == ETextureFilterMin::NearestMipmapNearest
        || f == ETextureFilterMin::LinearMipmapNearest
        || f == ETextureFilterMin::NearestMipmapLinear
        || f == ETextureFilterMin::LinearMipmapLinear;
}

// -- Bilinear resize helper ----------------------------------------------------
// CPU-side bilinear interpolation.  Runs once at import time.
// For a 4096→1024 downscale this is ~1 M pixel iterations - sub-millisecond.

static sf::Image resizeImage(const sf::Image& src, unsigned int newW, unsigned int newH)
{
    sf::Image dst({newW, newH});

    const auto srcSize = src.getSize();
    const float scaleX = (float)srcSize.x / (float)newW;
    const float scaleY = (float)srcSize.y / (float)newH;

    for (unsigned int y = 0; y < newH; ++y)
    {
        for (unsigned int x = 0; x < newW; ++x)
        {
            float fx = (x + 0.5f) * scaleX - 0.5f;
            float fy = (y + 0.5f) * scaleY - 0.5f;

            unsigned int x0 = std::max(0, (int)fx);
            unsigned int y0 = std::max(0, (int)fy);
            unsigned int x1 = std::min((int)x0 + 1, (int)srcSize.x - 1);
            unsigned int y1 = std::min((int)y0 + 1, (int)srcSize.y - 1);

            float dx = fx - (float)x0;
            float dy = fy - (float)y0;

            auto c00 = src.getPixel({x0, y0});
            auto c10 = src.getPixel({x1, y0});
            auto c01 = src.getPixel({x0, y1});
            auto c11 = src.getPixel({x1, y1});

            auto lerp = [](uint8_t a, uint8_t b, float t) -> uint8_t {
                return static_cast<uint8_t>(a + (b - a) * t);
            };

            sf::Color result(
                lerp(lerp(c00.r, c10.r, dx), lerp(c01.r, c11.r, dx), dy),
                lerp(lerp(c00.g, c10.g, dx), lerp(c01.g, c11.g, dx), dy),
                lerp(lerp(c00.b, c10.b, dx), lerp(c01.b, c11.b, dx), dy),
                lerp(lerp(c00.a, c10.a, dx), lerp(c01.a, c11.a, dx), dy)
            );

            dst.setPixel({ x, y} , result);
        }
    }
    return dst;
}

// -- Constructors --------------------------------------------------------------

MTextureAsset::MTextureAsset() : MAsset("") {}

// Lightweight load: only the import settings from the meta. The image is
// read and uploaded by onLoad() on first use.
MTextureAsset::MTextureAsset(const SString& path) : MAsset(path.c_str())
{
    markLazy();
}

MTextureAsset::MTextureAsset(const SString& path, const pugi::xml_node& importSettings)
    : MAsset(path.c_str())
{
    loadImportSettings(importSettings);
    markLazy();
}

MTexture* MTextureAsset::getTexture()
{
    ensureLoaded();
    return &texture;
}

size_t MTextureAsset::getMemoryFootprint() const
{
    if (!isLoaded())
        return 0;
    const auto size = const_cast<MTexture&>(texture).getCoreTexture()->getSize();
    double bytes = static_cast<double>(size.x) * size.y * 4.0;
    if (compression == ETextureCompression::DXT1)      bytes /= 8.0;   // 0.5 B/px
    else if (compression == ETextureCompression::DXT5) bytes /= 4.0;   // 1 B/px
    if (needsMipmaps(filterMin))
        bytes *= 4.0 / 3.0;
    return static_cast<size_t>(bytes);
}

bool MTextureAsset::onLoad()
{
    return loadWithSettings();
}

void MTextureAsset::onUnload()
{
    // Destroys the GL texture. The MTexture object itself stays, so pointers
    // to it remain valid and see an empty texture until the next load.
    *texture.getCoreTexture() = sf::Texture();
}

bool MTextureAsset::requestReload()
{
    // Not loaded yet: nothing to rebuild, the next use reads the new file
    // with the current import settings.
    if (getLoadState() == EAssetLoadState::Unloaded)
        return true;
    if (!isLazy() || getLoadState() == EAssetLoadState::Ready)
    {
        setLoadResult(loadWithSettings());
        return valid;
    }
    // Failed before: try again from scratch.
    markLazy();
    return ensureLoaded();
}

// -- Core load path ------------------------------------------------------------

bool MTextureAsset::loadWithSettings()
{
    std::vector<uint8_t> bytes;
    if (!MAssetSources::getActive()->readBytes(path, bytes) || bytes.empty())
    {
        MERROR("MTextureAsset: failed to read image " + path);
        return false;
    }

    // UI textures always take the CPU path: their alpha is premultiplied there.
    bool needsProcessing = (maxImportSize > 0)
                        || (compression != ETextureCompression::None)
                        || (type == ETextureType::UI);

    if (!needsProcessing)
    {
        // Fast path - SFML decodes and uploads directly, then apply GL params
        if (!texture.getCoreTexture()->loadFromMemory(bytes.data(), bytes.size(), usesSrgbStorage()))
        {
            MERROR("MTextureAsset: failed to decode image " + path);
            return false;
        }

        applyGLParams();
        return true;
    }

    // Slow path - decode to CPU (sf::Image) so we can resize / compress
    sf::Image img;
    if (!img.loadFromMemory(bytes.data(), bytes.size()))
    {
        MERROR("MTextureAsset: failed to decode image " + path);
        return false;
    }

    // -- Resize ------------------------------------------------------------
    if (maxImportSize > 0)
    {
        auto sz = img.getSize();
        if (sz.x > (unsigned int)maxImportSize || sz.y > (unsigned int)maxImportSize)
        {
            float scale = (float)maxImportSize / (float)std::max(sz.x, sz.y);
            unsigned int newW = std::max(1u, (unsigned int)(sz.x * scale));
            unsigned int newH = std::max(1u, (unsigned int)(sz.y * scale));
            img = resizeImage(img, newW, newH);
        }
    }

    // -- Premultiply (UI) ---------------------------------------------------
    // RmlUi blends with premultiplied alpha. Multiplying the stored sRGB values
    // by alpha matches its own loader and keeps transparent edges from showing
    // the dark fringe straight alpha would give.
    if (type == ETextureType::UI)
    {
        const auto sz = img.getSize();
        std::vector<std::uint8_t> pixels(img.getPixelsPtr(), img.getPixelsPtr() + sz.x * sz.y * 4);
        for (size_t i = 0; i + 3 < pixels.size(); i += 4)
        {
            const unsigned a = pixels[i + 3];
            for (size_t c = 0; c < 3; ++c)
                pixels[i + c] = static_cast<std::uint8_t>((pixels[i + c] * a + 127) / 255);
        }
        img = sf::Image(sz, pixels.data());
    }

    // Upload to sf::Texture (GPU as RGBA8, or SRGB8_ALPHA8 for colour textures)
    if (!texture.getCoreTexture()->loadFromImage(img, usesSrgbStorage()))
    {
        MERROR("MTextureAsset: failed to create texture from image " + path);
        return false;
    }

    // -- Compression -------------------------------------------------------
    // Re-upload the same pixel data with a compressed internal format on the
    // same GL handle.  The driver compresses on the fly.
    //
    // CAVEAT: This modifies the GL texture behind SFML's back.  sf::Texture
    //         still thinks the format is RGBA8.  Calling copyToImage() on a
    //         compressed texture would produce incorrect results.  Nothing in
    //         the current codebase does that for regular textures, but this
    //         is worth knowing for future work.
    if (compression != ETextureCompression::None)
    {
        auto sz = img.getSize();
        const bool s = usesSrgbStorage();
        GLenum internalFmt = s ? GL_SRGB8_ALPHA8 : GL_RGBA8;
        if (compression == ETextureCompression::DXT1)
            internalFmt = s ? GL_COMPRESSED_SRGB_S3TC_DXT1_EXT
                            : GL_COMPRESSED_RGB_S3TC_DXT1_EXT;
        else if (compression == ETextureCompression::DXT5)
            internalFmt = s ? GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT
                            : GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;

        glBindTexture(GL_TEXTURE_2D, texture.getTextureID());
        glTexImage2D(GL_TEXTURE_2D, 0, internalFmt,
                     sz.x, sz.y, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.getPixelsPtr());
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    applyGLParams();
    return true;
}

// -- GL parameter application --------------------------------------------------

void MTextureAsset::applyGLParams()
{
    unsigned int texId = texture.getTextureID();
    if (texId == 0) return;

    glBindTexture(GL_TEXTURE_2D, texId);

    // Generate mipmaps before setting the filter if a mipmap mode is selected
    if (needsMipmaps(filterMin))
        glGenerateMipmap(GL_TEXTURE_2D);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, toGLFilterMin(filterMin));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, toGLFilterMag(filterMag));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S,     toGLWrap(wrapS));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T,     toGLWrap(wrapT));

    // Raw sRGB values by default; see bindForRendering().
    if (usesSrgbStorage())
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SRGB_DECODE_EXT, GL_SKIP_DECODE_EXT);

    glBindTexture(GL_TEXTURE_2D, 0);
}

// -- Colour-space aware binding -------------------------------------------------

namespace
{
    // Textures switched to decode-on-sample during the current pipeline run.
    std::vector<unsigned int> g_decodingTextures;
}

bool MTextureAsset::usesSrgbStorage() const
{
    // Without EXT_texture_sRGB_decode we could not keep the UI showing raw
    // values, so fall back to plain RGBA8 (no decode, the old behaviour).
    // UI textures hold raw sRGB values the UI draws as-is: plain RGBA8.
    return srgb && type != ETextureType::UI && GLEW_EXT_texture_sRGB_decode;
}

void MTextureAsset::bindForRendering(unsigned int textureUnit)
{
    const unsigned int texId = texture.getTextureID();
    glActiveTexture(GL_TEXTURE0 + textureUnit);
    glBindTexture(GL_TEXTURE_2D, texId);

    if (texId != 0 && usesSrgbStorage())
    {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SRGB_DECODE_EXT, GL_DECODE_EXT);
        g_decodingTextures.push_back(texId);
    }
}

void MTextureAsset::endRenderingDecode()
{
    if (g_decodingTextures.empty()) return;

    // DSA so no texture binding is disturbed. A texture deleted mid-frame
    // just raises a harmless GL_INVALID_OPERATION here.
    for (unsigned int texId : g_decodingTextures)
        glTextureParameteri(texId, GL_TEXTURE_SRGB_DECODE_EXT, GL_SKIP_DECODE_EXT);
    g_decodingTextures.clear();
}

// -- Import settings persistence -----------------------------------------------

void MTextureAsset::loadImportSettings(const pugi::xml_node& node)
{
    if (!node) return;

    if (auto n = node.child("filterMin"))   filterMin   = stringToFilterMin(n.text().as_string());
    if (auto n = node.child("filterMag"))   filterMag   = stringToFilterMag(n.text().as_string());
    if (auto n = node.child("wrapS"))       wrapS       = stringToWrap(n.text().as_string());
    if (auto n = node.child("wrapT"))       wrapT       = stringToWrap(n.text().as_string());
    if (auto n = node.child("maxSize"))     maxImportSize = n.text().as_int(0);
    if (auto n = node.child("compression")) compression = stringToCompression(n.text().as_string());
    if (auto n = node.child("srgb"))        srgb        = n.text().as_bool(true);
    if (auto n = node.child("type"))        type        = stringToType(n.text().as_string());
}

bool MTextureAsset::saveImportSettings()
{
    auto target = MAssetSources::getWritable();
    if (!target)
    {
        MERROR("MTextureAsset::saveImportSettings - active asset source is read-only: " + path);
        return false;
    }

    // Read existing meta so the GUID and anything else in it is preserved.
    pugi::xml_document doc;
    target->readMeta(path, doc);

    auto root = doc.child("asset_id");
    if (!root)
    {
        MERROR("MTextureAsset::saveImportSettings - meta file missing <asset_id> root: " + path);
        return false;
    }

    // Remove old settings node if present, then write fresh
    root.remove_child("textureImport");
    auto settings = root.append_child("textureImport");

    settings.append_child("filterMin").text().set(filterMinToString(filterMin));
    settings.append_child("filterMag").text().set(filterMagToString(filterMag));
    settings.append_child("wrapS").text().set(wrapToString(wrapS));
    settings.append_child("wrapT").text().set(wrapToString(wrapT));
    settings.append_child("maxSize").text().set(maxImportSize);
    settings.append_child("compression").text().set(compressionToString(compression));
    settings.append_child("srgb").text().set(srgb);
    settings.append_child("type").text().set(typeToString(type));

    return target->writeMeta(path, doc);
}