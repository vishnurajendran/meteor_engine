//
// Created by ssj5v on 21-03-2026.
//
#include <GL/glew.h>
#include "render_pipeline.h"
#include "core/engine/texture/textureasset.h"
#include "buffers/render/renderbuffer.h"
#include "core/engine/camera/camera_spatial_entity.h"
#include "core/engine/camera/viewmanagement.h"
#include "core/profiling/simple_profiler/simple_profiler.h"
#include "core/utils/frustum.h"
#include "core/utils/logger.h"
#include "core/engine/subsystem/subsystem_registry.h"
#include "core/graphics/core/render-pipeline/render_pipeline_manager_interface.h"
#include "render_queue.h"
#include "shader_globals.h"
#include "stages/clear/clear_stage.h"
#include "stages/composite/composite_stage.h"
#include "stages/lighting/lighting_stage.h"
#include "stages/opaque/opaque_stage.h"
#include "stages/prepass/prepass_stage.h"
#include "stages/postprocess/post_process_stage.h"
#include "postprocess/post_process_stack.h"
#include "stages/resolve/resolve_stage.h"
#include "stages/shadow/shadow_stage.h"
#include "stages/skybox/procedural_sky/procedural_sky_stage.h"
#include "stages/skybox/skybox_stage.h"
#include "stages/transparent/transparent_stage.h"

MRenderPipeline::~MRenderPipeline()
{
    cleanup();
}

// ---------------------------------------------------------------------------
// Init / cleanup
// ---------------------------------------------------------------------------

void MRenderPipeline::init()
{
    if (initialised)
        return;

    // Attachments first - stages fetch them in init().
    addAttachment<MPostProcessStack>();   // effects + settings, edited via MPostProcessStackEntity

    // Run order comes from each stage's getSortingOrder():
    //   clear -> prepass -> shadow -> skybox -> opaque -> lighting
    //   -> resolve -> post (opaque) -> transparent -> post -> composite
    // Add order only matters for init(): the skybox stages look up
    // BUFFER_OPAQUE, so they must be added after MOpaqueStage; MResolveStage
    // needs BUFFER_DEPTH (prepass) and MTransparentStage needs BUFFER_SCENE
    // (resolve).
    addStage<MClearStage>();              // clear BUFFER_OPAQUE (runs first)
    addStage<MPrepassStage>();            // depth/normal/surface -> BUFFER_DEPTH, BUFFER_NORMAL, BUFFER_SURFACE
    addStage<MShadowStage>();             // shadow map         -> BUFFER_SHADOW
    addStage<MOpaqueStage>();             // opaque geometry    -> BUFFER_OPAQUE (reuses prepass depth)
    addStage<MLightingStage>();           // fullscreen lighting -> BUFFER_LIGHTS (no mesh loop)
    addStage<MResolveStage>();            // albedo x light     -> BUFFER_SCENE (linear HDR)
    addStage<MPostProcessOpaqueStage>();  // post effects on opaque only (SSAO, ...)
    addStage<MTransparentStage>();        // forward-lit transparents, blended into BUFFER_SCENE
    addStage<MPostProcessStage>();        // post effects on the finished image (tonemapping, ...)
    addStage<MSkyboxStage>();             // cubemap skybox     (runs after shadow)
    addStage<MProceduralSkyboxStage>();   // procedural skybox  (runs after shadow)
    addStage<MCompositeStage>();          // blits all buffers  -> render target

    initialised = true;
    MLOG("MRenderPipeline:: Initialised");
}

void MRenderPipeline::initManual()
{
    if (initialised)
        return;

    // Mark as ready without adding any stages.
    // The caller adds only the stages it needs via addStage<T>().
    initialised = true;
}

void MRenderPipeline::cleanup()
{
    if (!initialised)
        return;

    for (auto* stage : renderStages)
        stage->cleanup(this);

    while (!renderStages.empty())
    {
        delete renderStages.back();
        renderStages.pop_back();
    }

    // After the stages, which may hold attachment pointers until cleanup().
    attachments.clear(this);

    renderItems.clear();
    compositeFlags = ECF_None;
    initialised = false;
}

// ---------------------------------------------------------------------------
// Render target
// ---------------------------------------------------------------------------

void MRenderPipeline::setRenderBuffer(SRenderBuffer* renderBuffer)
{
    if (!initialised)
        return;

    bufferRegistry.setRenderBuffer(renderBuffer);

    if (renderBuffer)
    {
        const auto res = renderBuffer->getResolution();
        bufferRegistry.resizeAll(static_cast<int>(res.x), static_cast<int>(res.y));
        attachments.resizeAll(static_cast<int>(res.x), static_cast<int>(res.y));
    }
}

// ---------------------------------------------------------------------------
// IRenderItemCollector
// ---------------------------------------------------------------------------

void MRenderPipeline::submitRenderItem(const SRenderItem& item)
{
    if (!initialised)
        return;

    renderItems.push_back(item);
}

// ---------------------------------------------------------------------------
// Frame lifecycle
// ---------------------------------------------------------------------------

void MRenderPipeline::preRender()
{
    START_PROFILING_SAMPLE("RenderPipeline.PreRender")
    if (!initialised)
        return;

    // In manual item mode (thumbnail pipeline, reflection probes, etc.),
    // items are submitted externally via clearRenderItems() + submitRenderItem()
    // BEFORE preRender() is called. Do not overwrite them.
    if (!manualItemMode)
    {
        renderItems.clear();
        clearCompositeFlags();
        if (auto* renderer = MEngineSubsystemRegistry::getSubsystem<IRenderPipelineManagerSubsystem>())
            renderer->getRenderQueue().collectAll(this);
    }

    if (!bufferRegistry.getRenderBuffer())
        return;

    // -- Frustum cull against the active camera --------------------------------
    // Skip frustum culling in manual item mode -- the caller controls
    // what items are submitted and may be using a camera that is not
    // registered with MViewManagement.
    if (!manualItemMode)
    {
        MCameraEntity* camera = MEngineSubsystemRegistry::getSubsystem<MViewManagement>()->getFirstActiveCamera();
        if (camera)
        {
            const SVector2 res = bufferRegistry.getRenderBuffer()->getResolution();
            const SMatrix4 vp  = camera->getProjectionMatrix(res) * camera->getViewMatrix();

            SFrustum frustum;
            frustum.extractFromVP(vp);

            // Flag, don't erase — the shadow stage still needs off-screen
            // casters, and culls them per light against the light's volume.
            for (SRenderItem& item : renderItems)
            {
                // Degenerate bounds (min == max) mean "no bounds" — never cull.
                item.cameraVisible = (item.bounds.min == item.bounds.max)
                                     || frustum.testAABB(item.bounds);
            }
        }
    }

    std::sort(renderItems.begin(), renderItems.end(),
              [](const SRenderItem& a, const SRenderItem& b)
              { return a.sortOrder < b.sortOrder; });

    // -- Split by render mode, once, for every stage --------------------------
    opaqueItems.clear();
    transparentItems.clear();
    for (const SRenderItem& item : renderItems)
    {
        if (item.isTransparent()) transparentItems.push_back(item);
        else                      opaqueItems.push_back(item);
    }

    for (auto* stage : renderStages)
        stage->preRender(this);
    STOP_PROFILING_SAMPLE("RenderPipeline.PreRender")
}

void MRenderPipeline::render()
{
    START_PROFILING_SAMPLE("RenderPipeline.Render")
    if (!initialised || !bufferRegistry.getRenderBuffer())
        return;

    // Time and this target's size for every shader (meteor_frame_utils.glsl).
    // Here rather than in preRender: another pipeline (thumbnails) may render
    // between this one's preRender and render.
    MShaderGlobals::update(bufferRegistry.getRenderBuffer()->getResolution());

    for (auto* stage : renderStages)
        stage->render(this);

    // Hand sRGB textures back to the UI with decoding off.
    MTextureAsset::endRenderingDecode();
    STOP_PROFILING_SAMPLE("RenderPipeline.Render")
}

void MRenderPipeline::postRender()
{
    START_PROFILING_SAMPLE("RenderPipeline.PostRender")
    if (!initialised || !bufferRegistry.getRenderBuffer())
        return;

    for (auto* stage : renderStages)
        stage->postRender(this);

    forceResetGLStates();
    STOP_PROFILING_SAMPLE("RenderPipeline.PostRender")
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

void MRenderPipeline::forceResetGLStates()
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glUseProgram(0);
    glBindVertexArray(0);
}