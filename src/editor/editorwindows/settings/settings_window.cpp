//
// settings_window.cpp
//

#include "settings_window.h"

#include <algorithm>
#include <cctype>
#include <string>

#include "imgui.h"
#include "editor/editorwindows/inspectordrawer/controls/inspector_field.h"

static constexpr float TAB_LIST_WIDTH = 190.0f;

static bool containsIgnoreCase(const std::string& text, const char* query)
{
    if (!query || !*query)
        return true;
    std::string a = text, b = query;
    std::ranges::transform(a, a.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::ranges::transform(b, b.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return a.find(b) != std::string::npos;
}

MSettingsWindow::MSettingsWindow(int x, int y)
    : MImGuiSubWindow(x, y)
{
    minSize = ImVec2(640, 420);
}

void MSettingsWindow::createPagesIfNeeded()
{
    // Not in the constructor: getPageGroup() is virtual.
    if (pagesCreated)
        return;
    pagesCreated = true;
    pages        = MSettingsPageRegistry::createPages(getPageGroup());
    if (!pages.empty())
        select(0);
}

void MSettingsWindow::select(int index)
{
    if (index < 0 || index >= static_cast<int>(pages.size()) || index == selected)
        return;
    selected = index;
    pages[selected]->onShow();
}

void MSettingsWindow::onGui(float /*deltaTime*/)
{
    createPagesIfNeeded();
    if (pages.empty())
    {
        ImGui::TextDisabled("No settings pages.");
        return;
    }

    drawTabList();
    ImGui::SameLine();
    drawPage();
}

void MSettingsWindow::drawTabList()
{
    ImGui::BeginChild("##tabs", ImVec2(TAB_LIST_WIDTH, 0), ImGuiChildFlags_Borders);

    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##search", "Search", search, sizeof(search));
    ImGui::Spacing();

    for (int i = 0; i < static_cast<int>(pages.size()); ++i)
    {
        ISettingsPage& page = *pages[i];
        const std::string title = page.getTitle().str();
        if (!containsIgnoreCase(title, search))
            continue;

        const std::string label = title + (page.isDirty() ? " *" : "") + "##" + std::to_string(i);
        if (ImGui::Selectable(label.c_str(), i == selected))
            select(i);
    }

    ImGui::EndChild();
}

void MSettingsWindow::drawPage()
{
    ISettingsPage& page = *pages[selected];

    ImGui::BeginGroup();

    const float footerHeight = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y * 2.0f;
    ImGui::BeginChild("##page", ImVec2(0, -footerHeight), ImGuiChildFlags_Borders);
    ImGui::TextUnformatted(page.getTitle().c_str());
    ImGui::Separator();
    ImGui::Spacing();
    if (page.requiresRestart())
    {
        MInspectorField::statusText(EInspectorStatus::Info, "Changes on this page apply after restarting the editor.");
        ImGui::Spacing();
    }
    // Labels are sized from this panel, not the whole window (the tab list
    // would otherwise eat the label column).
    MInspectorField::pushLayoutRoot();
    ImGui::PushID(selected);
    page.onDraw();
    ImGui::PopID();
    MInspectorField::popLayoutRoot();
    ImGui::EndChild();

    drawFooter(page);
    ImGui::EndGroup();
}

void MSettingsWindow::drawFooter(ISettingsPage& page)
{
    ImGui::Spacing();

    if (restartPending.contains(&page))
    {
        MInspectorField::statusText(EInspectorStatus::Warning, "Saved. Restart the editor to apply.");
        ImGui::SameLine();
    }

    const float buttonWidth = 90.0f;
    const float spacing     = ImGui::GetStyle().ItemSpacing.x;
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(),
                                  ImGui::GetWindowContentRegionMax().x - buttonWidth * 2.0f - spacing));

    const bool dirty = page.isDirty();
    ImGui::BeginDisabled(!dirty);
    if (ImGui::Button("Revert", ImVec2(buttonWidth, 0)))
        page.revert();
    ImGui::SameLine();
    if (ImGui::Button("Save", ImVec2(buttonWidth, 0)) && page.save() && page.requiresRestart())
        restartPending.insert(&page);
    ImGui::EndDisabled();
}
