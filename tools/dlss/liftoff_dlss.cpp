// SPDX-License-Identifier: MIT
// Liftoff's optional DLSS module (liftoff_dlss.dll): DLSS Super Resolution through NVIDIA Streamline for the runtime's Vulkan renderer.
// A separate program under the MIT licence: the runtime (AGPL) only loads it when it is present and calls the functions of
// runtime/nvn/vk/liftoff_dlss.h. NVIDIA's own files (sl.*.dll, nvngx_dlss.dll) come from NVIDIA's SDK and are loaded at run time.
// Copyright (C) 2026 the Liftoff contributors.
//
// Build (Windows, MinGW-w64): python tools/dlss/build.py --streamline <Streamline SDK folder>
#include "../../runtime/nvn/vk/liftoff_dlss.h"

#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "sl.h"
#include "sl_dlss.h"
#include "sl_dlss_g.h"
#include "sl_reflex.h"
#include "sl_pcl.h"
#include "sl_helpers_vk.h"

namespace {

struct State {
    HMODULE interposer = nullptr;
    PFN_vkGetInstanceProcAddr gipa = nullptr;
    PFun_slInit *init = nullptr;
    PFun_slShutdown *shut = nullptr;
    PFun_slIsFeatureSupported *supported = nullptr;
    PFun_slGetNewFrameToken *token = nullptr;
    PFun_slSetConstants *constants = nullptr;
    PFun_slSetTagForFrame *tag = nullptr;
    PFun_slEvaluateFeature *evaluate = nullptr;
    PFun_slGetFeatureFunction *function = nullptr;
    PFun_slFreeResources *free_resources = nullptr;
    PFun_slSetVulkanInfo *set_vulkan = nullptr;
    PFun_slDLSSSetOptions *dlss_options = nullptr;
    PFun_slDLSSGetOptimalSettings *dlss_optimal = nullptr;
    PFun_slDLSSGGetState *dlssg_state = nullptr;
    PFun_slDLSSGSetOptions *dlssg_options = nullptr;     // frame generation (NXRT_VK_FG=dlss)
    PFun_slReflexSetOptions *reflex_options = nullptr;
    PFun_slReflexSleep *reflex_sleep = nullptr;
    PFun_slPCLSetMarker *pcl_marker = nullptr;
    bool fg_wanted = false, fg_ready = false;
    uint32_t fg_state = ~0u;
    void (*log)(const char *) = nullptr;
    bool ready = false, device = false;
    uint32_t mode[2] = {~0u, ~0u}, out_w[2] = {}, out_h[2] = {};
    char version[96] = "DLSS (Streamline)";
} g;

void say(const char *format, ...) {
    if (!g.log) return;
    char line[512];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof line, format, args);
    va_end(args);
    g.log(line);
}

void sl_log(sl::LogType type, const char *message) {
    static int verbose = -1;
    if (verbose < 0) { const char *e = getenv("LIFTOFF_DLSS_VERBOSE"); verbose = e && *e == '1'; }
    if (type != sl::LogType::eInfo || verbose) say("streamline: %s", message);
}

template <typename T> bool get(T *&out, const char *name) {
    out = reinterpret_cast<T *>(reinterpret_cast<void *>(GetProcAddress(g.interposer, name)));
    return out != nullptr;
}

PFN_vkGetInstanceProcAddr load(const char *dir, void (*log)(const char *)) {
    g.log = log;
    if (g.ready) return g.gipa;
    wchar_t wdir[1024];
    if (!dir || !*dir || !MultiByteToWideChar(CP_UTF8, 0, dir, -1, wdir, 1000)) return nullptr;
    std::wstring path = std::wstring(wdir) + L"\\sl.interposer.dll";
    g.interposer = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!g.interposer) { say("sl.interposer.dll not found in %s", dir); return nullptr; }
    if (!get(g.init, "slInit") || !get(g.shut, "slShutdown") || !get(g.supported, "slIsFeatureSupported") ||
        !get(g.token, "slGetNewFrameToken") || !get(g.constants, "slSetConstants") || !get(g.tag, "slSetTagForFrame") ||
        !get(g.evaluate, "slEvaluateFeature") || !get(g.function, "slGetFeatureFunction") || !get(g.free_resources, "slFreeResources") ||
        !get(g.set_vulkan, "slSetVulkanInfo")) { say("sl.interposer.dll lacks entry points"); return nullptr; }
    g.gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(reinterpret_cast<void *>(GetProcAddress(g.interposer, "vkGetInstanceProcAddr")));
    if (!g.gipa) return nullptr;
    sl::Preferences preferences{};
    const wchar_t *plugins[] = {wdir};
    preferences.pathsToPlugins = plugins;
    preferences.numPathsToPlugins = 1;
    const char *fg = getenv("NXRT_VK_FG");
    g.fg_wanted = fg && !strcmp(fg, "dlss");
    const sl::Feature features[] = {sl::kFeatureDLSS, sl::kFeatureDLSS_G, sl::kFeatureReflex, sl::kFeaturePCL};
    preferences.featuresToLoad = features;
    preferences.numFeaturesToLoad = g.fg_wanted ? 4 : 1;
    preferences.renderAPI = sl::RenderAPI::eVulkan;
    preferences.engine = sl::EngineType::eCustom;
    preferences.engineVersion = "Liftoff";
    preferences.projectId = "e6976824-7f6d-44c9-9196-11f0912b3a78";
    preferences.logMessageCallback = sl_log;
    const char *verbose = getenv("LIFTOFF_DLSS_VERBOSE");   // NVIDIA's own messages, for diagnosis
    preferences.logLevel = verbose && *verbose == '1' ? sl::LogLevel::eVerbose : sl::LogLevel::eDefault;
    preferences.flags = sl::PreferenceFlags::eDisableCLStateTracking | sl::PreferenceFlags::eUseFrameBasedResourceTagging | sl::PreferenceFlags::eDisableDebugText;
    sl::Result r = g.init(preferences, sl::kSDKVersion);
    if (r != sl::Result::eOk) { say("slInit failed (%d)", (int)r); return nullptr; }
    g.ready = true;
    snprintf(g.version, sizeof g.version, "DLSS through Streamline %d.%d.%d", SL_VERSION_MAJOR, SL_VERSION_MINOR, SL_VERSION_PATCH);
    return g.gipa;
}

int device(VkInstance instance, VkPhysicalDevice physical, VkDevice dev, uint32_t family, uint32_t index) {
    if (!g.ready) return 0;
    sl::AdapterInfo adapter{};
    adapter.vkPhysicalDevice = physical;
    sl::Result r = g.supported(sl::kFeatureDLSS, adapter);
    if (r != sl::Result::eOk) { say("DLSS is not supported on this GPU (%d)", (int)r); return 0; }
    // The device was created through Streamline's vkGetInstanceProcAddr, so it already knows it; this names the queue it is used on.
    sl::VulkanInfo info{};
    info.device = dev; info.instance = instance; info.physicalDevice = physical;
    info.computeQueueIndex = index; info.computeQueueFamily = family;
    info.graphicsQueueIndex = index; info.graphicsQueueFamily = family;
    r = g.set_vulkan(info);
    if (r != sl::Result::eOk) say("slSetVulkanInfo: %d (continuing)", (int)r);
    void *symbol = nullptr;
    if (g.function(sl::kFeatureDLSS, "slDLSSSetOptions", symbol) != sl::Result::eOk || !symbol) { say("no slDLSSSetOptions"); return 0; }
    g.dlss_options = reinterpret_cast<PFun_slDLSSSetOptions *>(symbol);
    if (g.fg_wanted) {
        sl::AdapterInfo ga{}; ga.vkPhysicalDevice = physical;
        sl::Result gr = g.supported(sl::kFeatureDLSS_G, ga);
        void *s1 = nullptr, *s2 = nullptr, *s3 = nullptr, *s4 = nullptr, *s5 = nullptr;
        if (gr != sl::Result::eOk) say("DLSS frame generation is not supported on this GPU (%d)", (int)gr);
        else if (g.function(sl::kFeatureDLSS_G, "slDLSSGSetOptions", s1) != sl::Result::eOk || !s1 ||
                 g.function(sl::kFeatureReflex, "slReflexSetOptions", s2) != sl::Result::eOk || !s2 ||
                 g.function(sl::kFeaturePCL, "slPCLSetMarker", s3) != sl::Result::eOk || !s3) say("DLSS frame generation: its functions are missing");
        else {
            g.dlssg_options = reinterpret_cast<PFun_slDLSSGSetOptions *>(s1);
            if (g.function(sl::kFeatureDLSS_G, "slDLSSGGetState", s4) == sl::Result::eOk && s4) g.dlssg_state = reinterpret_cast<PFun_slDLSSGGetState *>(s4);
            g.reflex_options = reinterpret_cast<PFun_slReflexSetOptions *>(s2);
            g.pcl_marker = reinterpret_cast<PFun_slPCLSetMarker *>(s3);
            if (g.function(sl::kFeatureReflex, "slReflexSleep", s5) == sl::Result::eOk && s5) g.reflex_sleep = reinterpret_cast<PFun_slReflexSleep *>(s5);
            sl::ReflexOptions ro{}; ro.mode = sl::ReflexMode::eLowLatency;   // DLSS-G needs Reflex on (status 0x2 otherwise)
            sl::Result rr = g.reflex_options(ro);
            if (rr != sl::Result::eOk) say("slReflexSetOptions: %d (continuing)", (int)rr);
            g.fg_ready = true;
        }
    }
    symbol = nullptr;
    if (g.function(sl::kFeatureDLSS, "slDLSSGetOptimalSettings", symbol) == sl::Result::eOk) g.dlss_optimal = reinterpret_cast<PFun_slDLSSGetOptimalSettings *>(symbol);
    g.device = true;
    return 1;
}

sl::Resource image(const liftoff_dlss_image &i) {
    sl::Resource r(sl::ResourceType::eTex2d, (void *)i.image, (void *)i.memory, (void *)i.view, (uint32_t)i.layout);
    r.width = i.width; r.height = i.height; r.nativeFormat = (uint32_t)i.format; r.mipLevels = 1; r.arrayLayers = 1; r.flags = 0; r.usage = i.usage;
    return r;
}

int upscale(const liftoff_dlss_frame *f) {
    if (!g.device || !f || f->view > 1) return -1;
    sl::ViewportHandle view(f->view);
    static const sl::DLSSMode modes[] = {sl::DLSSMode::eDLAA, sl::DLSSMode::eMaxQuality, sl::DLSSMode::eBalanced, sl::DLSSMode::eMaxPerformance, sl::DLSSMode::eUltraPerformance};
    // The mode is set by the sizes: the first whose render size range (slDLSSGetOptimalSettings) holds this view's render size
    uint32_t q = 4;
    if (g.dlss_optimal) {
        for (uint32_t m = 0; m < 5; m++) {
            sl::DLSSOptions o{}; o.mode = modes[m]; o.outputWidth = f->output_width; o.outputHeight = f->output_height;
            sl::DLSSOptimalSettings best{};
            if (g.dlss_optimal(o, best) != sl::Result::eOk) continue;
            if (f->render_width >= best.renderWidthMin && f->render_width <= best.renderWidthMax &&
                f->render_height >= best.renderHeightMin && f->render_height <= best.renderHeightMax) { q = m; break; }
        }
    }
    if (g.mode[f->view] != q || g.out_w[f->view] != f->output_width || g.out_h[f->view] != f->output_height) {
        sl::DLSSOptions options{};
        options.mode = modes[q];
        options.outputWidth = f->output_width; options.outputHeight = f->output_height;
        options.colorBuffersHDR = sl::Boolean::eFalse;
        sl::Result r = g.dlss_options(view, options);
        if (r != sl::Result::eOk) { say("slDLSSSetOptions failed (%d)", (int)r); return (int)r; }
        g.mode[f->view] = q; g.out_w[f->view] = f->output_width; g.out_h[f->view] = f->output_height;
        say("view %u: mode %u (0 DLAA .. 4 ultra performance), %ux%u -> %ux%u", f->view, q, f->render_width, f->render_height, f->output_width, f->output_height);
    }
    sl::FrameToken *token = nullptr;
    uint32_t frame = f->frame;
    if (g.token(token, &frame) != sl::Result::eOk || !token) return -2;
    sl::Constants c{};
    // Identity matrices: DLSS Super Resolution works from the motion vectors (the camera's motion is in them)
    sl::float4x4 id{};
    id.setRow(0, {1, 0, 0, 0}); id.setRow(1, {0, 1, 0, 0}); id.setRow(2, {0, 0, 1, 0}); id.setRow(3, {0, 0, 0, 1});
    c.cameraViewToClip = id; c.clipToCameraView = id; c.clipToLensClip = id; c.clipToPrevClip = id; c.prevClipToClip = id;
    c.cameraPos = {0, 0, 0}; c.cameraUp = {0, 1, 0}; c.cameraRight = {1, 0, 0}; c.cameraFwd = {0, 0, 1};
    c.jitterOffset = {f->jitter_x, f->jitter_y};
    c.mvecScale = {f->motion_scale_x / (float)f->render_width, f->motion_scale_y / (float)f->render_height};
    c.cameraPinholeOffset = {0, 0};
    c.cameraNear = f->near_plane; c.cameraFar = f->far_plane; c.cameraFOV = f->vertical_fov;
    c.cameraAspectRatio = (float)f->render_width / (float)f->render_height;
    c.depthInverted = f->depth_inverted ? sl::Boolean::eTrue : sl::Boolean::eFalse;
    c.cameraMotionIncluded = sl::Boolean::eTrue;
    c.motionVectors3D = sl::Boolean::eFalse;
    c.reset = f->reset ? sl::Boolean::eTrue : sl::Boolean::eFalse;
    sl::Result r = g.constants(c, *token, view);
    if (r != sl::Result::eOk) { say("slSetConstants failed (%d)", (int)r); return (int)r; }
    sl::Resource color = image(f->color), depth = image(f->depth), motion = image(f->motion), output = image(f->output);
    sl::Extent in{0, 0, f->render_width, f->render_height}, out{0, 0, f->output_width, f->output_height};
    const sl::ResourceTag tags[] = {
        {&color, sl::kBufferTypeScalingInputColor, sl::eValidUntilEvaluate, &in},
        {&depth, sl::kBufferTypeDepth, sl::eValidUntilEvaluate, &in},
        {&motion, sl::kBufferTypeMotionVectors, sl::eValidUntilEvaluate, &in},
        {&output, sl::kBufferTypeScalingOutputColor, sl::eValidUntilEvaluate, &out},
    };
    auto *cmd = reinterpret_cast<sl::CommandBuffer *>(f->commands);
    r = g.tag(*token, view, tags, 4, cmd);
    if (r != sl::Result::eOk) { say("slSetTagForFrame failed (%d)", (int)r); return (int)r; }
    const sl::BaseStructure *parameters[] = {&view};
    r = g.evaluate(sl::kFeatureDLSS, *token, parameters, 1, cmd);
    if (r != sl::Result::eOk) { say("slEvaluateFeature failed (%d)", (int)r); return (int)r; }
    return 0;
}

void release(uint32_t v) {
    if (!g.device || v > 1) return;
    g.free_resources(sl::kFeatureDLSS, sl::ViewportHandle(v));
    g.mode[v] = ~0u;
}

void shutdown() {
    if (g.ready) g.shut();
    g.ready = g.device = false;
}

const char *version() { return g.version; }

int fg_ready() { return g.fg_ready ? 1 : 0; }

int fg_prepare(const liftoff_dlss_fg *f) {
    if (!g.fg_ready || !f) return -1;
    sl::ViewportHandle view(0);
    sl::FrameToken *token = nullptr;
    uint32_t frame = f->frame;
    if (g.token(token, &frame) != sl::Result::eOk || !token) return -2;
    sl::DLSSGOptions o{};
    o.mode = f->enable ? sl::DLSSGMode::eOn : sl::DLSSGMode::eOff;
    o.numFramesToGenerate = 1;
    if (f->only_interpolated) o.flags = sl::DLSSGFlags::eShowOnlyInterpolatedFrame;
    o.numBackBuffers = f->back_images;
    o.mvecDepthWidth = f->render_width; o.mvecDepthHeight = f->render_height;
    o.colorWidth = f->back_width; o.colorHeight = f->back_height;
    sl::Result r = g.dlssg_options(view, o);
    if (r != sl::Result::eOk) { say("slDLSSGSetOptions failed (%d)", (int)r); return (int)r; }
    // Reflex: the frame's markers, in order (the picture is one frame for it) and its sleep
    if (g.reflex_sleep) g.reflex_sleep(*token);
    g.pcl_marker(sl::PCLMarker::eSimulationStart, *token); g.pcl_marker(sl::PCLMarker::eSimulationEnd, *token);
    g.pcl_marker(sl::PCLMarker::eRenderSubmitStart, *token); g.pcl_marker(sl::PCLMarker::eRenderSubmitEnd, *token);
    g.pcl_marker(sl::PCLMarker::ePresentStart, *token);
    {   // the pictures DLSS-G showed since the last look: added up over 300 game pictures
        static uint32_t count = 0; static uint64_t shown = 0; static uint32_t status = 0;
        if (g.dlssg_state) {
            sl::DLSSGState st{};
            sl::Result gs = g.dlssg_state(view, st, &o);
            static int traced = 0; if (traced < 12 && f->enable) { traced++; say("slDLSSGGetState: result %d, status 0x%x, presented %u, max to generate %u", (int)gs, (unsigned)st.status, (unsigned)st.numFramesActuallyPresented, (unsigned)st.numFramesToGenerateMax); }
            if (gs == sl::Result::eOk) { shown += st.numFramesActuallyPresented; status |= (uint32_t)st.status; }
            if (++count % 300 == 0) { say("DLSS-G: status 0x%x, %llu pictures shown for 300 game pictures", status, (unsigned long long)shown); shown = 0; status = 0; }
        }
    }
    if (!f->enable) return 0;
    sl::Constants c{};
    sl::float4x4 id{};
    id.setRow(0, {1, 0, 0, 0}); id.setRow(1, {0, 1, 0, 0}); id.setRow(2, {0, 0, 1, 0}); id.setRow(3, {0, 0, 0, 1});
    c.cameraViewToClip = id; c.clipToCameraView = id; c.clipToLensClip = id; c.clipToPrevClip = id; c.prevClipToClip = id;
    c.cameraPos = {0, 0, 0}; c.cameraUp = {0, 1, 0}; c.cameraRight = {1, 0, 0}; c.cameraFwd = {0, 0, 1};
    c.jitterOffset = {f->jitter_x, f->jitter_y};
    c.mvecScale = {1.0f / (float)f->render_width, 1.0f / (float)f->render_height};
    c.cameraPinholeOffset = {0, 0};
    c.cameraNear = f->near_plane; c.cameraFar = f->far_plane; c.cameraFOV = f->vertical_fov;
    c.cameraAspectRatio = (float)f->render_width / (float)f->render_height;
    c.depthInverted = sl::Boolean::eTrue;
    c.cameraMotionIncluded = sl::Boolean::eTrue;
    c.motionVectors3D = sl::Boolean::eFalse;
    c.reset = f->reset ? sl::Boolean::eTrue : sl::Boolean::eFalse;
    r = g.constants(c, *token, view);
    if (r != sl::Result::eOk) { say("slSetConstants (frame generation) failed (%d)", (int)r); return (int)r; }
    sl::Resource depth = image(f->depth), motion = image(f->motion), hudless = image(f->hudless);
    sl::Extent in{0, 0, f->render_width, f->render_height}, back{0, 0, f->back_width, f->back_height};
    sl::ResourceTag tags[3] = {
        {&depth, sl::kBufferTypeDepth, sl::ResourceLifecycle::eValidUntilPresent, &in},
        {&motion, sl::kBufferTypeMotionVectors, sl::ResourceLifecycle::eValidUntilPresent, &in},
        {&hudless, sl::kBufferTypeHUDLessColor, sl::ResourceLifecycle::eValidUntilPresent, &back},
    };
    auto *cmd = reinterpret_cast<sl::CommandBuffer *>(f->commands);
    r = g.tag(*token, view, tags, f->hudless.image ? 3 : 2, cmd);
    if (r != sl::Result::eOk) { say("slSetTagForFrame (frame generation) failed (%d)", (int)r); return (int)r; }
    return 0;
}

void fg_present_done(uint32_t frame) {
    if (!g.fg_ready) return;
    sl::FrameToken *token = nullptr;
    uint32_t f = frame;
    if (g.token(token, &f) == sl::Result::eOk && token) g.pcl_marker(sl::PCLMarker::ePresentEnd, *token);
}

const liftoff_dlss_api api = {LIFTOFF_DLSS_ABI, load, device, upscale, release, shutdown, version, fg_ready, fg_prepare, fg_present_done};

} // namespace

extern "C" __declspec(dllexport) const liftoff_dlss_api *liftoff_dlss_get(void) { return &api; }
