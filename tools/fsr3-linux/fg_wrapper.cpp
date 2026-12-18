// SPDX-License-Identifier: MIT
// Liftoff's frame interpolation library for Linux (libliftoff_fg.so): FidelityFX SDK 1.1.4's FSR 3.1 frame interpolation with its optical flow (MIT, AMD),
// built for Linux with the project's cross compiler (build_fg_linux.py), behind a small C interface so the runtime needs no AMD header.
// AMD ships frame generation for Windows only. The runtime (vk_fgn.c) presents the picture this makes itself, in a second swapchain image.
//
//   lfg_create(...)    once: the FSR 3 context in interpolation-only mode (the optical flow and interpolation passes, their shared textures)
//   lfg_prepare(...)   for each game picture: its depth and motion (the runtime's, one texture for both views side by side)
//   lfg_generate(...)  the picture half way between the previous presentation colour and this one, into `output`
//   lfg_destroy(...)
#include <FidelityFX/host/ffx_fsr3.h>
#include <FidelityFX/host/backends/vk/ffx_vk.h>
#include <cstdlib>
#include <cstring>
#include <new>

struct lfg_image { VkImage image; VkFormat format; uint32_t width, height; };

struct lfg {
    FfxFsr3Context ctx;
    FfxInterface iface[3];
    void* scratch[3];
    VkFormat back_format;
    uint32_t dw, dh;
    bool created;
};

static FfxResource res(const lfg_image& i, bool uav, uint32_t usage, FfxResourceStates state)
{
    VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D; ci.format = i.format; ci.extent = {i.width, i.height, 1}; ci.mipLevels = 1; ci.arrayLayers = 1;
    ci.samples = VK_SAMPLE_COUNT_1_BIT; ci.usage = usage;
    FfxResourceDescription d = ffxGetImageResourceDescriptionVK(i.image, ci, uav ? FFX_RESOURCE_USAGE_UAV : FFX_RESOURCE_USAGE_READ_ONLY);
    return ffxGetResourceVK((void*)i.image, d, L"liftoff", state);
}

extern "C" __attribute__((visibility("default"))) void* lfg_create(VkDevice device, VkPhysicalDevice physical, PFN_vkGetDeviceProcAddr gdpa, uint32_t display_w, uint32_t display_h,
                                                                  uint32_t max_render_w, uint32_t max_render_h, VkFormat back_format)
{
    lfg* l = new (std::nothrow) lfg();
    if (!l) return nullptr;
    memset(l, 0, sizeof *l);
    l->back_format = back_format; l->dw = display_w; l->dh = display_h;
    VkDeviceContext dc = {device, physical, gdpa};
    FfxDevice fd = ffxGetDeviceVK(&dc);
    size_t size = ffxGetScratchMemorySizeVK(physical, 4);
    for (int i = 0; i < 3; i++) {
        l->scratch[i] = calloc(1, size);
        if (!l->scratch[i] || ffxGetInterfaceVK(&l->iface[i], fd, l->scratch[i], size, 4) != FFX_OK) { free(l->scratch[i]); l->scratch[i] = nullptr; goto fail; }
    }
    {
        FfxFsr3ContextDescription d = {};
        d.flags = FFX_FSR3_ENABLE_INTERPOLATION_ONLY | FFX_FSR3_ENABLE_DEPTH_INVERTED | FFX_FSR3_ENABLE_DEPTH_INFINITE;
        d.maxRenderSize = {max_render_w, max_render_h};
        d.maxUpscaleSize = {display_w, display_h};
        d.displaySize = {display_w, display_h};
        d.backendInterfaceSharedResources = l->iface[0];
        d.backendInterfaceUpscaling = l->iface[1];
        d.backendInterfaceFrameInterpolation = l->iface[2];
        d.backBufferFormat = ffxGetSurfaceFormatVK(back_format);
        if (ffxFsr3ContextCreate(&l->ctx, &d) != FFX_OK) goto fail;
        l->created = true;
        FfxFrameGenerationConfig cfg = {};
        cfg.frameGenerationEnabled = true; cfg.allowAsyncWorkloads = false;
        if (ffxFsr3ConfigureFrameGeneration(&l->ctx, &cfg) != FFX_OK) goto fail;
    }
    return l;
fail:
    if (l->created) ffxFsr3ContextDestroy(&l->ctx);
    for (int i = 0; i < 3; i++) free(l->scratch[i]);
    delete l;
    return nullptr;
}

// depth: R32_SFLOAT, motion: R16G16_SFLOAT, both in SHADER_READ_ONLY_OPTIMAL (and left there); render_*: the part of them that holds the picture
extern "C" __attribute__((visibility("default"))) int lfg_prepare(void* h, VkCommandBuffer cb, const lfg_image* depth, const lfg_image* motion, uint32_t render_w, uint32_t render_h,
                                                                 float jitter_x, float jitter_y, float fov, float near_plane, float far_plane, float frame_ms, uint64_t frame)
{
    lfg* l = (lfg*)h;
    if (!l) return -1;
    FfxFsr3DispatchFrameGenerationPrepareDescription p = {};
    p.commandList = ffxGetCommandListVK(cb);
    p.depth = res(*depth, false, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT, FFX_RESOURCE_STATE_COMPUTE_READ);
    p.motionVectors = res(*motion, false, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT, FFX_RESOURCE_STATE_COMPUTE_READ);
    p.jitterOffset = {jitter_x, jitter_y};
    p.motionVectorScale = {1.0f, 1.0f};
    p.renderSize = {render_w, render_h};
    p.frameTimeDelta = frame_ms;
    p.cameraNear = near_plane; p.cameraFar = far_plane; p.cameraFovAngleVertical = fov; p.viewSpaceToMetersFactor = 0.01f;
    p.frameID = frame;
    return (int)ffxFsr3ContextDispatchFrameGenerationPrepare(&l->ctx, &p);
}

// present: the current picture as shown (the runtime's copy, SHADER_READ_ONLY_OPTIMAL, sampled); output: storage image, GENERAL (left in it)
extern "C" __attribute__((visibility("default"))) int lfg_generate(void* h, VkCommandBuffer cb, const lfg_image* present, const lfg_image* output, int reset, uint64_t frame)
{
    lfg* l = (lfg*)h;
    if (!l) return -1;
    FfxFrameGenerationDispatchDescription g = {};
    g.commandList = ffxGetCommandListVK(cb);
    g.presentColor = res(*present, false, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, FFX_RESOURCE_STATE_COMPUTE_READ);
    g.outputs[0] = res(*output, true, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, FFX_RESOURCE_STATE_UNORDERED_ACCESS);
    g.numInterpolatedFrames = 1;
    g.reset = reset != 0;
    g.backBufferTransferFunction = FFX_BACKBUFFER_TRANSFER_FUNCTION_SRGB;
    g.minMaxLuminance[0] = 0.0f; g.minMaxLuminance[1] = 1.0f;
    g.interpolationRect = {0, 0, (int32_t)present->width, (int32_t)present->height};
    g.frameID = frame;
    return (int)ffxFsr3DispatchFrameGeneration(&g);
}

extern "C" __attribute__((visibility("default"))) void lfg_destroy(void* h)
{
    lfg* l = (lfg*)h;
    if (!l) return;
    if (l->created) ffxFsr3ContextDestroy(&l->ctx);
    for (int i = 0; i < 3; i++) free(l->scratch[i]);
    delete l;
}

// The backend points its swap chain hook here: the runtime presents for itself
FfxErrorCode ffxSetFrameGenerationConfigToSwapchainVK(FfxFrameGenerationConfig const*)
{
    return FFX_OK;
}

// The Vulkan functions the backend calls by name, taken from the system's libvulkan.so.1 on first use (the game has it loaded already;
// the cross sysroot has no libvulkan to link against).
#include <dlfcn.h>
static void* vk_fn(const char* name)
{
    static void* lib = nullptr;
    if (!lib) lib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_NOLOAD);
    if (!lib) lib = dlopen("libvulkan.so.1", RTLD_NOW);
    return lib ? dlsym(lib, name) : nullptr;
}
#define VK_FORWARD(ret, name, params, args) \
    extern "C" ret name params { static auto fn_ = (ret(*) params)vk_fn(#name); return fn_ args; }
VK_FORWARD(PFN_vkVoidFunction, vkGetDeviceProcAddr, (VkDevice d, const char* n), (d, n))
VK_FORWARD(VkResult, vkCreateBuffer, (VkDevice d, const VkBufferCreateInfo* c, const VkAllocationCallbacks* a, VkBuffer* b), (d, c, a, b))
VK_FORWARD(VkResult, vkEnumerateDeviceExtensionProperties, (VkPhysicalDevice p, const char* l, uint32_t* n, VkExtensionProperties* e), (p, l, n, e))
VK_FORWARD(void, vkGetPhysicalDeviceFeatures, (VkPhysicalDevice p, VkPhysicalDeviceFeatures* f), (p, f))
VK_FORWARD(void, vkGetPhysicalDeviceFeatures2, (VkPhysicalDevice p, VkPhysicalDeviceFeatures2* f), (p, f))
VK_FORWARD(void, vkGetPhysicalDeviceMemoryProperties, (VkPhysicalDevice p, VkPhysicalDeviceMemoryProperties* m), (p, m))
VK_FORWARD(void, vkGetPhysicalDeviceProperties, (VkPhysicalDevice p, VkPhysicalDeviceProperties* q), (p, q))
VK_FORWARD(void, vkGetPhysicalDeviceProperties2, (VkPhysicalDevice p, VkPhysicalDeviceProperties2* q), (p, q))
