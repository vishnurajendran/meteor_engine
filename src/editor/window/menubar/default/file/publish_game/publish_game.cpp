//
// publish_game.cpp
//
// File > Publish Game...: opens the Publish window (editor/publishing/
// publish_window.h) and shows the progress popup while a publish runs.
//

#include "publish_game.h"

#include "imgui.h"
#include "core/application/application.h"
#include "core/utils/logger.h"
#include "editor/editor_utils/editor_utility.h"
#include "editor/publishing/game_publisher.h"
#include "editor/publishing/publish_window.h"
#include "editor/window/menubar/menubartree.h"
#include "core/memory/mnew.h"

namespace
{
    constexpr const char* PROGRESS_POPUP = "##MTR_PUBLISHING";

    bool            wantOpenWindow = false;
    bool            cancelPressed  = false;
    MPublishWindow* publishWindow  = nullptr;   // made on first use; drawn by the sub-window manager
}

bool MPublishGameMenubarItem::registered = []()
{
    MMenubarTreeNode::registerItem(mnew<MPublishGameMenubarItem>());
    return true;
}();

// ---------------------------------------------------------------------------
// Menu item
// ---------------------------------------------------------------------------

void MPublishGameMenubarItem::onSelect()
{
    const auto* app = MApplication::getAppInstance();
    if (app && (app->isSimulating() || app->isPaused()))
    {
        MWARN("Publish Game is not available during play mode");
        return;
    }
    if (MGamePublisher::isPublishing())
        return;

    // Opened from drawPopup(), outside the menu bar's ImGui context.
    wantOpenWindow = true;
}

void MPublishGameMenubarItem::drawPopup()
{
    MGamePublisher::get().tick();

    if (wantOpenWindow)
    {
        wantOpenWindow = false;
        if (!publishWindow)
            publishWindow = mnew<MPublishWindow>();
        publishWindow->openFromProject();
        cancelPressed = false;
    }

    drawProgressPopup();
}

// ---------------------------------------------------------------------------
// Progress popup (modal: blocks the editor while publishing)
// ---------------------------------------------------------------------------

void MPublishGameMenubarItem::drawProgressPopup()
{
    auto& publisher = MGamePublisher::get();
    const EPublishState state = publisher.getState();

    if (state != EPublishState::Idle && !ImGui::IsPopupOpen(PROGRESS_POPUP))
    {
        ImGui::OpenPopup(PROGRESS_POPUP);
        cancelPressed = false;   // a new publish started (from the Publish window)
    }

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(440.0f, 0.0f));
    if (!ImGui::BeginPopupModal(PROGRESS_POPUP, nullptr,
                                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
                                ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings))
        return;

    if (state == EPublishState::Idle)
    {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }

    const auto closeButton = [&publisher]()
    {
        ImGui::Spacing();
        const float w = 110.0f;
        ImGui::SetCursorPosX(ImGui::GetContentRegionMax().x - w);
        if (ImGui::Button("Close", ImVec2(w, 0)))
        {
            publisher.acknowledge();
            ImGui::CloseCurrentPopup();
        }
    };

    switch (state)
    {
        case EPublishState::Running:
        {
            const uint32_t done  = publisher.getDone();
            const uint32_t total = publisher.getTotal();
            const float fraction = total > 0 ? static_cast<float>(done) / static_cast<float>(total) : 0.0f;

            ImGui::TextUnformatted("Publishing...");
            ImGui::PushTextWrapPos(ImGui::GetContentRegionMax().x);
            ImGui::TextDisabled("%s", publisher.getCurrentItem().c_str());
            ImGui::PopTextWrapPos();

            const SString label = SString::format("{0} / {1}", SString::fromInt(static_cast<int>(done)),
                                                  SString::fromInt(static_cast<int>(total)));
            ImGui::ProgressBar(fraction, ImVec2(-1.0f, 0.0f), label.c_str());

            ImGui::Spacing();
            const float w = 110.0f;
            ImGui::SetCursorPosX(ImGui::GetContentRegionMax().x - w);
            ImGui::BeginDisabled(cancelPressed);
            if (ImGui::Button(cancelPressed ? "Cancelling..." : "Cancel", ImVec2(w, 0)))
            {
                cancelPressed = true;
                publisher.cancel();
            }
            ImGui::EndDisabled();
            break;
        }

        case EPublishState::Succeeded:
        {
            const SPublishResult r = publisher.getResult();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.45f, 0.85f, 0.45f, 1.f));
            ImGui::TextUnformatted("Published");
            ImGui::PopStyleColor();
            ImGui::PushTextWrapPos(ImGui::GetContentRegionMax().x);
            ImGui::TextDisabled("%s", r.outputDirectory.c_str());
            ImGui::PopTextWrapPos();
            ImGui::Spacing();
            ImGui::Text("%d assets in %d pak file(s)", static_cast<int>(r.assetCount),
                        static_cast<int>(r.pakCount));
            if (r.orphanMetaCount > 0)
                ImGui::TextDisabled("%d orphaned .meta file(s) skipped - see the console",
                                    static_cast<int>(r.orphanMetaCount));

            ImGui::Spacing();
            const float w = 110.0f;
            ImGui::SetCursorPosX(ImGui::GetContentRegionMax().x - w * 2.0f - ImGui::GetStyle().ItemSpacing.x);
            if (ImGui::Button("Open folder", ImVec2(w, 0)))
                MEditorUtility::openInFilExplorer(r.outputDirectory.str(), false);
            ImGui::SameLine();
            if (ImGui::Button("Close", ImVec2(w, 0)))
            {
                publisher.acknowledge();
                ImGui::CloseCurrentPopup();
            }
            break;
        }

        case EPublishState::Failed:
        {
            const SPublishResult r = publisher.getResult();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.4f, 0.35f, 1.f));
            ImGui::TextUnformatted("Publish failed");
            ImGui::PopStyleColor();
            ImGui::PushTextWrapPos(ImGui::GetContentRegionMax().x);
            ImGui::TextUnformatted(r.error.c_str());
            ImGui::PopTextWrapPos();
            ImGui::TextDisabled("The output folder was not changed.");
            closeButton();
            break;
        }

        case EPublishState::Cancelled:
            ImGui::TextUnformatted("Publish cancelled");
            ImGui::TextDisabled("The output folder was not changed.");
            closeButton();
            break;

        case EPublishState::Idle:
            break;
    }

    ImGui::EndPopup();
}
