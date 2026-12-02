#include "imgui.h"
#include "editor/editorwindows/registry/editor_subwindow_registry.h"
#include "editor/editor_utils/engine_textures.h"
#include "imgui-SFML.h"

#include "editorsceneviewwindow.h"
#include "core/engine/3d/staticmesh/staticmeshasset.h"
#include "core/engine/3d/staticmesh/staticmeshentity.h"
#include "core/engine/assetmanagement/assetmanager/assetmanager.h"
#include "core/engine/camera/camera_spatial_entity.h"
#include "core/engine/camera/viewmanagement.h"
#include "core/engine/engine_statics.h"
#include "core/engine/gizmos/gizmos.h"
#include "core/engine/input/impl_sfml/sfml_input.h"
#include "core/engine/scene/scenemanager.h"
#include "core/engine/subsystem/subsystem_registry.h"
#include "core/engine/ui/assets/ui_widget_asset.h"
#include "core/engine/ui/viewport/viewport_subsystem.h"
#include "core/graphics/core/render-pipeline/stages/composite/composite_stage.h"
#include "default_engine_icon_paths.h"
#include "editor/app/editorapplication.h"
#include "editor/editor_utils/asset_drop_spawner.h"
#include "editor/editorwindows/inspectordrawer/controls/asset_reference_controls.h"
#include "editor/settings/editor_settings.h"
#include "editor/editor_utils/editor_utility_subsystem.h"
#include "scene_raycast.h"

EDITOR_REGISTER_SUBWINDOW("Scene", "Window/Scene", MEditorSceneViewWindow)

// --- Style constants ----------------------------------------------------------
static constexpr ImU32  OVL_BG          = IM_COL32(22,  22,  22,  210);
static constexpr ImU32  OVL_BORDER      = IM_COL32(70,  70,  70,  200);
static constexpr ImU32  OVL_BTN_ACTIVE  = IM_COL32(44,  93,  206, 230);
static constexpr ImU32  OVL_BTN_HOVER   = IM_COL32(255, 255, 255, 30);
static constexpr ImU32  OVL_DIVIDER     = IM_COL32(80,  80,  80,  200);
static constexpr float  OVL_ROUNDING    = 0.0f;
static constexpr float  OVL_PAD         = 6.0f;

// Fixed icon render size - never derived from tex.getSize() so a failed
// texture load can't collapse the panel height to zero and hide all buttons.
static constexpr float  ICON_SIZE       = 16.0f;

static bool overlayImageButton(const char* id,
                                const sf::Texture& tex,
                                bool active)
{
    if (active)
    {
        ImGui::PushStyleColor(ImGuiCol_Button,        ImGui::ColorConvertU32ToFloat4(OVL_BTN_ACTIVE));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(OVL_BTN_ACTIVE));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImGui::ColorConvertU32ToFloat4(OVL_BTN_ACTIVE));
    }
    else
    {
        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(OVL_BTN_HOVER));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImGui::ColorConvertU32ToFloat4(OVL_BTN_HOVER));
    }
    // Always use ICON_SIZE - if the texture failed to load its size is {0,0},
    // which would make an invisible button.
    const bool clicked = ImGui::ImageButton(id, tex, { ICON_SIZE, ICON_SIZE });
    ImGui::PopStyleColor(3);
    return clicked;
}

// Text-label button styled the same as overlayImageButton.
// Used for the gizmo toggle so it needs no icon asset.
static bool overlayTextButton(const char* id, const char* label, bool active)
{
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 2.0f));
    if (active)
    {
        ImGui::PushStyleColor(ImGuiCol_Button,        ImGui::ColorConvertU32ToFloat4(OVL_BTN_ACTIVE));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(OVL_BTN_ACTIVE));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImGui::ColorConvertU32ToFloat4(OVL_BTN_ACTIVE));
        ImGui::PushStyleColor(ImGuiCol_Text,          ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
    }
    else
    {
        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(OVL_BTN_HOVER));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImGui::ColorConvertU32ToFloat4(OVL_BTN_HOVER));
        ImGui::PushStyleColor(ImGuiCol_Text,          ImVec4(0.55f, 0.55f, 0.55f, 1.0f));
    }
    const bool clicked = ImGui::Button(id);   // id doubles as label here
    (void)label;                               // kept in signature for clarity
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar();
    return clicked;
}

// Draws a vertical divider line at the current cursor. Call before SameLine.
static void overlayDivider(float iconH)
{
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddLine(
        { p.x, p.y + 2.0f }, { p.x, p.y + iconH - 2.0f }, OVL_DIVIDER);
    ImGui::Dummy({ 1.0f, iconH });   // advance cursor by the divider width
    ImGui::SameLine(0, OVL_PAD);
}

static void beginOverlayPanel(const char* id, ImVec2 screenPos, ImVec2 size)
{
    ImGui::SetCursorScreenPos(screenPos);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(OVL_BG));
    ImGui::PushStyleColor(ImGuiCol_Border,  ImGui::ColorConvertU32ToFloat4(OVL_BORDER));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(OVL_PAD, OVL_PAD));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, OVL_ROUNDING);
    ImGui::BeginChild(id, size, ImGuiChildFlags_Borders);
}

static void endOverlayPanel()
{
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

MEditorSceneViewWindow::MEditorSceneViewWindow() : MEditorSceneViewWindow(700, 300) {}

MEditorSceneViewWindow::MEditorSceneViewWindow(int x, int y) : MImGuiSubWindow(x, y)
{
    title = "Scene";
    settings.depthBits = 24;

    renderTexture = sf::RenderTexture({ 1920, 1080 }, settings);
    updateRenderTarget();

    loadEngineTexture(translateIcon, SEngineAssetIconPaths::LOWRES_TEX_BTTN_MOVE);
    loadEngineTexture(rotateIcon, SEngineAssetIconPaths::LOWRES_TEX_BTTN_ROTATE);
    loadEngineTexture(scaleIcon, SEngineAssetIconPaths::LOWRES_TEX_BTTN_SCALE);
    loadEngineTexture(localSpaceIcon, SEngineAssetIconPaths::LOWRES_TEX_BTTN_GIZMO_LOCALSPACE);
    loadEngineTexture(worldSpaceIcon, SEngineAssetIconPaths::LOWRES_TEX_BTTN_GIZMO_WORLDSPACE);
    loadEngineTexture(gizmoOnIcon, SEngineAssetIconPaths::LOWRES_TEX_BTTN_GIZMO_ENABLED);
    loadEngineTexture(gizmoOffIcon, SEngineAssetIconPaths::LOWRES_TEX_BTTN_GIZMO_DISABLED);

    editorAppInst = dynamic_cast<MEditorApplication*>(MApplication::getAppInstance());
    if (!editorAppInst) return;

    // The game UI's viewport is this window's image.
    if (auto* ui = MEngineSubsystemRegistry::getSubsystem<MViewportSubsystem>())
    {
        if (MViewport* viewport = ui->getMainViewport())
            viewport->setHost(this);
        else
            ui->createViewport(this);
    }
    if (MImGuiWindow* window = editorAppInst->getWindow())
        windowEventSubscription = window->onEvent.add([this](const sf::Event& event)
        {
            forwardEventToInput(event);
            forwardEventToUI(event);
        });

    auto* cam = editorAppInst->getSceneCamera();
    if (cam)
    {
        SVector3 euler = glm::degrees(glm::eulerAngles(cam->getWorldRotation()));
        cameraPitch    = euler.x;
        cameraYaw      = -euler.y;
    }
}

MEditorSceneViewWindow::~MEditorSceneViewWindow()
{
    windowEventSubscription.invalidate();
    if (MViewport* viewport = uiViewport(); viewport && viewport->getHost() == this)
        viewport->setHost(nullptr);
    if (auto* undo = MEngineSubsystemRegistry::getSubsystem<MEditorUtilitySubsystem>())
        undo->cancelEdit(this);   // a drag open when the window closes
}

void MEditorSceneViewWindow::onGui(float deltaTime)
{
    if (!editorAppInst)
        return;

    bool playing = editorAppInst->isSimulating() && !editorAppInst->isPaused();
    updateGizmosForPlayMode();

    // Toolbar bar above the scene - always visible
    drawToolbar(playing);

    ImVec2 region = ImGui::GetContentRegionAvail();
    if (region.x <= 0 || region.y <= 0) return;

    drawScene(region);
    tickDeltaTimeInfo(deltaTime);
    tickViewportInteraction();
    drawFpsOverlay();
    updateCursorLock();
    applyUICursor();

    if (!playing)
    {
        drawEditorSceneView(deltaTime, region);
    }
}

void MEditorSceneViewWindow::tickDeltaTimeInfo(const float& deltaTime)
{
    const float dt = deltaTime;
    if (dt > 0.0f)
    {
        fpsAccum += dt;
        fpsFrames += 1;
        if (fpsAccum >= 0.5f)
        {
            displayFps = static_cast<float>(fpsFrames) / fpsAccum;
            fpsAccum = 0.0f;
            fpsFrames = 0;
        }
    }
}

void MEditorSceneViewWindow::tickViewportInteraction()
{
    viewportHovered = ImGui::IsMouseHoveringRect(
        viewportMin,{ viewportMin.x + viewportSize.x, viewportMin.y + viewportSize.y }, false);
}

void MEditorSceneViewWindow::drawScene(ImVec2 region)
{
    if (renderTexture.getSize().x != (unsigned)region.x ||
        renderTexture.getSize().y != (unsigned)region.y)
    {
        renderTexture = sf::RenderTexture(
            sf::Vector2u((unsigned)region.x, (unsigned)region.y), settings);
        updateRenderTarget();
    }

    ImGui::Image(renderTexture, region);
    viewportMin  = ImGui::GetItemRectMin();
    viewportSize = ImGui::GetItemRectSize();
    sceneImageHovered  = ImGui::IsItemHovered();
    sceneWindowFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
}

// -- Game UI ---------------------------------------------------------------------------

bool MEditorSceneViewWindow::isPlayActive() const
{
    return editorAppInst && (editorAppInst->isSimulating() || editorAppInst->isPaused());
}

MViewport* MEditorSceneViewWindow::uiViewport() const
{
    auto* ui = MEngineSubsystemRegistry::getSubsystem<MViewportSubsystem>();
    return ui ? ui->getMainViewport() : nullptr;
}

void MEditorSceneViewWindow::forwardEventToUI(const sf::Event& event)
{
    MViewport* viewport = uiViewport();
    if (!viewport || !viewport->getContext())
        return;

    if (!isPlayActive())
    {
        if (uiPointerInside)
        {
            viewport->processMouseLeave();
            uiPointerInside = false;
        }
        return;
    }

    // Window pixels -> game image pixels. The render texture matches the
    // image's size, but scale anyway in case they ever differ.
    const SVector2 origin(viewportMin.x, viewportMin.y);
    const SVector2 scale(viewportSize.x > 0.0f ? static_cast<float>(renderTexture.getSize().x) / viewportSize.x : 1.0f,
                         viewportSize.y > 0.0f ? static_cast<float>(renderTexture.getSize().y) / viewportSize.y : 1.0f);
    auto overImage = [&](sf::Vector2i p)
    {
        return sceneImageHovered
            && static_cast<float>(p.x) >= viewportMin.x && static_cast<float>(p.y) >= viewportMin.y
            && static_cast<float>(p.x) <  viewportMin.x + viewportSize.x
            && static_cast<float>(p.y) <  viewportMin.y + viewportSize.y;
    };

    if (const auto* moved = event.getIf<sf::Event::MouseMoved>())
    {
        if (overImage(moved->position))
        {
            uiPointerInside = true;
            viewport->processWindowEvent(event, origin, scale);
        }
        else if (uiPointerInside)
        {
            uiPointerInside = false;
            viewport->processMouseLeave();
        }
        return;
    }
    if (const auto* pressed = event.getIf<sf::Event::MouseButtonPressed>())
    {
        if (overImage(pressed->position))
            viewport->processWindowEvent(event, origin, scale);
        return;
    }
    if (event.is<sf::Event::MouseButtonReleased>())
    {
        // Wherever it happens: the viewport only delivers releases of presses it saw.
        viewport->processWindowEvent(event, origin, scale);
        return;
    }
    if (const auto* wheel = event.getIf<sf::Event::MouseWheelScrolled>())
    {
        if (overImage(wheel->position))
            viewport->processWindowEvent(event, origin, scale);
        return;
    }
    if (event.is<sf::Event::KeyPressed>() || event.is<sf::Event::KeyReleased>() || event.is<sf::Event::TextEntered>())
    {
        if (sceneWindowFocused)
            viewport->processWindowEvent(event, origin, scale);
        return;
    }
    if (event.is<sf::Event::FocusLost>())
        viewport->releaseAll();
}

// -- Game mouse input (Play) ----------------------------------------------------------

SVector2 MEditorSceneViewWindow::toGameImagePixels(sf::Vector2i windowPosition) const
{
    // The render texture matches the image's size, but scale anyway in case
    // they ever differ (same mapping as the UI's).
    const float scaleX = viewportSize.x > 0.0f ? static_cast<float>(renderTexture.getSize().x) / viewportSize.x : 1.0f;
    const float scaleY = viewportSize.y > 0.0f ? static_cast<float>(renderTexture.getSize().y) / viewportSize.y : 1.0f;
    return SVector2((static_cast<float>(windowPosition.x) - viewportMin.x) * scaleX,
                    (static_cast<float>(windowPosition.y) - viewportMin.y) * scaleY);
}

bool MEditorSceneViewWindow::isOverGameImage(sf::Vector2i p) const
{
    return sceneImageHovered
        && static_cast<float>(p.x) >= viewportMin.x && static_cast<float>(p.y) >= viewportMin.y
        && static_cast<float>(p.x) <  viewportMin.x + viewportSize.x
        && static_cast<float>(p.y) <  viewportMin.y + viewportSize.y;
}

void MEditorSceneViewWindow::releaseGameMouse()
{
    auto* input = MEngineSubsystemRegistry::getSubsystem<IInputSubsystem>();
    if (!input)
        return;
    for (int button = 0; button < SInput::MOUSE_BUTTON_COUNT; ++button)
        if (gameMouseButtons & (1u << button))
            input->onMouseButton(button, false);
    gameMouseButtons = 0;
    if (gamePointerInside)
        input->onMouseLeft();
    gamePointerInside = false;
}

void MEditorSceneViewWindow::applyCursor(bool visible, ECursorState state)
{
    uiCursorVisible = visible;
    uiCursorState   = state;
}

bool MEditorSceneViewWindow::isCursorLockActive() const
{
    return isPlayActive()
        && uiCursorState == ECursorState::Locked
        && sceneWindowFocused
        && viewportSize.x > 0.0f && viewportSize.y > 0.0f;
}

void MEditorSceneViewWindow::updateCursorLock()
{
    auto* input = MEngineSubsystemRegistry::getSubsystem<IInputSubsystem>();
    if (!input)
        return;

    const SVector2 imageCenter(static_cast<float>(renderTexture.getSize().x) * 0.5f,
                               static_cast<float>(renderTexture.getSize().y) * 0.5f);
    const bool locked = isCursorLockActive();
    if (locked)
    {
        if (MImGuiWindow* window = editorAppInst ? editorAppInst->getWindow() : nullptr)
            window->setCursorPosition(sf::Vector2i(static_cast<int>(viewportMin.x + viewportSize.x * 0.5f),
                                                   static_cast<int>(viewportMin.y + viewportSize.y * 0.5f)));
    }
    input->setMouseLocked(locked, imageCenter);
}

void MEditorSceneViewWindow::forwardEventToInput(const sf::Event& event)
{
    auto* input = MEngineSubsystemRegistry::getSubsystem<IInputSubsystem>();
    if (!input)
        return;

    // Scripts only run while playing; stopping lets go of anything held.
    if (!isPlayActive())
    {
        releaseGameMouse();
        return;
    }

    if (const auto* raw = event.getIf<sf::Event::MouseMovedRaw>())
    {
        if (isCursorLockActive())
            input->onMouseRawMoved(SVector2(static_cast<float>(raw->delta.x), static_cast<float>(raw->delta.y)));
        return;
    }
    if (const auto* key = event.getIf<sf::Event::KeyPressed>())
    {
        // The way out of a locked cursor in the editor, to reach Stop:
        // unlock and show it. A script locks it again if it wants to.
        if (key->code == sf::Keyboard::Key::Escape && isCursorLockActive())
            if (MViewport* viewport = uiViewport())
                viewport->resetCursor();
        return;
    }

    if (const auto* moved = event.getIf<sf::Event::MouseMoved>())
    {
        // A drag that started on the image keeps reporting outside it.
        if (isOverGameImage(moved->position) || gameMouseButtons != 0)
        {
            gamePointerInside = true;
            input->onMouseMoved(toGameImagePixels(moved->position));
        }
        else if (gamePointerInside)
        {
            gamePointerInside = false;
            input->onMouseLeft();
        }
        return;
    }
    if (const auto* pressed = event.getIf<sf::Event::MouseButtonPressed>())
    {
        const int button = MSfmlInputSubsystem::toMouseButtonId(pressed->button);
        if (button < 0 || !isOverGameImage(pressed->position))
            return;
        gamePointerInside = true;
        gameMouseButtons |= 1u << button;
        input->onMouseMoved(toGameImagePixels(pressed->position));
        input->onMouseButton(button, true);
        return;
    }
    if (const auto* released = event.getIf<sf::Event::MouseButtonReleased>())
    {
        // Wherever it happens, for presses the game saw.
        const int button = MSfmlInputSubsystem::toMouseButtonId(released->button);
        if (button < 0 || !(gameMouseButtons & (1u << button)))
            return;
        gameMouseButtons &= ~(1u << button);
        input->onMouseMoved(toGameImagePixels(released->position));
        input->onMouseButton(button, false);
        return;
    }
    if (const auto* wheel = event.getIf<sf::Event::MouseWheelScrolled>())
    {
        if (wheel->wheel == sf::Mouse::Wheel::Vertical && isOverGameImage(wheel->position))
            input->onMouseScrolled(wheel->delta);
        return;
    }
    if (event.is<sf::Event::FocusLost>())
        releaseGameMouse();
}

void MEditorSceneViewWindow::applyUICursor() const
{
    if (!isPlayActive())
        return;
    if (isCursorLockActive())
    {
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        return;
    }
    if (!sceneImageHovered)
        return;

    if (!uiCursorVisible)
    {
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        return;
    }
    if (uiCursorShape == "pointer")
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    else if (uiCursorShape == "text")
        ImGui::SetMouseCursor(ImGuiMouseCursor_TextInput);
    else if (uiCursorShape == "move")
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    else if (uiCursorShape == "not-allowed")
        ImGui::SetMouseCursor(ImGuiMouseCursor_NotAllowed);
    else if (uiCursorShape == "ew-resize" || uiCursorShape == "col-resize")
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    else if (uiCursorShape == "ns-resize" || uiCursorShape == "row-resize")
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
}

void MEditorSceneViewWindow::drawUIDebuggerToggle(float iconH)
{
    auto* ui = MEngineSubsystemRegistry::getSubsystem<MViewportSubsystem>();
    if (!ui || !isPlayActive())
        return;

    ImGui::SameLine(0, OVL_PAD);
    overlayDivider(iconH);
    const bool visible = ui->isDebuggerVisible();
    if (overlayTextButton(visible ? "UI Debugger On" : "UI Debugger", "UI Debugger", visible))
        ui->setDebuggerVisible(!visible);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("RmlUi's debugger over the game UI: element inspector, event log, outlines.");
}

void MEditorSceneViewWindow::handleDragDropBehaviour()
{
    if (ImGui::BeginDragDropTarget())
    {
        // Highlight viewport edge
        ImGui::GetWindowDrawList()->AddRect(
            viewportMin,
            { viewportMin.x + viewportSize.x, viewportMin.y + viewportSize.y },
            IM_COL32(82, 160, 255, 180), 0.f, 0, 2.f);

        if (const ImGuiPayload* payload =
                ImGui::AcceptDragDropPayload(MAssetReferenceControl::ASSET_REF_TARGET_KEY.c_str()))
        {
            const SString droppedId(static_cast<const char*>(payload->Data));

            // Raycast BEFORE spawning so the new entity can't be hit by its own ray.
            auto* camera = MEngineSubsystemRegistry::getSubsystem<MViewManagement>()->getFirstActiveCamera();
            auto* scene  = MEngineSubsystemRegistry::getSubsystem<MSceneManager>()->getActiveScene();
            SVector3 rayOrigin, rayDir;

            if (camera && scene && MAssetDropSpawner::canSpawn(droppedId) &&
                screenPointToRay(camera, ImGui::GetMousePos(), rayOrigin, rayDir))
            {
                const SRaycastHit hit = SceneRaycast::castRay(scene, rayOrigin, rayDir);

                // Mesh → static mesh entity, audio clip → audio source,
                // .comp → composition instance. Selected by the spawner.
                if (MSpatialEntity* entity = MAssetDropSpawner::spawn(droppedId))
                    entity->setWorldPosition(hit.point);
            }
            else if (const auto widget = MEngineSubsystemRegistry::getSubsystem<IAssetManagerSubsystem>()
                                             ->getAssetById<MUIWidgetAsset>(droppedId))
            {
                // UI isn't placed in the scene; say how it is used instead.
                MWARN(SString::format("UI widgets are created from scripts, not placed in the scene: "
                                      "MUIWidget.create(\"{0}\"):addToViewport(0)", widget.toRefString()));
            }
        }
        ImGui::EndDragDropTarget();
    }
}


void MEditorSceneViewWindow::drawEditorSceneView(const float& deltaTime, const ImVec2& region)
{
    handleDragDropBehaviour();
    drawTransformHandles();
    drawSceneInfoOverlay();
    drawAxisLegend();
}

void MEditorSceneViewWindow::handleInput(float dt)
{
    if (!editorAppInst)
        return;

    if (editorAppInst->isSimulating() || editorAppInst->isPaused())
        return;

    const bool rmbOrMmbHeld = ImGui::IsMouseDown(ImGuiMouseButton_Right) ||
                              ImGui::IsMouseDown(ImGuiMouseButton_Middle);

    if (!viewportHovered && !rmbOrMmbHeld) return;
    auto* camera = MEngineSubsystemRegistry::getSubsystem<MViewManagement>()->getFirstActiveCamera();

    ImGui::GetIO().WantCaptureKeyboard = false;

    bool rmbHeld = handleCameraMouseInputs(camera, dt);

    if (rmbHeld)
        handleCameraKeyboardInputs(camera, dt);

    if (ImGui::IsKeyPressed(ImGuiKey_F))
        focusOnSelected(camera);

    // Transform tools: Q / W / E = translate / rotate / scale. While flying
    // (right mouse held) those keys move the camera instead, and a gizmo drag
    // keeps its tool until it ends. Not with Ctrl / Alt, so Ctrl+W etc. stay free.
    const ImGuiIO& io = ImGui::GetIO();
    if (!rmbHeld && !ImGuizmo::IsUsing() && !io.WantTextInput && !io.KeyCtrl && !io.KeyAlt)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_Q, false))      transformOperation = ImGuizmo::TRANSLATE;
        else if (ImGui::IsKeyPressed(ImGuiKey_W, false)) transformOperation = ImGuizmo::ROTATE;
        else if (ImGui::IsKeyPressed(ImGuiKey_E, false)) transformOperation = ImGuizmo::SCALE;
    }

    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
        !rmbHeld                                      &&
        !ImGuizmo::IsOver()                           &&
        !ImGuizmo::IsUsing())
    {
        trySelectEntity(camera);
    }

    float scroll = ImGui::GetIO().MouseWheel;
    if (scroll != 0.0f)
        cameraMoveSpeed = std::clamp(cameraMoveSpeed + scroll * 1.0f, 0.5f, 200.0f);
}

bool MEditorSceneViewWindow::handleCameraMouseInputs(MCameraEntity* camera, float dt)
{
    const bool   rmbHeld = ImGui::IsMouseDown(ImGuiMouseButton_Right);
    const bool   mmbHeld = ImGui::IsMouseDown(ImGuiMouseButton_Middle);
    const ImVec2 delta   = ImGui::GetIO().MouseDelta;

    if (rmbHeld || mmbHeld)
        ImGui::GetIO().WantCaptureMouse = true;

    if (rmbHeld)
    {
        cameraYaw   += delta.x * cameraSensitivity;
        cameraPitch -= delta.y * cameraSensitivity;
        cameraPitch  = std::clamp(cameraPitch, -89.0f, 89.0f);

        auto rot = glm::quat(glm::vec3(
            glm::radians(cameraPitch),
            glm::radians(-cameraYaw),
            0.0f));
        camera->setWorldRotation(rot);
    }

    if (mmbHeld)
    {
        SVector3 movement =
            camera->getRightVector() * (-delta.x * cameraMoveSpeed * 0.005f * dt * 60.0f) +
            camera->getUpVector()    * ( delta.y * cameraMoveSpeed * 0.005f * dt * 60.0f);
        camera->setWorldPosition(camera->getWorldPosition() + movement);
    }

    return rmbHeld;
}

void MEditorSceneViewWindow::handleCameraKeyboardInputs(MCameraEntity* camera, float dt)
{
    const float boost = ImGui::IsKeyDown(ImGuiKey_LeftShift) ? 4.0f : 1.0f;
    const float speed = cameraMoveSpeed * boost * dt;

    SVector3 pos = camera->getWorldPosition();

    if (ImGui::IsKeyDown(ImGuiKey_W)) pos += camera->getForwardVector() *  speed;
    if (ImGui::IsKeyDown(ImGuiKey_S)) pos += camera->getForwardVector() * -speed;
    if (ImGui::IsKeyDown(ImGuiKey_D)) pos += camera->getRightVector()   *  speed;
    if (ImGui::IsKeyDown(ImGuiKey_A)) pos += camera->getRightVector()   * -speed;
    if (ImGui::IsKeyDown(ImGuiKey_E)) pos += camera->getUpVector()      *  speed;
    if (ImGui::IsKeyDown(ImGuiKey_Q)) pos += camera->getUpVector()      * -speed;

    camera->setWorldPosition(pos);
}

void MEditorSceneViewWindow::focusOnSelected(MCameraEntity* camera)
{
    auto* sel = MEditorApplication::SelectedObject;
    if (!sel) return;

    auto spatial = dynamic_cast<MSpatialEntity*>(sel);
    if (spatial == nullptr) return;

    SVector3 target   = spatial->getWorldPosition();
    SVector3 backward = -camera->getForwardVector();
    camera->setWorldPosition(target + backward * 5.0f);
}

void MEditorSceneViewWindow::trySelectEntity(MCameraEntity* camera)
{
    ImVec2 mousePx = ImGui::GetMousePos();

    if (mousePx.x < viewportMin.x || mousePx.y < viewportMin.y ||
        mousePx.x > viewportMin.x + viewportSize.x ||
        mousePx.y > viewportMin.y + viewportSize.y)
        return;

    SVector3 rayOrigin, rayDir;
    if (!screenPointToRay(camera, mousePx, rayOrigin, rayDir))
        return;

    MSpatialEntity* hit = pickEntity(camera, rayOrigin, rayDir);
    MEditorApplication::SelectedObject = hit;
}

bool MEditorSceneViewWindow::screenPointToRay(MCameraEntity*   camera,
                                               const ImVec2&    screenPx,
                                               SVector3&        outOrigin,
                                               SVector3&        outDir) const
{
    if (viewportSize.x <= 0 || viewportSize.y <= 0) return false;

    float ndcX = ( 2.0f * (screenPx.x - viewportMin.x) / viewportSize.x) - 1.0f;
    float ndcY = (-2.0f * (screenPx.y - viewportMin.y) / viewportSize.y) + 1.0f;

    SMatrix4 proj  = camera->getProjectionMatrix(SVector2(viewportSize.x, viewportSize.y));
    SMatrix4 view  = camera->getViewMatrix();
    SMatrix4 invVP = glm::inverse(proj * view);

    SVector4 nearPt = invVP * SVector4(ndcX, ndcY, -1.0f, 1.0f);
    SVector4 farPt  = invVP * SVector4(ndcX, ndcY,  1.0f, 1.0f);

    nearPt /= nearPt.w;
    farPt  /= farPt.w;

    outOrigin = SVector3(nearPt);
    outDir    = glm::normalize(SVector3(farPt) - outOrigin);
    return true;
}

MSpatialEntity* MEditorSceneViewWindow::pickEntity(MCameraEntity*  camera,
                                                    const SVector3& rayOrigin,
                                                    const SVector3& rayDir,
                                                    float           pickRadiusPx) const
{
    auto* scene = MEngineSubsystemRegistry::getSubsystem<MSceneManager>()->getActiveScene();
    if (!scene) return nullptr;

    // proj[1][1] = (1 / tan(fovY/2)).  At depth d from the camera,
    // one pixel spans:  d / (proj[1][1] * viewportHeight * 0.5)  world units.
    // We use this to convert the constant screen-space tolerance into a
    // world-space tolerance that scales with distance - so an object 100 units
    // away is just as easy to click as one 2 units away.
    const SMatrix4 proj      = camera->getProjectionMatrix(SVector2(viewportSize.x, viewportSize.y));
    const SMatrix4 view      = camera->getViewMatrix();
    const float    focalLen  = proj[1][1];   // cot(fovY/2)
    const float    halfH     = viewportSize.y * 0.5f;

    MSpatialEntity* bestEntity = nullptr;
    float           bestDist   = FLT_MAX;   // 3-D ray-miss distance of best candidate

    std::function<void(MSpatialEntity*)> visit = [&](MSpatialEntity* e)
    {
        if (!e) return;
        if ((e->getEntityFlags() & EEntityFlags::HideInEditor) == EEntityFlags::HideInEditor)
            return;

        const SVector3 worldPos = e->getWorldPosition();

        // Depth along the ray (negative = behind camera, skip)
        const float t = glm::dot(worldPos - rayOrigin, rayDir);
        if (t <= 0.0f) goto children;

        {
            // 3-D closest-approach distance between the ray and the entity pivot
            const SVector3 closest3D  = rayOrigin + rayDir * t;
            const float    missDist   = glm::length(closest3D - worldPos);

            // Convert the screen-space tolerance into world units at this depth.
            // toleranceWorld = pickRadiusPx * (t / (focalLen * halfH))
            const float toleranceWorld = pickRadiusPx * (t / (focalLen * halfH));

            if (missDist <= toleranceWorld && missDist < bestDist)
            {
                bestDist   = missDist;
                bestEntity = e;
            }
        }

        children:
        for (auto* child : e->getChildren())
            visit(child);
    };

    for (auto* root : scene->getRootEntities())
        visit(root);

    return bestEntity;
}

void MEditorSceneViewWindow::setGizmosEnabled(bool enabled)
{
    gizmosEnabled = enabled;
    MGizmos::enableGizmos(enabled);
}

void MEditorSceneViewWindow::updateGizmosForPlayMode()
{
    // Paused still counts as play mode.
    const bool inPlayMode = editorAppInst->isSimulating() || editorAppInst->isPaused();
    if (inPlayMode == wasInPlayMode)
        return;
    wasInPlayMode = inPlayMode;

    if (inPlayMode)
    {
        gizmosBeforePlay = gizmosEnabled;
        setGizmosEnabled(false);
    }
    else
    {
        setGizmosEnabled(gizmosBeforePlay);
    }
}

void MEditorSceneViewWindow::drawTransformHandles()
{
    // One undo step per gizmo drag: opened when the drag starts, recorded
    // when it ends (or the handles go away mid-drag).
    auto* undo = MEngineSubsystemRegistry::getSubsystem<MEditorUtilitySubsystem>();

    // Always drawn: the Gizmos toggle only hides scene gizmos (MGizmos -
    // icons, wireframes, bounds), never the move / rotate / scale handles.
    if (!MEditorApplication::SelectedObject)
    {
        if (undo) undo->endEdit(this);
        return;
    }

    auto* primaryCamera = MEngineSubsystemRegistry::getSubsystem<MViewManagement>()->getFirstActiveCamera();
    if (!primaryCamera)
    {
        if (undo) undo->endEdit(this);
        return;
    }

    auto* selected = MEditorApplication::SelectedObject;
    auto* spatial = dynamic_cast<MSpatialEntity*>(selected);
    if (spatial == nullptr)
    {
        if (undo) undo->endEdit(this);
        return;
    }

    ImGuizmo::SetOrthographic(false);
    ImGuizmo::SetDrawlist();
    ImGuizmo::SetRect(viewportMin.x, viewportMin.y, viewportSize.x, viewportSize.y);

    SMatrix4 view = primaryCamera->getViewMatrix();
    SMatrix4 proj = primaryCamera->getProjectionMatrix(SVector2(viewportSize.x, viewportSize.y));
    SMatrix4 transform = spatial->getTransformMatrix();

    ImGui::SetNextItemAllowOverlap();
    ImGuizmo::Manipulate(glm::value_ptr(view), glm::value_ptr(proj), transformOperation, transformMode,
                         glm::value_ptr(transform));

    if (!ImGuizmo::IsUsing())
    {
        if (undo) undo->endEdit(this);
        return;
    }

    // First frame of the drag: the entity hasn't been changed yet.
    if (undo && !undo->isEditOpen(this))
    {
        const char* verb = transformOperation == ImGuizmo::ROTATE ? "Rotate "
                         : transformOperation == ImGuizmo::SCALE  ? "Scale "
                                                                  : "Move ";
        undo->beginEdit(this, spatial, SString(verb) + spatial->getName());
    }

    SVector3 newWorldPos, newWorldScale, newWorldRotEuler;
    ImGuizmo::DecomposeMatrixToComponents(glm::value_ptr(transform), glm::value_ptr(newWorldPos),
                                          glm::value_ptr(newWorldRotEuler), glm::value_ptr(newWorldScale));

    spatial->setWorldRotation(eulerToQuaternion(newWorldRotEuler));
    spatial->setWorldPosition(newWorldPos);

    SVector3 parentScale(1.0f);
    auto* parent = spatial->getParent();
    while (parent)
    {
        parentScale *= parent->getRelativeScale();
        parent = parent->getParent();
    }
    spatial->setRelativeScale(spatial->getParent() ? newWorldScale / parentScale : newWorldScale);
}


void MEditorSceneViewWindow::drawToolbar(bool playMode)
{
    const float iconH = ICON_SIZE;
    const float barH  = iconH + 14.0f;   // tight: 16px icon + padding

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(OVL_BG));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(OVL_PAD, 4.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,   ImVec2(4.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,  ImVec2(3.0f, 2.0f));
    ImGui::BeginChild("##scene_toolbar", ImVec2(0, barH), ImGuiChildFlags_None);
    {
        // -- Edit-mode only: transform operations + space mode ----------
        if (!playMode)
        {
            auto gizmoText = getCurrentTransformGizmoText();
            auto modeText  = getCurrentTransformModeText();

            // Transform operation label + T / R / S buttons
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(gizmoText.c_str());
            ImGui::SameLine(0, OVL_PAD);

            overlayDivider(iconH);

            if (overlayImageButton("##t", translateIcon, transformOperation == ImGuizmo::TRANSLATE))
                transformOperation = ImGuizmo::TRANSLATE;
            ImGui::SetItemTooltip("Translate (Q)");
            ImGui::SameLine(0, 2);
            if (overlayImageButton("##r", rotateIcon, transformOperation == ImGuizmo::ROTATE))
                transformOperation = ImGuizmo::ROTATE;
            ImGui::SetItemTooltip("Rotate (W)");
            ImGui::SameLine(0, 2);
            if (overlayImageButton("##s", scaleIcon, transformOperation == ImGuizmo::SCALE))
                transformOperation = ImGuizmo::SCALE;
            ImGui::SetItemTooltip("Scale (E)");

            // Space mode label + L / W buttons
            ImGui::SameLine(0, OVL_PAD);
            overlayDivider(iconH);

            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(modeText.c_str());
            ImGui::SameLine(0, OVL_PAD);

            if (overlayImageButton("##ml", localSpaceIcon, transformMode == ImGuizmo::LOCAL))
                transformMode = ImGuizmo::LOCAL;
            ImGui::SameLine(0, 2);
            if (overlayImageButton("##mw", worldSpaceIcon, transformMode == ImGuizmo::WORLD))
                transformMode = ImGuizmo::WORLD;

            ImGui::SameLine(0, OVL_PAD);
            overlayDivider(iconH);
        }

        // -- Always visible: gizmos toggle ------------------------------
        const char* eyeLabel = gizmosEnabled ? "Gizmos On" : "Gizmos Off";
        if (overlayTextButton(eyeLabel, eyeLabel, gizmosEnabled))
            setGizmosEnabled(!gizmosEnabled);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip(gizmosEnabled ? "Click to hide scene gizmos (icons, wireframes).\nTransform handles stay visible."
                                            : "Click to show scene gizmos (icons, wireframes).");

        // -- Always visible: render mode dropdown -----------------------
        ImGui::SameLine(0, OVL_PAD);
        overlayDivider(iconH);

        ImGui::AlignTextToFramePadding();
        {
            static const char* viewNames[] = {
                "Final", "Scene (HDR)", "Opaque", "Lighting", "Depth", "Light Mask", "Normals", "Surface", "Emission"
            };
            int cur = static_cast<int>(MCompositeStage::debugView);

            ImGui::PushStyleColor(ImGuiCol_FrameBg,        ImVec4(0.12f, 0.12f, 0.12f, 0.9f));
            ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.20f, 0.20f, 0.20f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_PopupBg,        ImVec4(0.15f, 0.15f, 0.15f, 1.0f));
            ImGui::SetNextItemWidth(100.0f);
            if (ImGui::Combo("##bufview", &cur, viewNames, IM_ARRAYSIZE(viewNames)))
                MCompositeStage::debugView = static_cast<EBufferDebugView>(cur);
            ImGui::PopStyleColor(3);
        }

        // -- Play only: RmlUi debugger -----------------------------------
        drawUIDebuggerToggle(iconH);

        // -- Edit-mode only: camera speed (right-aligned) ---------------
        if (!playMode)
        {
            const float sliderW = 80.0f;
            const float labelW  = ImGui::CalcTextSize("Speed").x;
            const float totalW  = labelW + 6.0f + sliderW + OVL_PAD;
            float rightX = ImGui::GetWindowWidth() - totalW;

            ImGui::SameLine(rightX);
            ImGui::AlignTextToFramePadding();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.6f, 0.6f, 0.6f, 1.0f));
            ImGui::TextUnformatted("Speed");
            ImGui::PopStyleColor();

            ImGui::SameLine(0, 6);
            ImGui::SetNextItemWidth(sliderW);
            ImGui::PushStyleColor(ImGuiCol_FrameBg,          ImVec4(0.15f, 0.15f, 0.15f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_SliderGrab,       ImVec4(0.4f,  0.6f,  1.0f,  1.0f));
            ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, ImVec4(0.5f,  0.7f,  1.0f,  1.0f));
            ImGui::SliderFloat("##spd", &cameraMoveSpeed, 0.5f, 200.0f, "%.0f");
            ImGui::PopStyleColor(3);
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(1);
}


void MEditorSceneViewWindow::drawFpsOverlay()
{
    const float margin = 10.0f;
    const float fpsW   = 90.0f;
    const float fpsH   = ImGui::GetTextLineHeightWithSpacing() * 2.0f + OVL_PAD * 2.0f;
    const float fpsX   = viewportMin.x + viewportSize.x - fpsW - margin;
    const float fpsY   = viewportMin.y + viewportSize.y - fpsH - margin;

    beginOverlayPanel("##fps_ovl", { fpsX, fpsY }, { fpsW, fpsH });
    {
        ImVec4 fpsColor;
        if      (displayFps >= 60.0f) fpsColor = ImVec4(0.35f, 0.90f, 0.35f, 1.0f);
        else if (displayFps >= 30.0f) fpsColor = ImVec4(0.95f, 0.80f, 0.20f, 1.0f);
        else                          fpsColor = ImVec4(0.95f, 0.30f, 0.25f, 1.0f);

        char fpsBuf[32];
        std::snprintf(fpsBuf, sizeof(fpsBuf), "%.0f FPS", displayFps);
        ImGui::PushStyleColor(ImGuiCol_Text, fpsColor);
        ImGui::TextUnformatted(fpsBuf);
        ImGui::PopStyleColor();

        char msBuf[32];
        const float ms = displayFps > 0.0f ? 1000.0f / displayFps : 0.0f;
        std::snprintf(msBuf, sizeof(msBuf), "%.1f ms", ms);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.5f, 0.5f, 0.5f, 1.0f));
        ImGui::TextUnformatted(msBuf);
        ImGui::PopStyleColor();
    }
    endOverlayPanel();
}

void MEditorSceneViewWindow::drawSceneInfoOverlay()
{
    const float margin = 10.0f;

    auto* camera = MEditorApplication::getSceneCamera();
    auto* sel    = MEditorApplication::SelectedObject;

    SString selLine = sel ? sel->getName() : SString("Nothing selected");
    SString camLine = "---";
    if (camera)
    {
        auto p  = camera->getWorldPosition();
        camLine = SString::format("({0:.1f}, {1:.1f}, {2:.1f})", p.x, p.y, p.z);
    }
    const char* hintLine = "F \xc2\xb7 Focus   RMB \xc2\xb7 Orbit";

    const float textW  = std::max({ ImGui::CalcTextSize(selLine.c_str()).x,
                                    ImGui::CalcTextSize(camLine.c_str()).x,
                                    ImGui::CalcTextSize(hintLine).x });
    const float panelW = textW + OVL_PAD * 2.0f + 20.0f;
    const float panelH = ImGui::GetTextLineHeightWithSpacing() * 3.0f + OVL_PAD * 2.0f;
    const float posY   = viewportMin.y + viewportSize.y - panelH - margin;

    beginOverlayPanel("##vp_info", { viewportMin.x + margin, posY }, { panelW, panelH });
    {
        // Row 1: selected object
        if (sel)
        {
            ImVec2 dotPos = ImGui::GetCursorScreenPos();
            dotPos.x += 2.0f;
            dotPos.y += ImGui::GetTextLineHeight() * 0.5f;
            ImGui::GetWindowDrawList()->AddCircleFilled(dotPos, 3.5f, IM_COL32(100, 160, 255, 220));
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 10.0f);
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
            ImGui::TextUnformatted(selLine.c_str());
            ImGui::PopStyleColor();
        }
        else
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.45f, 0.45f, 0.45f, 1.0f));
            ImGui::TextUnformatted(selLine.c_str());
            ImGui::PopStyleColor();
        }

        // Row 2: camera position
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 10.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.5f, 0.5f, 0.5f, 1.0f));
        ImGui::TextUnformatted(camLine.c_str());
        ImGui::PopStyleColor();

        // Row 3: shortcut hints
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 10.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.35f, 0.35f, 0.35f, 1.0f));
        ImGui::TextUnformatted(hintLine);
        ImGui::PopStyleColor();
    }
    endOverlayPanel();
}

void MEditorSceneViewWindow::drawAxisLegend()
{
    auto* camera = MEngineSubsystemRegistry::getSubsystem<MViewManagement>()->getFirstActiveCamera();
    if (!camera) return;

    const float axisLen = 28.0f;
    const float margin  = 20.0f;

    // Place the legend in the top-right, below the camera speed overlay
    ImVec2 center = {
        viewportMin.x + viewportSize.x - margin - axisLen,
        viewportMin.y + margin + axisLen + 10.0f
    };

    // Extract rotation part of the view matrix.
    // Multiplying a world-space axis by this gives us the direction
    // in view space (X-right, Y-up, Z-out-of-screen).
    glm::mat3 viewRot = glm::mat3(camera->getViewMatrix());

    glm::vec3 xWorld = viewRot * glm::vec3(1.0f, 0.0f, 0.0f);
    glm::vec3 yWorld = viewRot * glm::vec3(0.0f, 1.0f, 0.0f);
    glm::vec3 zWorld = viewRot * glm::vec3(0.0f, 0.0f, 1.0f);

    // View X maps to screen right, view Y maps to screen up (ImGui Y is down,
    // so we negate it).
    ImVec2 xEnd = { center.x + xWorld.x * axisLen, center.y - xWorld.y * axisLen };
    ImVec2 yEnd = { center.x + yWorld.x * axisLen, center.y - yWorld.y * axisLen };
    ImVec2 zEnd = { center.x + zWorld.x * axisLen, center.y - zWorld.y * axisLen };

    auto* dl = ImGui::GetWindowDrawList();
    const float thickness = 2.0f;

    const ImU32 colX = IM_COL32(220, 50,  50,  255);
    const ImU32 colY = IM_COL32(50,  220, 50,  255);
    const ImU32 colZ = IM_COL32(50,  100, 220, 255);

    dl->AddLine(center, xEnd, colX, thickness);
    dl->AddLine(center, yEnd, colY, thickness);
    dl->AddLine(center, zEnd, colZ, thickness);

    // Place labels slightly beyond each axis endpoint
    auto nudge = [&](ImVec2 end) -> ImVec2 {
        float dx = end.x - center.x;
        float dy = end.y - center.y;
        float len = std::sqrt(dx * dx + dy * dy);
        if (len < 0.001f) return end;
        float scale = 6.0f / len;
        return { end.x + dx * scale - 3.0f, end.y + dy * scale - 5.0f };
    };

    dl->AddText(nudge(xEnd), colX, "X");
    dl->AddText(nudge(yEnd), colY, "Y");
    dl->AddText(nudge(zEnd), colZ, "Z");
}

void MEditorSceneViewWindow::updateRenderTarget()
{
    SRenderBuffer* buf = nullptr;
    if (SRenderBuffer::makeFromRenderTarget(&renderTexture, buf))
        MEngineSubsystemRegistry::getSubsystem<IRenderPipelineManagerSubsystem>()->setRenderTarget(buf);
}


SString MEditorSceneViewWindow::getCurrentTransformGizmoText() const
{
    switch (transformOperation)
    {
        case ImGuizmo::TRANSLATE: return "Translate";
        case ImGuizmo::ROTATE:    return "Rotate";
        case ImGuizmo::SCALE:     return "Scale";
        default:                  return "???";
    }
}

SString MEditorSceneViewWindow::getCurrentTransformModeText() const
{
    switch (transformMode)
    {
        case ImGuizmo::LOCAL: return "Local";
        case ImGuizmo::WORLD: return "World";
        default:              return "???";
    }
}
