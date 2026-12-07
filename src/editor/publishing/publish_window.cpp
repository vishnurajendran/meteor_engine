//
// publish_window.cpp
//

#include "publish_window.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_set>

#include "ImGuiFileDialog.h"
#include "imgui.h"

#include "core/application/application.h"
#include "core/engine/assetmanagement/asset/asset.h"
#include "core/engine/assetmanagement/assetmanager/assetmanager.h"
#include "core/engine/assetmanagement/source/asset_source.h"
#include "core/engine/scene/scenemanager.h"
#include "core/engine/subsystem/subsystem_registry.h"
#include "core/utils/logger.h"
#include "editor/app/editorapplication.h"
#include "editor/editorassetmanager/editorassetmanager.h"
#include "editor/editorscenemanager/editorscenemanager.h"
#include "editor/editorassetmanager/references/asset_reference_map.h"
#include "game_publisher.h"

namespace
{
    constexpr float       PAGE_LIST_WIDTH = 170.0f;
    constexpr const char* FOLDER_DIALOG   = "PublishOutputFolderDlg";
    constexpr const char* ENGINE_FOLDER   = "meteor_assets/";

    const char* pageName(const int page)
    {
        static const char* names[] = { "Basic", "Scenes", "Assets", "Packaging", "Summary" };
        return names[page];
    }

    void copyToBuffer(char* buffer, const size_t size, const SString& value)
    {
        std::strncpy(buffer, value.c_str(), size - 1);
        buffer[size - 1] = '\0';
    }

    bool containsIgnoreCase(const std::string& text, const char* query)
    {
        if (!query || !*query)
            return true;
        std::string a = text, b = query;
        for (auto& c : a) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        for (auto& c : b) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return a.find(b) != std::string::npos;
    }

    MEditorApplication* editorApp()
    {
        return dynamic_cast<MEditorApplication*>(MApplication::getAppInstance());
    }

    MEditorAssetManager* editorAssets()
    {
        return dynamic_cast<MEditorAssetManager*>(MEngineSubsystemRegistry::getSubsystem<IAssetManagerSubsystem>());
    }

    // Section title inside a page.
    void sectionHeader(const char* text)
    {
        ImGui::Spacing();
        ImGui::TextUnformatted(text);
        ImGui::Separator();
        ImGui::Spacing();
    }

    void hint(const char* text)
    {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("%s", text);
        ImGui::PopTextWrapPos();
    }
}

MPublishWindow::MPublishWindow() : MPublishWindow(820, 560) {}

MPublishWindow::MPublishWindow(const int x, const int y) : MImGuiSubWindow(x, y)
{
    title   = "Publish Game";
    minSize = ImVec2(680, 440);
    setOpen(false, false);
}

void MPublishWindow::openFromProject()
{
    loadFromProject();
    page = EPage::Basic;
    setOpen(true);
}

// ---------------------------------------------------------------------------
// Form <-> project
// ---------------------------------------------------------------------------

void MPublishWindow::loadFromProject()
{
    publishError = SString();
    dirty        = false;
    projectDirty = true;
    planDirty    = true;

    auto* app    = editorApp();
    auto* assets = editorAssets();
    if (!app || !assets)
        return;

    const auto& d = app->getProjectManager().getDescriptor();
    copyToBuffer(outputBuffer,    sizeof(outputBuffer),    d.publishOutputDirectory.empty() ? SString("Builds") : d.publishOutputDirectory);
    copyToBuffer(nameBuffer,      sizeof(nameBuffer),      d.name);
    copyToBuffer(versionBuffer,   sizeof(versionBuffer),   d.version);
    copyToBuffer(publisherBuffer, sizeof(publisherBuffer), d.publisher);
    buildNumber    = d.buildNumber;
    maxPakSizeMB   = d.maxPakSizeMB > 0 ? d.maxPakSizeMB : 512;
    packEverything = d.publishPackEverything;

    refreshProject(*assets);

    // Scenes: what was ticked last time; a project never published this way
    // starts with every scene ticked.
    tickedScenes.clear();
    if (d.publishScenesSet)
    {
        for (const auto& scene : d.publishScenes)
            if (std::find(scenes.begin(), scenes.end(), scene) != scenes.end())
                tickedScenes.insert(scene);
    }
    else
    {
        tickedScenes.insert(scenes.begin(), scenes.end());
    }

    startupScene = d.startupScene;
    if (std::find(scenes.begin(), scenes.end(), startupScene) == scenes.end())
        startupScene = scenes.empty() ? SString() : scenes.front();
    if (!startupScene.empty())
        tickedScenes.insert(startupScene);

    tickedFolders = std::set<SString>(d.alwaysPackFolders.begin(), d.alwaysPackFolders.end());
    refreshProject(*assets);   // the configured folders join the found ones
}

void MPublishWindow::saveToProject()
{
    auto* app = editorApp();
    if (!app)
        return;

    auto& d = app->getProjectManager().getMutableDescriptor();
    d.name                   = SString(nameBuffer);
    d.publishOutputDirectory = SString(outputBuffer);
    d.version                = SString(versionBuffer);
    d.buildNumber            = buildNumber;
    d.publisher              = SString(publisherBuffer);
    d.maxPakSizeMB           = maxPakSizeMB;
    d.startupScene           = startupScene;
    d.publishScenes          = std::vector<SString>(tickedScenes.begin(), tickedScenes.end());
    d.publishScenesSet       = true;
    d.publishPackEverything  = packEverything;
    d.alwaysPackFolders      = std::vector<SString>(tickedFolders.begin(), tickedFolders.end());
    app->getProjectManager().saveDescriptor();

    // Script lookups are checked against the same folders.
    if (auto* assets = editorAssets())
        assets->setAlwaysPackFolders(d.alwaysPackFolders);
    dirty = false;
}

// ---------------------------------------------------------------------------
// Plan and checks
// ---------------------------------------------------------------------------

SPublishPlanInput MPublishWindow::makeInput() const
{
    SPublishPlanInput input;
    input.scenes            = std::vector<SString>(tickedScenes.begin(), tickedScenes.end());
    input.startupScene      = startupScene;
    input.alwaysPackFolders = std::vector<SString>(tickedFolders.begin(), tickedFolders.end());
    input.packEverything    = packEverything;
    return input;
}

void MPublishWindow::refreshProject(MEditorAssetManager& assets)
{
    projectDirty = false;
    planDirty    = true;
    project      = SPublishProject::fromEditor(assets);
    scenes       = MPublishPlanner::findScenes(project);

    const std::vector<SString> configured(tickedFolders.begin(), tickedFolders.end());
    resourceFolders = MPublishPlanner::findResourceFolders(project, configured);

    folderStats.clear();
    for (const auto& folder : resourceFolders)
        folderStats[folder];
    for (const auto& path : project.files)
    {
        for (const auto& folder : resourceFolders)
        {
            if (!MPublishPlanner::isInFolder(path, folder))
                continue;
            auto& stats = folderStats[folder];
            stats.exists = true;
            ++stats.files;
        }
    }

    // What each scene pulls in, shown on the Scenes page. Like the plan, a
    // scene's count stops at other scenes: those are packed only if ticked.
    sceneAssetCounts.clear();
    for (const auto& scene : scenes)
    {
        const auto it = project.guidByPath.find(scene);
        if (it == project.guidByPath.end() || !project.references)
            continue;

        std::vector<SString>        open{ it->second };
        std::unordered_set<SString> visited;
        for (size_t next = 0; next < open.size(); ++next)
        {
            if (!visited.insert(open[next]).second)
                continue;
            for (const auto& used : project.references->getUses(open[next]))
            {
                const auto usedPath = project.pathByGuid.find(used);
                const bool otherScene = usedPath != project.pathByGuid.end() && usedPath->second.endsWith(".scml");
                if (!otherScene && !visited.contains(used))
                    open.push_back(used);
            }
        }
        sceneAssetCounts[scene] = visited.size();   // includes the scene itself
    }
}

void MPublishWindow::refreshPlan(MEditorAssetManager& assets)
{
    // The map changes when files are saved, added or deleted.
    const uint64_t generation = assets.getReferenceMap().getGeneration();
    if (generation != builtGeneration)
    {
        builtGeneration = generation;
        projectDirty    = true;
    }
    if (projectDirty)
        refreshProject(assets);
    if (!planDirty)
        return;

    planDirty = false;
    plan      = MPublishPlanner::build(project, makeInput());

    excludedFiles.clear();
    for (const auto& path : project.files)
        if (!plan.contains(path))
            excludedFiles.push_back(&path);

    validate(assets);
}

void MPublishWindow::validate(const MEditorAssetManager& assets)
{
    problems.clear();
    const auto add = [this](const EInspectorStatus level, SString text, std::vector<SString> details = {})
    {
        problems.push_back({ level, std::move(text), std::move(details) });
    };

    // -- Errors: publishing is blocked ---------------------------------------
    if (std::strlen(nameBuffer) == 0)
        add(EInspectorStatus::Error, "The game has no name (Basic).");
    if (std::strlen(outputBuffer) == 0)
        add(EInspectorStatus::Error, "No output folder (Basic).");
    if (scenes.empty())
        add(EInspectorStatus::Error, "The project has no scene. Save a scene first.");
    else if (startupScene.empty())
        add(EInspectorStatus::Error, "No startup scene (Scenes).");

    // -- Warnings ---------------------------------------------------------------
    if (!plan.missing.empty())
    {
        std::vector<SString> details;
        for (const auto& missing : plan.missing)
        {
            SString users;
            for (const auto& user : missing.referencedBy)
                users += (users.empty() ? "" : ", ") + user;
            details.push_back(SString("guid:") + missing.assetId + "  used by " + (users.empty() ? SString("?") : users));
        }
        add(EInspectorStatus::Warning,
            SString::format("{0} reference(s) point at assets that don't exist. The game gets nothing for them.",
                            SString::fromInt(static_cast<int>(plan.missing.size()))),
            std::move(details));
    }

    // Unticked scenes something packed refers to - usually a script loading
    // the next level by path. They are left out on purpose; say so.
    if (!plan.skippedScenes.empty() && !packEverything)
    {
        std::vector<SString> details;
        for (const auto& skipped : plan.skippedScenes)
        {
            SString users;
            for (const auto& user : skipped.referencedBy)
                users += (users.empty() ? "" : ", ") + user;
            details.push_back(skipped.scene + "  referenced by " + users);
        }
        add(EInspectorStatus::Warning,
            "These scenes are not ticked but packed files refer to them (a script loading them, say). "
            "They are left out, so loading them in the game fails - tick them on the Scenes page if the game needs them:",
            std::move(details));
    }

    for (const auto& folder : tickedFolders)
        if (const auto it = folderStats.find(folder); it == folderStats.end() || !it->second.exists)
            add(EInspectorStatus::Warning, SString("Always-pack folder ") + folder + " has no files (Assets).");

    // Scripts that looked assets up by path this session (editor warnings).
    std::vector<SString> notPacked, packedByChance;
    for (const auto& path : assets.getScriptLookupWarnings())
    {
        const auto it = std::find_if(plan.included.begin(), plan.included.end(),
                                     [&](const SPlannedFile& f) { return f.path == path; });
        if (it == plan.included.end())
            notPacked.push_back(path);
        else if (it->reason == EPackReason::Referenced)
            packedByChance.push_back(path);
    }
    if (!notPacked.empty() && !packEverything)
        add(EInspectorStatus::Warning,
            "Scripts look these up by path, but they are not in the build - the lookups will return null. "
            "Move them into an always-pack folder:", notPacked);
    if (!packedByChance.empty() && !packEverything)
        add(EInspectorStatus::Info,
            "Scripts look these up by path. They are in the build because a packed file names them "
            "(often the script itself), not because they are in an always-pack folder:",
            packedByChance);

    if (packEverything)
        add(EInspectorStatus::Info, "Pack every project file is on (Packaging): unreferenced assets are included.");
}

size_t MPublishWindow::errorCount() const
{
    return static_cast<size_t>(std::count_if(problems.begin(), problems.end(),
                                             [](const SProblem& p) { return p.level == EInspectorStatus::Error; }));
}

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------

void MPublishWindow::onGui(float /*deltaTime*/)
{
    auto* assets = editorAssets();
    if (!assets || !editorApp())
    {
        ImGui::TextDisabled("No project open.");
        return;
    }
    refreshPlan(*assets);

    drawPageList();
    ImGui::SameLine();

    ImGui::BeginGroup();
    drawPage(*assets);
    drawFooter(*assets);
    ImGui::EndGroup();

    drawFolderDialog();
}

void MPublishWindow::drawPageList()
{
    ImGui::BeginChild("##publishPages", ImVec2(PAGE_LIST_WIDTH, 0), ImGuiChildFlags_Borders);
    for (int i = 0; i < static_cast<int>(EPage::Count); ++i)
    {
        std::string label = pageName(i);
        if (static_cast<EPage>(i) == EPage::Scenes)
            label += "  (" + std::to_string(tickedScenes.size()) + ")";

        if (ImGui::Selectable((label + "##page" + std::to_string(i)).c_str(), page == static_cast<EPage>(i)))
            page = static_cast<EPage>(i);

        // Problems at a glance next to Summary.
        if (static_cast<EPage>(i) == EPage::Summary && !problems.empty())
        {
            const bool errors = errorCount() > 0;
            ImGui::SameLine(PAGE_LIST_WIDTH - MInspectorField::STATUS_ICON_SIZE - ImGui::GetStyle().WindowPadding.x * 2.0f);
            MInspectorField::statusIcon(errors ? EInspectorStatus::Error : EInspectorStatus::Warning);
        }
    }
    ImGui::EndChild();
}

void MPublishWindow::drawPage(MEditorAssetManager& /*assets*/)
{
    const float footerHeight = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y * 2.0f;
    ImGui::BeginChild("##publishPage", ImVec2(0, -footerHeight), ImGuiChildFlags_Borders);
    ImGui::TextUnformatted(pageName(static_cast<int>(page)));
    ImGui::Separator();
    ImGui::Spacing();

    MInspectorField::pushLayoutRoot();
    ImGui::PushID(static_cast<int>(page));
    switch (page)
    {
        case EPage::Basic:     drawBasic();     break;
        case EPage::Scenes:    drawScenes();    break;
        case EPage::Assets:    drawAssets();    break;
        case EPage::Packaging: drawPackaging(); break;
        case EPage::Summary:   drawSummary();   break;
        default: break;
    }
    ImGui::PopID();
    MInspectorField::popLayoutRoot();
    ImGui::EndChild();
}

void MPublishWindow::drawFooter(MEditorAssetManager& assets)
{
    ImGui::Spacing();

    // Left: where things stand.
    const size_t errors = errorCount();
    if (!publishError.empty())
        MInspectorField::statusText(EInspectorStatus::Error, publishError.c_str());
    else if (errors > 0)
        MInspectorField::statusText(EInspectorStatus::Error,
                                    SString::format("{0} problem(s) to fix - see Summary",
                                                    SString::fromInt(static_cast<int>(errors))).c_str());
    else
        ImGui::TextDisabled("Ready to publish - %d project files packed, %d left out (see Summary)",
                            static_cast<int>(plan.included.size()), static_cast<int>(excludedFiles.size()));

    // Right: Refresh, Save, Publish.
    const float buttonWidth = 100.0f;
    const float spacing     = ImGui::GetStyle().ItemSpacing.x;
    ImGui::SameLine();
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(),
                                  ImGui::GetWindowContentRegionMax().x - buttonWidth * 3.0f - spacing * 2.0f));

    if (ImGui::Button("Refresh", ImVec2(buttonWidth, 0)))
    {
        // Pick up files changed outside the editor, then list and plan again.
        assets.syncReferenceMap();
        projectDirty = true;
        planDirty    = true;
        publishError = SString();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Rescan changed asset files for references, list the project's files again\n"
                          "and recompute what gets packed.");
    ImGui::SameLine();

    ImGui::BeginDisabled(!dirty);
    if (ImGui::Button(dirty ? "Save *" : "Save", ImVec2(buttonWidth, 0)))
        saveToProject();
    ImGui::EndDisabled();
    ImGui::SameLine();

    ImGui::BeginDisabled(errors > 0 || MGamePublisher::isPublishing());
    if (ImGui::Button("Publish", ImVec2(buttonWidth, 0)))
        startPublish(assets);
    ImGui::EndDisabled();
}

// ---------------------------------------------------------------------------
// Pages
// ---------------------------------------------------------------------------

void MPublishWindow::drawBasic()
{
    START_FIELD_DRAW("Game name", "Shown in the window title; the executable is named after it.")
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputText("##name", nameBuffer, sizeof(nameBuffer))) markEdited();
    END_FIELD_DRAW()

    START_FIELD_DRAW("Version")
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputText("##version", versionBuffer, sizeof(versionBuffer))) markEdited();
    END_FIELD_DRAW()

    START_FIELD_DRAW("Build number")
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputInt("##build", &buildNumber))
        {
            buildNumber = std::max(buildNumber, 0);
            markEdited();
        }
    END_FIELD_DRAW()

    START_FIELD_DRAW("Company", "The publisher, stored with the game info.")
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputText("##company", publisherBuffer, sizeof(publisherBuffer))) markEdited();
    END_FIELD_DRAW()

    START_FIELD_DRAW("Output folder", "Relative paths are inside the project folder. The previous build there is replaced.")
        const float browseWidth = ImGui::CalcTextSize("Browse...").x + ImGui::GetStyle().FramePadding.x * 2.0f;
        ImGui::SetNextItemWidth(-(browseWidth + ImGui::GetStyle().ItemSpacing.x));
        if (ImGui::InputText("##output", outputBuffer, sizeof(outputBuffer))) markEdited();
        ImGui::SameLine();
        if (ImGui::Button("Browse..."))
        {
            IGFD::FileDialogConfig config;
            config.path              = ".";
            config.countSelectionMax = 1;
            config.flags             = ImGuiFileDialogFlags_Modal;
            // A null filter makes this a folder picker.
            ImGuiFileDialog::Instance()->openDialog(FOLDER_DIALOG, "Choose Output Folder", nullptr, config);
        }
    END_FIELD_DRAW()

    ImGui::Spacing();
    hint("Relative paths are inside the project folder. The previous build in the output folder is replaced "
         "when the new one is ready.");
}

void MPublishWindow::drawScenes()
{
    hint("Ticked scenes are packed with everything they reference. The startup scene is the one the game opens "
         "first; it is always packed.");
    ImGui::Spacing();

    ImGui::SetNextItemWidth(220.0f);
    ImGui::InputTextWithHint("##sceneFilter", "Filter", sceneFilter, sizeof(sceneFilter));
    ImGui::SameLine();
    if (ImGui::Button("Tick all"))
    {
        tickedScenes.insert(scenes.begin(), scenes.end());
        markEdited();
    }
    ImGui::SameLine();
    if (ImGui::Button("Untick all"))
    {
        tickedScenes.clear();
        if (!startupScene.empty())
            tickedScenes.insert(startupScene);
        markEdited();
    }
    ImGui::Spacing();

    if (scenes.empty())
    {
        MInspectorField::statusText(EInspectorStatus::Warning, "No scenes in the project. Save a scene first.");
        return;
    }

    constexpr ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                                      ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;
    if (!ImGui::BeginTable("##scenes", 4, flags, ImVec2(0, ImGui::GetContentRegionAvail().y)))
        return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Pack",    ImGuiTableColumnFlags_WidthFixed, 40.0f);
    ImGui::TableSetupColumn("Scene",   ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Assets",  ImGuiTableColumnFlags_WidthFixed, 70.0f);
    ImGui::TableSetupColumn("Startup", ImGuiTableColumnFlags_WidthFixed, 70.0f);
    ImGui::TableHeadersRow();

    for (const auto& scene : scenes)
    {
        if (!containsIgnoreCase(scene.str(), sceneFilter))
            continue;

        const bool isStartup = scene == startupScene;
        ImGui::PushID(scene.c_str());
        ImGui::TableNextRow();

        // Pack - the startup scene can't be unticked.
        ImGui::TableNextColumn();
        bool ticked = tickedScenes.contains(scene);
        ImGui::BeginDisabled(isStartup);
        if (ImGui::Checkbox("##pack", &ticked))
        {
            if (ticked) tickedScenes.insert(scene);
            else        tickedScenes.erase(scene);
            markEdited();
        }
        ImGui::EndDisabled();
        if (isStartup && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("The startup scene is always packed.");

        // Scene path, the startup one in the accent colour with a tag.
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        if (isStartup)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_CheckMark]);
            ImGui::TextUnformatted(scene.c_str());
            ImGui::SameLine();
            ImGui::TextUnformatted("  STARTUP");
            ImGui::PopStyleColor();
        }
        else if (ticked)
        {
            ImGui::TextUnformatted(scene.c_str());
        }
        else
        {
            ImGui::TextDisabled("%s", scene.c_str());
        }

        // Assets it pulls in (reference map).
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        if (const auto it = sceneAssetCounts.find(scene); it != sceneAssetCounts.end())
            ImGui::TextDisabled("%d", static_cast<int>(it->second > 0 ? it->second - 1 : 0));
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Assets this scene references, directly or not.");

        // Startup
        ImGui::TableNextColumn();
        if (ImGui::RadioButton("##startup", isStartup) && !isStartup)
        {
            startupScene = scene;
            tickedScenes.insert(scene);
            markEdited();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Make this the scene the game opens first.");

        ImGui::PopID();
    }
    ImGui::EndTable();
}

void MPublishWindow::drawAssets()
{
    // -- Engine --------------------------------------------------------------------
    sectionHeader("Engine");
    {
        bool always = true;
        ImGui::BeginDisabled();
        ImGui::Checkbox(ENGINE_FOLDER, &always);
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled("always packed - everything the engine needs, without the editor's own fonts and "
                            "archives (.zip)");
    }

    // -- Resources folders -------------------------------------------------------
    sectionHeader("Always-pack folders");
    hint("Packed in full, whether or not a scene references them. Scripts can only find assets by path "
         "(MAssetManager.find) if they are in one of these, or referenced by a packed scene.");
    ImGui::Spacing();

    constexpr ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                                      ImGuiTableFlags_SizingStretchProp;
    if (ImGui::BeginTable("##folders", 3, flags))
    {
        ImGui::TableSetupColumn("Pack",   ImGuiTableColumnFlags_WidthFixed, 40.0f);
        ImGui::TableSetupColumn("Folder", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Files",  ImGuiTableColumnFlags_WidthFixed, 60.0f);
        ImGui::TableHeadersRow();

        for (const auto& folder : resourceFolders)
        {
            ImGui::PushID(folder.c_str());
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            bool ticked = tickedFolders.contains(folder);
            if (ImGui::Checkbox("##pack", &ticked))
            {
                if (ticked) tickedFolders.insert(folder);
                else        tickedFolders.erase(folder);
                markEdited();
            }

            const SFolderStats& stats = folderStats[folder];
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            if (stats.exists) ImGui::TextUnformatted(folder.c_str());
            else              ImGui::TextDisabled("%s  (not found)", folder.c_str());
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%d", static_cast<int>(stats.files));
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (resourceFolders.empty())
        ImGui::TextDisabled("No folder named \"resources\" in the project.");

    ImGui::Spacing();
    ImGui::SetNextItemWidth(260.0f);
    ImGui::InputTextWithHint("##newFolder", "assets/some_folder/", newFolderBuffer, sizeof(newFolderBuffer));
    ImGui::SameLine();
    ImGui::BeginDisabled(newFolderBuffer[0] == '\0');
    if (ImGui::Button("Add folder"))
    {
        SString folder = MAssetPath::normalize(SString(newFolderBuffer));
        if (!folder.empty() && folder.str().back() != '/')
            folder += "/";
        tickedFolders.insert(folder);
        newFolderBuffer[0] = '\0';
        projectDirty = true;   // list it with its stats
        markEdited();
    }
    ImGui::EndDisabled();

    // -- Types -------------------------------------------------------------------
    sectionHeader("Always included by type");
    std::string extensions;
    for (const auto& ext : MPublishPlanner::alwaysIncludedExtensions())
        extensions += (extensions.empty() ? "." : "  .") + ext;
    ImGui::TextUnformatted(extensions.c_str());
    hint("The game finds these by name rather than by reference: scripts through import(), fonts by family, "
         "UI documents by relative path. They are small, so all of them are packed.");

    sectionHeader("Model files");
    hint("Files no importer takes (.bin, .mtl, ...) are packed when they sit next to a packed model.");
}

void MPublishWindow::drawPackaging()
{
    START_FIELD_DRAW("Max pak size (MB)", "Assets are split across pak files of at most this size.")
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputInt("##paksize", &maxPakSizeMB, 64, 256))
        {
            maxPakSizeMB = std::clamp(maxPakSizeMB, 16, 4096);
            markEdited();
        }
    END_FIELD_DRAW()

    START_FIELD_DRAW("Save open scene first", "Otherwise the build contains the scene as last saved on disk.")
        ImGui::Checkbox("##savescene", &saveSceneFirst);
    END_FIELD_DRAW()

    START_FIELD_DRAW("Pack every project file", "Ignore the scene and folder selection and pack everything, "
                                                 "like before. Useful when a build is missing something.")
        if (ImGui::Checkbox("##everything", &packEverything))
            markEdited();
    END_FIELD_DRAW()

    ImGui::Spacing();
    hint("The build is written to a staging folder first; the output folder is only replaced once it succeeded, "
         "so a failed or cancelled publish leaves the previous build as it was.");
}

void MPublishWindow::drawSummary()
{
    // -- Problems ----------------------------------------------------------------
    if (problems.empty())
    {
        MInspectorField::statusText(EInspectorStatus::Info, "No problems found.");
    }
    else
    {
        for (size_t i = 0; i < problems.size(); ++i)
        {
            const SProblem& problem = problems[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::PushTextWrapPos(0.0f);
            MInspectorField::statusText(problem.level, problem.text.c_str());
            ImGui::PopTextWrapPos();
            if (!problem.details.empty())
            {
                ImGui::Indent();
                constexpr size_t MAX_SHOWN = 8;
                for (size_t d = 0; d < problem.details.size() && d < MAX_SHOWN; ++d)
                    ImGui::TextDisabled("%s", problem.details[d].c_str());
                if (problem.details.size() > MAX_SHOWN)
                    ImGui::TextDisabled("...and %d more", static_cast<int>(problem.details.size() - MAX_SHOWN));
                ImGui::Unindent();
            }
            ImGui::PopID();
        }
    }

    // -- Lists: what goes in and why, what stays out --------------------------------
    ImGui::Spacing();
    hint("Project files only. The engine's meteor_assets/ folder is always packed (without the editor's own "
         "fonts and archives).");
    ImGui::Spacing();
    ImGui::SetNextItemWidth(260.0f);
    ImGui::InputTextWithHint("##fileFilter", "Filter files", fileFilter, sizeof(fileFilter));

    constexpr ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                                      ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;

    const std::string packedLabel = "Packed (" + std::to_string(plan.included.size()) + ")###packed";
    if (ImGui::CollapsingHeader(packedLabel.c_str(), ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (ImGui::BeginTable("##packed", 2, flags, ImVec2(0, 260.0f)))
        {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("File", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Why",  ImGuiTableColumnFlags_WidthFixed, 110.0f);
            ImGui::TableHeadersRow();
            for (const auto& file : plan.included)
            {
                if (!containsIgnoreCase(file.path.str(), fileFilter))
                    continue;
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(file.path.c_str());
                ImGui::TableNextColumn();
                ImGui::TextDisabled("%s", packReasonName(file.reason));
            }
            ImGui::EndTable();
        }
    }

    const std::string excludedLabel = "Left out (" + std::to_string(excludedFiles.size()) + ")###excluded";
    if (ImGui::CollapsingHeader(excludedLabel.c_str()))
    {
        hint("Nothing packed references these, they are not in an always-pack folder and their type is not "
             "always included. Unticked scenes are listed here too.");
        if (ImGui::BeginTable("##excludedFiles", 1, flags, ImVec2(0, 260.0f)))
        {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("File", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableHeadersRow();
            for (const SString* path : excludedFiles)
            {
                if (!containsIgnoreCase(path->str(), fileFilter))
                    continue;
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextDisabled("%s", path->c_str());
            }
            ImGui::EndTable();
        }
    }
}

void MPublishWindow::drawFolderDialog()
{
    if (ImGuiFileDialog::Instance()->display(FOLDER_DIALOG, ImGuiWindowFlags_NoCollapse,
                                             ImVec2(600, 400), ImGui::GetIO().DisplaySize))
    {
        if (ImGuiFileDialog::Instance()->isOk())
        {
            copyToBuffer(outputBuffer, sizeof(outputBuffer), SString(ImGuiFileDialog::Instance()->getCurrentPath()));
            markEdited();
        }
        ImGuiFileDialog::Instance()->close();
    }
}

// ---------------------------------------------------------------------------
// Publish
// ---------------------------------------------------------------------------

bool MPublishWindow::startPublish(MEditorAssetManager& assets)
{
    publishError = SString();
    saveToProject();

    // Save the open scene, then rescan it straight away so the plan sees
    // references added since the last save.
    if (saveSceneFirst)
    {
        auto* sceneManager = dynamic_cast<MEditorSceneManager*>(MEngineSubsystemRegistry::getSubsystem<MSceneManager>());
        if (sceneManager && !sceneManager->getActiveScenePath().empty())
        {
            sceneManager->saveCurrentScene(sceneManager->getActiveScenePath());
            assets.refreshReferences(sceneManager->getActiveScenePath());
        }
        else
        {
            MWARN("Publish:: the open scene has never been saved, so it was not saved before publishing");
        }
    }

    projectDirty = true;
    refreshPlan(assets);
    if (errorCount() > 0)
    {
        page = EPage::Summary;
        return false;
    }

    SPublishSettings settings;
    settings.outputDirectory  = SString(outputBuffer);
    settings.gameName         = SString(nameBuffer);
    settings.version          = SString(versionBuffer);
    settings.publisher        = SString(publisherBuffer);
    settings.startupScenePath = startupScene;
    settings.maxPakSizeMB     = static_cast<uint32_t>(maxPakSizeMB);
    settings.packEverything   = packEverything;
    settings.projectPaths     = plan.includedPaths();

    SString error;
    if (!MGamePublisher::get().start(settings, error))
    {
        publishError = error;
        return false;
    }
    setOpen(false);   // the progress popup takes over
    return true;
}
