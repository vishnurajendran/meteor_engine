//
// asset_reference_map.cpp
//

#include "asset_reference_map.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <unordered_set>

#include "core/engine/assetmanagement/asset/asset.h"
#include "core/engine/assetmanagement/source/asset_source.h"
#include "core/utils/logger.h"
#include "core/utils/meteor_paths.h"

namespace fs = std::filesystem;

namespace
{
    const std::vector<SString> EMPTY_LIST;

    // v2: bare GUIDs are references too, so v1 maps are rescanned once.
    constexpr const char* FILE_HEADER    = "# meteor asset reference map v2";
    constexpr size_t      MAX_SCAN_BYTES = 32u * 1024u * 1024u;   // bigger files are data, not references
    constexpr size_t      BINARY_SNIFF   = 8192;                  // a NUL in here = binary file
    constexpr size_t      MAX_TOKEN      = 1024;

    // Characters that end a token: whitespace and the punctuation that
    // surrounds references in XML, Lua, JSON and the engine's own formats.
    bool isDelimiter(const char c)
    {
        switch (c)
        {
            case ' ': case '\t': case '\r': case '\n': case '\0':
            case '"': case '\'': case '`':
            case '<': case '>': case '=': case ',': case ';':
            case '(': case ')': case '[': case ']': case '{': case '}': case '|':
                return true;
            default:
                return false;
        }
    }

    bool isGuidChar(const char c)
    {
        return std::isxdigit(static_cast<unsigned char>(c)) || c == '-';
    }

    void mixStamp(uint64_t& hash, const uint64_t value)
    {
        hash ^= value + 0x9e3779b97f4a7c15ull + (hash << 6) + (hash >> 2);
    }

    // Inserts into a sorted list, keeping it sorted and free of duplicates.
    void insertSorted(std::vector<SString>& list, const SString& value)
    {
        const auto it = std::lower_bound(list.begin(), list.end(), value);
        if (it == list.end() || *it != value)
            list.insert(it, value);
    }
}

// ---------------------------------------------------------------------------
// Sync
// ---------------------------------------------------------------------------

void MAssetReferenceMap::sync(const IAssetSource& source, const std::map<SString, MAsset*>& assetsByPath)
{
    std::vector<SPathAndId> assets;
    assets.reserve(assetsByPath.size());
    for (const auto& [path, asset] : assetsByPath)
        if (asset && !asset->getAssetId().empty())
            assets.emplace_back(path, asset->getAssetId());
    sync(source, assets);
}

void MAssetReferenceMap::sync(const IAssetSource& source, const std::vector<SPathAndId>& assets)
{
    const auto started = std::chrono::steady_clock::now();
    // A different project was opened: its own saved map applies. (cleanup()
    // has already saved the old one to the old project.)
    if (!loaded || mapFile != filePath())
        load();

    // Registered assets right now: path -> GUID, for resolving path tokens.
    guidByPath.clear();
    registeredIds.clear();
    std::unordered_set<SString> live;
    for (const auto& [path, assetId] : assets)
    {
        guidByPath[path] = assetId;
        live.insert(assetId);
    }
    registeredIds = live;

    // Assets that are gone.
    std::vector<SString> removed;
    for (const auto& [assetId, entry] : entries)
        if (!live.contains(assetId))
            removed.push_back(assetId);
    for (const auto& assetId : removed)
        removeAsset(assetId);

    // New or changed assets.
    size_t rescanned = 0;
    for (const auto& [path, assetId] : assets)
    {
        const uint64_t stamp = computeStamp(source, path);
        const auto     it      = entries.find(assetId);
        if (it != entries.end() && stamp != 0 && it->second.stamp == stamp && it->second.path == path)
            continue;

        rescan(source, assetId, path);
        ++rescanned;
    }

    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - started).count();
    MLOG(SString::format("AssetReferenceMap:: {0} assets indexed, {1} rescanned, {2} removed ({3} ms)",
                         SString::fromInt(static_cast<int>(entries.size())),
                         SString::fromInt(static_cast<int>(rescanned)),
                         SString::fromInt(static_cast<int>(removed.size())),
                         SString::fromInt(static_cast<int>(ms))));
}

void MAssetReferenceMap::clear()
{
    entries.clear();
    usedBy.clear();
    mapFile = filePath();
    loaded  = true;   // don't read the old file back in
    dirty   = true;
    ++generation;
}

void MAssetReferenceMap::updateAsset(const IAssetSource& source, const SString& assetId, const SString& path)
{
    if (assetId.empty())
        return;
    if (!loaded)
        load();
    guidByPath[path] = assetId;
    registeredIds.insert(assetId);
    rescan(source, assetId, path);
}

void MAssetReferenceMap::removeAsset(const SString& assetId)
{
    const auto it = entries.find(assetId);
    if (it == entries.end())
        return;

    if (const auto pathIt = guidByPath.find(it->second.path); pathIt != guidByPath.end() && pathIt->second == assetId)
        guidByPath.erase(pathIt);
    registeredIds.erase(assetId);

    setUses(assetId, {});
    entries.erase(assetId);
    dirty = true;
    ++generation;
}

// ---------------------------------------------------------------------------
// Queries
// ---------------------------------------------------------------------------

const std::vector<SString>& MAssetReferenceMap::getUses(const SString& assetId) const
{
    const auto it = entries.find(assetId);
    return it != entries.end() ? it->second.uses : EMPTY_LIST;
}

const std::vector<SString>& MAssetReferenceMap::getUsedBy(const SString& assetId) const
{
    const auto it = usedBy.find(assetId);
    return it != usedBy.end() ? it->second : EMPTY_LIST;
}

std::vector<SString> MAssetReferenceMap::collectUsesRecursive(const std::vector<SString>& roots) const
{
    std::vector<SString>        result;
    std::unordered_set<SString> seen;
    std::deque<SString>         open(roots.begin(), roots.end());

    while (!open.empty())
    {
        SString assetId = std::move(open.front());
        open.pop_front();
        if (assetId.empty() || !seen.insert(assetId).second)
            continue;

        for (const auto& used : getUses(assetId))
            if (!seen.contains(used))
                open.push_back(used);
        result.push_back(std::move(assetId));
    }
    return result;
}

// ---------------------------------------------------------------------------
// Scanning
// ---------------------------------------------------------------------------

bool MAssetReferenceMap::looksLikeGuid(const std::string_view token)
{
    static constexpr size_t groups[] = { 8, 4, 4, 4 };
    size_t pos = 0;
    for (const size_t length : groups)
    {
        if (pos + length >= token.size() || token[pos + length] != '-')
            return false;
        for (size_t i = pos; i < pos + length; ++i)
            if (!std::isxdigit(static_cast<unsigned char>(token[i])))
                return false;
        pos += length + 1;
    }
    if (token.size() - pos < 12)
        return false;
    for (size_t i = pos; i < token.size(); ++i)
        if (!std::isxdigit(static_cast<unsigned char>(token[i])))
            return false;
    return true;
}

std::vector<SString> MAssetReferenceMap::scanText(const char* text, const size_t size,
                                                  const std::function<SString(const SString&)>& resolve,
                                                  const std::function<bool(const SString&)>&    isKnownGuid)
{
    std::vector<SString> found;
    size_t i = 0;
    while (i < size)
    {
        while (i < size && isDelimiter(text[i]))
            ++i;
        const size_t start = i;
        while (i < size && !isDelimiter(text[i]))
            ++i;

        const std::string_view token(text + start, i - start);
        if (token.size() < 3 || token.size() > MAX_TOKEN)
            continue;

        // "guid:<id>" - take the id up to the first non-GUID character.
        if (token.size() > 5 && token.compare(0, 5, "guid:") == 0)
        {
            size_t end = 5;
            while (end < token.size() && isGuidChar(token[end]))
                ++end;
            if (end > 5)
                found.emplace_back(std::string(token.substr(5, end - 5)));
            continue;
        }

        // A bare GUID: only one an asset is registered under counts.
        if (isKnownGuid && looksLikeGuid(token))
        {
            SString guid{ std::string(token) };
            if (isKnownGuid(guid))
                found.push_back(std::move(guid));
            continue;
        }

        // Anything that could be an asset path: a folder and an extension.
        if (token.find_first_of("/\\") == std::string_view::npos || token.find('.') == std::string_view::npos)
            continue;
        if (!resolve)
            continue;
        SString guid = resolve(MAssetPath::normalize(SString(std::string(token))));
        if (!guid.empty())
            found.push_back(std::move(guid));
    }

    std::sort(found.begin(), found.end());
    found.erase(std::unique(found.begin(), found.end()), found.end());
    return found;
}

void MAssetReferenceMap::rescan(const IAssetSource& source, const SString& assetId, const SString& path)
{
    std::string          text;
    std::vector<uint8_t> bytes;

    if (!isBinaryAssetPath(path) && source.readBytes(path, bytes) && bytes.size() <= MAX_SCAN_BYTES
        && std::memchr(bytes.data(), 0, std::min(bytes.size(), BINARY_SNIFF)) == nullptr)
    {
        text.assign(bytes.begin(), bytes.end());
    }

    // Import settings may reference other assets too.
    bytes.clear();
    if (source.readBytes(MAssetPath::metaPathFor(path), bytes))
    {
        text.push_back('\n');
        text.append(bytes.begin(), bytes.end());
    }

    std::vector<SString> uses = scanText(text.data(), text.size(),
                                         [this](const SString& p) { return resolvePath(p); },
                                         [this](const SString& g) { return registeredIds.contains(g); });
    std::erase(uses, assetId);   // an asset doesn't depend on itself

    SEntry& entry = entries[assetId];
    entry.path    = path;
    entry.stamp   = computeStamp(source, path);
    setUses(assetId, std::move(uses));
    dirty = true;
}

SString MAssetReferenceMap::resolvePath(const SString& path) const
{
    const auto it = guidByPath.find(path);
    return it != guidByPath.end() ? it->second : SString();
}

void MAssetReferenceMap::setUses(const SString& assetId, std::vector<SString> uses)
{
    SEntry& entry = entries[assetId];
    if (entry.uses == uses)
        return;

    for (const auto& old : entry.uses)
    {
        const auto it = usedBy.find(old);
        if (it == usedBy.end())
            continue;
        std::erase(it->second, assetId);
        if (it->second.empty())
            usedBy.erase(it);
    }

    entry.uses = std::move(uses);
    for (const auto& used : entry.uses)
        insertSorted(usedBy[used], assetId);
    dirty = true;
    ++generation;
}

void MAssetReferenceMap::rebuildUsedBy()
{
    usedBy.clear();
    for (const auto& [assetId, entry] : entries)
        for (const auto& used : entry.uses)
            insertSorted(usedBy[used], assetId);
}

uint64_t MAssetReferenceMap::computeStamp(const IAssetSource& source, const SString& path)
{
    uint64_t hash = 1469598103934665603ull;
    bool     any  = false;

    for (const SString& p : { path, MAssetPath::metaPathFor(path) })
    {
        const SString disk = source.getDiskPath(p);
        if (disk.empty())
            continue;

        std::error_code ec;
        const fs::path  file(disk.str());
        const auto      time = fs::last_write_time(file, ec);
        if (ec)
        {
            mixStamp(hash, 0xfeedull);   // missing (e.g. no meta yet) is a state too
            continue;
        }
        const auto size = fs::file_size(file, ec);
        mixStamp(hash, static_cast<uint64_t>(time.time_since_epoch().count()));
        mixStamp(hash, ec ? 0 : static_cast<uint64_t>(size));
        any = true;
    }
    if (!any)
        return 0;
    return hash == 0 ? 1 : hash;
}

bool MAssetReferenceMap::isBinaryAssetPath(const SString& path)
{
    // Formats that carry no engine references. Models are skipped too: their
    // internal file references (buffers, .mtl) are relative to the model, not
    // asset paths. Their .meta is still scanned.
    static const std::unordered_set<std::string> binary = {
        "png", "jpg", "jpeg", "tga", "bmp", "hdr", "exr", "dds", "ktx", "ktx2", "psd",
        "wav", "mp3", "ogg", "flac",
        "glb", "gltf", "fbx", "obj", "bin",
        "ttf", "otf",
    };
    const std::string& s   = path.str();
    const size_t       dot = s.find_last_of('.');
    if (dot == std::string::npos)
        return false;
    std::string ext = s.substr(dot + 1);
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return binary.contains(ext);
}

// ---------------------------------------------------------------------------
// Persistence
// ---------------------------------------------------------------------------

SString MAssetReferenceMap::filePath()
{
    return PROJECT_PATH(FILE_NAME);
}

void MAssetReferenceMap::load()
{
    loaded  = true;
    dirty   = false;
    mapFile = filePath();
    entries.clear();
    usedBy.clear();

    std::ifstream in(fs::path(mapFile.str()), std::ios::binary);
    if (!in)
        return;   // first run: everything gets scanned

    std::string line;
    std::getline(in, line);
    if (!line.empty() && line.back() == '\r')
        line.pop_back();
    if (line != FILE_HEADER)
    {
        MWARN("AssetReferenceMap:: unknown format in " + mapFile + ", rebuilding");
        dirty = true;
        return;
    }

    while (std::getline(in, line))
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty() || line[0] == '#')
            continue;

        // <guid> \t <stamp> \t <path> \t <uses,...>
        const size_t t1 = line.find('\t');
        const size_t t2 = t1 == std::string::npos ? t1 : line.find('\t', t1 + 1);
        const size_t t3 = t2 == std::string::npos ? t2 : line.find('\t', t2 + 1);
        if (t3 == std::string::npos)
            continue;

        SEntry entry;
        entry.stamp = std::strtoull(line.substr(t1 + 1, t2 - t1 - 1).c_str(), nullptr, 10);
        entry.path  = SString(line.substr(t2 + 1, t3 - t2 - 1));

        size_t pos = t3 + 1;
        while (pos < line.size())
        {
            size_t comma = line.find(',', pos);
            if (comma == std::string::npos)
                comma = line.size();
            if (comma > pos)
                entry.uses.emplace_back(line.substr(pos, comma - pos));
            pos = comma + 1;
        }
        entries[SString(line.substr(0, t1))] = std::move(entry);
    }
    rebuildUsedBy();
    ++generation;
}

bool MAssetReferenceMap::saveIfDirty()
{
    if (!dirty || !loaded)
        return true;

    // The file these entries came from, even if PROJECT_PATH has moved on.
    const fs::path file(mapFile.str());
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);

    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out)
    {
        MWARN("AssetReferenceMap:: could not write " + mapFile);
        return false;
    }

    // Sorted by GUID, so the file is stable between saves.
    std::vector<const SString*> ids;
    ids.reserve(entries.size());
    for (const auto& [assetId, entry] : entries)
        ids.push_back(&assetId);
    std::sort(ids.begin(), ids.end(), [](const SString* a, const SString* b) { return *a < *b; });

    out << FILE_HEADER << '\n';
    for (const SString* assetId : ids)
    {
        const SEntry& entry = entries.at(*assetId);
        out << assetId->str() << '\t' << entry.stamp << '\t' << entry.path.str() << '\t';
        for (size_t i = 0; i < entry.uses.size(); ++i)
            out << (i ? "," : "") << entry.uses[i].str();
        out << '\n';
    }

    dirty = !out.good();
    return out.good();
}
