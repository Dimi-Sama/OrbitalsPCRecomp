// SPDX-License-Identifier: MIT
// Liftoff's optional DLSS module for Linux (liftoff_dlss.so): DLSS Super Resolution through NVIDIA's NGX Vulkan API, the one NVIDIA ships
// for native Linux games (NVIDIA/DLSS on GitHub: libnvsdk_ngx.a and libnvidia-ngx-dlss.so.<version>; Streamline has no Linux Vulkan support).
// A separate program under the MIT licence: the runtime (AGPL) only loads it when it is present and calls the functions of
// runtime/nvn/vk/liftoff_dlss.h. NVIDIA's own files come from NVIDIA's SDK and are loaded at run time by NGX.
// Copyright (C) 2026 the Liftoff contributors.
//
// Frame generation (DLSS-G) is NGX's separate feature (libnvidia-ngx-dlssg.so.<version>, put next to the executable too): the module makes the
// interpolated picture (liftoff_dlss_fg_evaluate) and the runtime presents it (vk_fgn.c). The Streamline entry points (fg_ready, fg_prepare)
// stay off; liftoff_dlss_fg_available tells whether NGX offers DLSS-G on this GPU. Not tested on NVIDIA hardware yet.
//
// Build: python tools/dlss/build_linux.py --sdk <the NVIDIA/DLSS checkout>
// Run:   put liftoff_dlss.so and libnvidia-ngx-dlss.so.<version> (lib/Linux_x86_64/rel) next to the executable, or in NXRT_VK_DLSS_DIR.
#include "../../runtime/nvn/vk/liftoff_dlss.h"

#include <dlfcn.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <vulkan/vulkan.h>
#include "nvsdk_ngx_vk.h"
#include "nvsdk_ngx_helpers_vk.h"
#include "nvsdk_ngx_helpers_dlssg_vk.h"
#include <cmath>

namespace {

struct View {
    NVSDK_NGX_Handle *handle = nullptr;
    NVSDK_NGX_Parameter *params = nullptr;
    uint32_t in_w = 0, in_h = 0, out_w = 0, out_h = 0;
    int quality = -1, inverted = -1;
};

struct Gen {
    NVSDK_NGX_Handle *handle = nullptr;
    NVSDK_NGX_Parameter *params = nullptr;
    uint32_t w = 0, h = 0, rw = 0, rh = 0, format = 0;
};

struct State {
    void (*log)(const char *) = nullptr;
    PFN_vkGetInstanceProcAddr gipa = nullptr;
    PFN_vkGetDeviceProcAddr gdpa = nullptr;
    PFN_vkCmdPipelineBarrier barrier = nullptr;
    PFN_vkDeviceWaitIdle wait_idle = nullptr;
    VkInstance instance = nullptr; VkDevice device = nullptr;
    bool ngx = false, ready = false;
    char dir[1024] = {};
    wchar_t wdir[1024] = {};
    const wchar_t *paths[1] = {wdir};
    View view[2];
    Gen gen;
    bool fg = false;
    char version[96] = "DLSS (NGX)";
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

void ngx_log(const char *message, NVSDK_NGX_Logging_Level, NVSDK_NGX_Feature) {
    static int verbose = -1;
    if (verbose < 0) { const char *e = getenv("LIFTOFF_DLSS_VERBOSE"); verbose = e && *e == '1'; }
    if (verbose) say("ngx: %s", message);
}

PFN_vkGetInstanceProcAddr load(const char *dir, void (*log)(const char *)) {
    g.log = log;
    if (g.gipa) return g.gipa;
    snprintf(g.dir, sizeof g.dir, "%s", dir ? dir : "");
    mbstowcs(g.wdir, g.dir, sizeof g.wdir / sizeof *g.wdir - 1);
    void *vk = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_GLOBAL);
    if (!vk) { say("libvulkan.so.1 not found"); return nullptr; }
    g.gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(vk, "vkGetInstanceProcAddr"));
    if (!g.gipa) say("no vkGetInstanceProcAddr in the Vulkan loader");
    return g.gipa;
}

// What NGX needs enabled on the instance and the device (the runtime enables them when the GPU has them)
void extensions(const char *const **instance, uint32_t *n_instance, const char *const **device, uint32_t *n_device) {
    static const char *const fallback_i[] = {"VK_KHR_get_physical_device_properties2"};
    static const char *const fallback_d[] = {"VK_NVX_binary_import", "VK_NVX_image_view_handle", "VK_KHR_push_descriptor", "VK_KHR_buffer_device_address"};
    unsigned ni = 0, nd = 0;
    const char **ei = nullptr, **ed = nullptr;
    if (NVSDK_NGX_VULKAN_RequiredExtensions(&ni, &ei, &nd, &ed) == NVSDK_NGX_Result_Success && ni && nd) {
        *instance = ei; *n_instance = ni; *device = ed; *n_device = nd;
        return;
    }
    *instance = fallback_i; *n_instance = 1; *device = fallback_d; *n_device = 4;
}

int device(VkInstance instance, VkPhysicalDevice physical, VkDevice dev, uint32_t, uint32_t) {
    if (!g.gipa) return 0;
    g.instance = instance; g.device = dev;
    g.gdpa = reinterpret_cast<PFN_vkGetDeviceProcAddr>(g.gipa(instance, "vkGetDeviceProcAddr"));
    if (!g.gdpa) return 0;
    g.barrier = reinterpret_cast<PFN_vkCmdPipelineBarrier>(g.gdpa(dev, "vkCmdPipelineBarrier"));
    g.wait_idle = reinterpret_cast<PFN_vkDeviceWaitIdle>(g.gdpa(dev, "vkDeviceWaitIdle"));
    if (!g.barrier || !g.wait_idle) return 0;
    NVSDK_NGX_FeatureCommonInfo info{};
    info.PathListInfo.Path = g.paths;       // where libnvidia-ngx-dlss.so.<version> is
    info.PathListInfo.Length = 1;
    info.LoggingInfo.LoggingCallback = ngx_log;
    info.LoggingInfo.MinimumLoggingLevel = NVSDK_NGX_LOGGING_LEVEL_ON;
    info.LoggingInfo.DisableOtherLoggingSinks = true;
    NVSDK_NGX_Result r = NVSDK_NGX_VULKAN_Init_with_ProjectID("e6976824-7f6d-44c9-9196-11f0912b3a78", NVSDK_NGX_ENGINE_TYPE_CUSTOM, "Liftoff",
                                                              g.wdir, instance, physical, dev, g.gipa, g.gdpa, &info, NVSDK_NGX_Version_API);
    if (r != NVSDK_NGX_Result_Success) { say("NVSDK_NGX_VULKAN_Init failed (0x%x): is libnvidia-ngx-dlss.so.* in %s, and the NVIDIA driver current?", (unsigned)r, g.dir); return 0; }
    g.ngx = true;
    NVSDK_NGX_Parameter *caps = nullptr;
    if (NVSDK_NGX_VULKAN_GetCapabilityParameters(&caps) != NVSDK_NGX_Result_Success || !caps) { say("no NGX capability parameters"); return 0; }
    int available = 0, need_driver = 0;
    NVSDK_NGX_Parameter_GetI(caps, NVSDK_NGX_Parameter_SuperSampling_Available, &available);
    NVSDK_NGX_Parameter_GetI(caps, NVSDK_NGX_Parameter_SuperSampling_NeedsUpdatedDriver, &need_driver);
    if (need_driver) { say("DLSS needs a newer NVIDIA driver"); return 0; }
    if (!available) { say("DLSS Super Resolution is not available on this GPU (NGX reports it off)"); return 0; }
    unsigned major = 0, minor = 0;
    NVSDK_NGX_Parameter_GetUI(caps, NVSDK_NGX_Parameter_SuperSampling_MinDriverVersionMajor, &major);
    NVSDK_NGX_Parameter_GetUI(caps, NVSDK_NGX_Parameter_SuperSampling_MinDriverVersionMinor, &minor);
    snprintf(g.version, sizeof g.version, "DLSS through NGX (driver %u.%u or newer)", major, minor);
    int fg_ok = 0, fg_old = 0;
    NVSDK_NGX_Parameter_GetI(caps, NVSDK_NGX_Parameter_FrameGeneration_Available, &fg_ok);
    NVSDK_NGX_Parameter_GetI(caps, NVSDK_NGX_Parameter_FrameGeneration_NeedsUpdatedDriver, &fg_old);
    g.fg = fg_ok && !fg_old;
    say("DLSS frame generation (DLSS-G): %s", g.fg ? "offered by NGX" : fg_old ? "needs a newer NVIDIA driver" : "not offered (an RTX 40 series or newer, and libnvidia-ngx-dlssg.so.* next to the executable)");
    g.ready = true;
    return 1;
}

NVSDK_NGX_Resource_VK resource(const liftoff_dlss_image &i, bool write) {
    bool depth = i.format == VK_FORMAT_D16_UNORM || i.format == VK_FORMAT_D32_SFLOAT || i.format == VK_FORMAT_D24_UNORM_S8_UINT ||
                 i.format == VK_FORMAT_D32_SFLOAT_S8_UINT || i.format == VK_FORMAT_X8_D24_UNORM_PACK32 || i.format == VK_FORMAT_D16_UNORM_S8_UINT;
    VkImageSubresourceRange range = {depth ? (VkImageAspectFlags)VK_IMAGE_ASPECT_DEPTH_BIT : (VkImageAspectFlags)VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    return NVSDK_NGX_Create_ImageView_Resource_VK(i.view, i.image, range, i.format, i.width, i.height, write);
}

// NGX reads its inputs in SHADER_READ_ONLY and writes the output in GENERAL; the images are put there and back where the runtime had them
void transition(VkCommandBuffer cb, const liftoff_dlss_image &i, VkImageLayout from, VkImageLayout to) {
    if (from == to) return;
    bool depth = i.format == VK_FORMAT_D16_UNORM || i.format == VK_FORMAT_D32_SFLOAT || i.format == VK_FORMAT_D24_UNORM_S8_UINT ||
                 i.format == VK_FORMAT_D32_SFLOAT_S8_UINT || i.format == VK_FORMAT_X8_D24_UNORM_PACK32 || i.format == VK_FORMAT_D16_UNORM_S8_UINT;
    VkImageMemoryBarrier b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT,
                              from, to, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, i.image,
                              {depth ? (VkImageAspectFlags)VK_IMAGE_ASPECT_DEPTH_BIT : (VkImageAspectFlags)VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    g.barrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
}

void drop(View &v) {
    if (v.handle) { g.wait_idle(g.device); NVSDK_NGX_VULKAN_ReleaseFeature(v.handle); v.handle = nullptr; }
    if (v.params) { NVSDK_NGX_VULKAN_DestroyParameters(v.params); v.params = nullptr; }
    v.quality = -1;
}

int pick_quality(uint32_t in_w, uint32_t out_w) {
    float ratio = (float)in_w / (float)out_w;
    if (ratio >= 0.95f) return NVSDK_NGX_PerfQuality_Value_DLAA;
    if (ratio >= 0.62f) return NVSDK_NGX_PerfQuality_Value_MaxQuality;
    if (ratio >= 0.54f) return NVSDK_NGX_PerfQuality_Value_Balanced;
    if (ratio >= 0.42f) return NVSDK_NGX_PerfQuality_Value_MaxPerf;
    return NVSDK_NGX_PerfQuality_Value_UltraPerformance;
}

int upscale(const liftoff_dlss_frame *f) {
    if (!g.ready || !f || f->view > 1) return -1;
    View &v = g.view[f->view];
    int quality = pick_quality(f->render_width, f->output_width);
    if (v.handle && (v.in_w != f->render_width || v.in_h != f->render_height || v.out_w != f->output_width || v.out_h != f->output_height ||
                     v.quality != quality || v.inverted != f->depth_inverted)) drop(v);
    if (!v.handle) {
        if (NVSDK_NGX_VULKAN_GetCapabilityParameters(&v.params) != NVSDK_NGX_Result_Success || !v.params) return -2;
        NVSDK_NGX_DLSS_Create_Params create{};
        create.Feature.InWidth = f->render_width; create.Feature.InHeight = f->render_height;
        create.Feature.InTargetWidth = f->output_width; create.Feature.InTargetHeight = f->output_height;
        create.Feature.InPerfQualityValue = (NVSDK_NGX_PerfQuality_Value)quality;
        create.InFeatureCreateFlags = NVSDK_NGX_DLSS_Feature_Flags_MVLowRes | NVSDK_NGX_DLSS_Feature_Flags_AutoExposure |
                                      (f->depth_inverted ? NVSDK_NGX_DLSS_Feature_Flags_DepthInverted : 0);
        NVSDK_NGX_Result r = NGX_VULKAN_CREATE_DLSS_EXT1(g.device, f->commands, 1, 1, &v.handle, v.params, &create);
        if (r != NVSDK_NGX_Result_Success) { say("DLSS: creating the feature failed (0x%x)", (unsigned)r); drop(v); return (int)r; }
        v.in_w = f->render_width; v.in_h = f->render_height; v.out_w = f->output_width; v.out_h = f->output_height;
        v.quality = quality; v.inverted = f->depth_inverted;
        say("view %u: quality %d (0 max perf, 1 balanced, 2 max quality, 3 ultra performance, 5 DLAA), %ux%u -> %ux%u", f->view, quality,
            f->render_width, f->render_height, f->output_width, f->output_height);
    }
    const VkImageLayout read = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, write = VK_IMAGE_LAYOUT_GENERAL;
    transition(f->commands, f->color, f->color.layout, read);
    transition(f->commands, f->depth, f->depth.layout, read);
    transition(f->commands, f->motion, f->motion.layout, read);
    transition(f->commands, f->output, f->output.layout, write);
    NVSDK_NGX_Resource_VK color = resource(f->color, false), depth = resource(f->depth, false), motion = resource(f->motion, false), output = resource(f->output, true);
    NVSDK_NGX_VK_DLSS_Eval_Params eval{};
    eval.Feature.pInColor = &color; eval.Feature.pInOutput = &output;
    eval.pInDepth = &depth; eval.pInMotionVectors = &motion;
    eval.InJitterOffsetX = f->jitter_x; eval.InJitterOffsetY = f->jitter_y;
    eval.InRenderSubrectDimensions = {f->render_width, f->render_height};
    eval.InReset = f->reset ? 1 : 0;
    eval.InMVScaleX = f->motion_scale_x; eval.InMVScaleY = f->motion_scale_y;
    NVSDK_NGX_Result r = NGX_VULKAN_EVALUATE_DLSS_EXT(f->commands, v.handle, v.params, &eval);
    transition(f->commands, f->color, read, f->color.layout);
    transition(f->commands, f->depth, read, f->depth.layout);
    transition(f->commands, f->motion, read, f->motion.layout);
    transition(f->commands, f->output, write, f->output.layout);
    if (r != NVSDK_NGX_Result_Success) { say("DLSS: the evaluation failed (0x%x)", (unsigned)r); return (int)r; }
    return 0;
}

void drop_gen() {
    if (g.gen.handle) { g.wait_idle(g.device); NVSDK_NGX_VULKAN_ReleaseFeature(g.gen.handle); g.gen.handle = nullptr; }
    if (g.gen.params) { NVSDK_NGX_VULKAN_DestroyParameters(g.gen.params); g.gen.params = nullptr; }
}

int fg_available() { return g.ready && g.fg ? 1 : 0; }

// A perspective projection with reversed depth and an infinite far plane (the game's), and its inverse: DLSS-G wants matrices without the jitter
void projection(float fov, float aspect, float near_plane, float out[4][4], float inverse[4][4]) {
    float f = 1.0f / tanf(fov * 0.5f);
    memset(out, 0, 16 * sizeof(float)); memset(inverse, 0, 16 * sizeof(float));
    out[0][0] = f / aspect; out[1][1] = f; out[2][3] = 1.0f; out[3][2] = near_plane;
    inverse[0][0] = aspect / f; inverse[1][1] = 1.0f / f; inverse[2][3] = 1.0f / near_plane; inverse[3][2] = 1.0f;
}

int fg_evaluate(const liftoff_dlss_fg_eval *f) {
    if (!g.ready || !g.fg || !f || !f->output.view) return -1;
    Gen &n = g.gen;
    if (n.handle && (n.w != f->back_width || n.h != f->back_height || n.rw != f->render_width || n.rh != f->render_height || n.format != (uint32_t)f->backbuffer.format)) drop_gen();
    if (!n.handle) {
        if (NVSDK_NGX_VULKAN_GetCapabilityParameters(&n.params) != NVSDK_NGX_Result_Success || !n.params) return -2;
        NVSDK_NGX_DLSSG_Create_Params create{};
        create.Width = f->back_width; create.Height = f->back_height; create.NativeBackbufferFormat = (unsigned)f->backbuffer.format;
        create.RenderWidth = f->render_width; create.RenderHeight = f->render_height; create.DynamicResolutionScaling = false;
        NVSDK_NGX_Result r = NGX_VK_CREATE_DLSSG(f->commands, 1, 1, &n.handle, n.params, &create);
        if (r != NVSDK_NGX_Result_Success) { say("DLSS-G: creating the feature failed (0x%x)", (unsigned)r); drop_gen(); g.fg = false; return (int)r; }
        n.w = f->back_width; n.h = f->back_height; n.rw = f->render_width; n.rh = f->render_height; n.format = (uint32_t)f->backbuffer.format;
        say("DLSS-G: feature made, %ux%u (render %ux%u)", n.w, n.h, n.rw, n.rh);
    }
    const VkImageLayout read = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, write = VK_IMAGE_LAYOUT_GENERAL;
    const bool hud = f->hudless.image != VK_NULL_HANDLE;
    transition(f->commands, f->backbuffer, f->backbuffer.layout, read);
    transition(f->commands, f->depth, f->depth.layout, read);
    transition(f->commands, f->motion, f->motion.layout, read);
    if (hud) transition(f->commands, f->hudless, f->hudless.layout, read);
    transition(f->commands, f->output, f->output.layout, write);
    NVSDK_NGX_Resource_VK back = resource(f->backbuffer, false), depth = resource(f->depth, false), motion = resource(f->motion, false),
                          hudless = hud ? resource(f->hudless, false) : NVSDK_NGX_Resource_VK{}, output = resource(f->output, true);
    NVSDK_NGX_VK_DLSSG_Eval_Params eval{};
    eval.pBackbuffer = &back; eval.pDepth = &depth; eval.pMVecs = &motion; eval.pHudless = hud ? &hudless : nullptr; eval.pOutputInterpFrame = &output;
    NVSDK_NGX_DLSSG_Opt_Eval_Params opt{};
    float aspect = (float)f->render_width / (float)(f->render_height ? f->render_height : 1);
    projection(f->vertical_fov > 0.01f ? f->vertical_fov : 1.0f, aspect, f->near_plane > 0 ? f->near_plane : 10.0f, opt.cameraViewToClip, opt.clipToCameraView);
    for (int i = 0; i < 4; i++) opt.clipToPrevClip[i][i] = opt.prevClipToClip[i][i] = opt.clipToLensClip[i][i] = 1.0f;   // the camera's own motion is in the motion vectors
    opt.jitterOffset[0] = f->jitter_x; opt.jitterOffset[1] = f->jitter_y;
    opt.mvecScale[0] = 1.0f / (float)f->render_width; opt.mvecScale[1] = 1.0f / (float)f->render_height;
    opt.cameraFwd[2] = 1.0f; opt.cameraUp[1] = 1.0f; opt.cameraRight[0] = 1.0f;
    opt.cameraNear = f->near_plane > 0 ? f->near_plane : 10.0f; opt.cameraFar = f->far_plane > 0 ? f->far_plane : 1e8f;
    opt.cameraFOV = f->vertical_fov > 0.01f ? f->vertical_fov : 1.0f; opt.cameraAspectRatio = aspect;
    opt.depthInverted = true; opt.cameraMotionIncluded = true; opt.reset = f->reset != 0; opt.colorBuffersHDR = false;
    opt.mvecsSubrectSize = {f->render_width, f->render_height}; opt.depthSubrectSize = {f->render_width, f->render_height};
    NVSDK_NGX_Result r = NGX_VK_EVALUATE_DLSSG(f->commands, n.handle, n.params, &eval, &opt);
    transition(f->commands, f->backbuffer, read, f->backbuffer.layout);
    transition(f->commands, f->depth, read, f->depth.layout);
    transition(f->commands, f->motion, read, f->motion.layout);
    if (hud) transition(f->commands, f->hudless, read, f->hudless.layout);
    transition(f->commands, f->output, write, f->output.layout);
    if (r != NVSDK_NGX_Result_Success) { static int said; if (said++ < 4) say("DLSS-G: the evaluation failed (0x%x)", (unsigned)r); return (int)r; }
    return 0;
}

void release(uint32_t v) { if (g.ready && v < 2) drop(g.view[v]); }

void shutdown() {
    if (!g.ready && !g.ngx) return;
    for (View &v : g.view) drop(v);
    drop_gen();
    NVSDK_NGX_VULKAN_Shutdown1(g.device);
    g.ready = g.ngx = false;
}

const char *version() { return g.version; }
int fg_ready() { return 0; }
int fg_prepare(const liftoff_dlss_fg *) { return -1; }
void fg_present_done(uint32_t) {}

const liftoff_dlss_api api = {LIFTOFF_DLSS_ABI, load, device, upscale, release, shutdown, version, fg_ready, fg_prepare, fg_present_done};

} // namespace

extern "C" __attribute__((visibility("default"))) const liftoff_dlss_api *liftoff_dlss_get(void) { return &api; }
extern "C" __attribute__((visibility("default"))) void liftoff_dlss_extensions(const char *const **instance, uint32_t *n_instance,
                                                                               const char *const **device_exts, uint32_t *n_device) {
    extensions(instance, n_instance, device_exts, n_device);
}
extern "C" __attribute__((visibility("default"))) int liftoff_dlss_fg_available(void) { return fg_available(); }
extern "C" __attribute__((visibility("default"))) int liftoff_dlss_fg_evaluate(const liftoff_dlss_fg_eval *frame) { return fg_evaluate(frame); }
