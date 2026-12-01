//
// settings_page.cpp
//

#include "settings_page.h"
#include "serialized_settings_page.h"

#include <algorithm>
#include <sstream>
#include <string>

#include "pugixml.hpp"

// ---- MSettingsPageRegistry ------------------------------------------------------------

std::vector<MSettingsPageRegistry::SEntry>& MSettingsPageRegistry::entries()
{
    // Construct-on-first-use: pages register during static initialisation.
    static std::vector<SEntry> list;
    return list;
}

bool MSettingsPageRegistry::registerPage(const SString& group, Factory factory)
{
    entries().push_back({ group, std::move(factory) });
    return true;
}

std::vector<std::unique_ptr<ISettingsPage>> MSettingsPageRegistry::createPages(const SString& group)
{
    std::vector<std::unique_ptr<ISettingsPage>> pages;
    for (const auto& entry : entries())
        if (entry.group == group)
            if (auto page = entry.factory())
                pages.push_back(std::move(page));

    std::ranges::stable_sort(pages, [](const auto& a, const auto& b) {
        if (a->getPriority() != b->getPriority())
            return a->getPriority() < b->getPriority();
        return a->getTitle().str() < b->getTitle().str();
    });
    return pages;
}

// ---- SSettingsState ---------------------------------------------------------------------

static std::string fieldText(const FieldBase* field)
{
    pugi::xml_document doc;
    pugi::xml_node     node = doc.append_child("f");
    field->write(node);
    std::ostringstream out;
    doc.save(out, "", pugi::format_raw);
    return out.str();
}

SString SSettingsState::capture(SerializedClassBase& settings)
{
    pugi::xml_document doc;
    pugi::xml_node     root = doc.append_child("root");
    settings.serialiseToNode(root);
    std::ostringstream out;
    doc.save(out, "", pugi::format_raw);
    return SString(out.str());
}

bool SSettingsState::restore(SerializedClassBase& settings, const SString& state)
{
    pugi::xml_document doc;
    if (!doc.load_string(state.c_str()) || !doc.child("root"))
        return false;

    const auto& fields = settings.getFields();
    std::vector<std::string> before;
    before.reserve(fields.size());
    for (const auto* field : fields)
        before.push_back(fieldText(field));

    settings.deserialiseFromNode(doc.child("root"));

    for (size_t i = 0; i < fields.size(); ++i)
        if (fieldText(fields[i]) != before[i])
            fields[i]->notifyChanged();
    return true;
}
