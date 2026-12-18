// AMD FSR frame generation (NXRT_VK_FG=fsr, Windows): the present path goes through AMD's frame generation swapchain, which shows an
// interpolated picture between two rendered ones. Needs amd_fidelityfx_loader_vk.dll and its frame generation provider (NXRT_VK_FSR_DIR, else
// next to the executable) and a graphics queue family with four queues: the game's, an asynchronous compute queue, a present queue and an
// image acquire queue (vk_dev.c asks for them). Everything is off unless NXRT_VK_FG=fsr and every failure falls back to the plain swapchain.
//
// Per presented picture the present thread records FG's "prepare" (depth and motion of the picture, one texture for both views side by side,
// filled by the replay's upscale step, vk_upscale.inc) and tells the swapchain whether this picture can be interpolated from. The generated
// pictures are made and paced by AMD's swapchain.
#include "vk_internal.h"
#include "vk_fsrfg.h"
#include "vk_fgn.h"
#include "liftoff_dlss.h"
#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
#include "third_party/ffx_api/ffx_api.h"
#include "third_party/ffx_api/ffx_framegeneration.h"
#include "third_party/ffx_api/vk/ffx_api_vk.h"
typedef struct VkQueueInfoFFXAPI VkQueueInfoFFXAPI;   // AMD's header names it the C++ way
#include "third_party/ffx_api/vk/ffx_api_framegeneration_vk.h"

enum { SLOTS = 8 };
typedef struct {
    VkImage depth, motion; VkImageView dview, mview; vk_alloc dmem, mmem;
    VkImage hudless; VkImageView hview; vk_alloc hmem; VkFormat hfmt; int has_hudless;   // the picture without the HUD (the game's target after the views, before the HUD pass)
    uint32_t w, h;                 // the part of the textures this picture filled
    float jitter[2], fov; int reset;
    int parts;                     // views copied in so far (bit per view)
    uint32_t x_next;               // where the next view goes
} slot_t;

static struct {
    int wanted;                    // -1 not read
    int state;                     // 0 not tried, 1 ready, -1 unusable
    HMODULE dll; PfnFfxCreateContext create; PfnFfxDestroyContext destroy; PfnFfxConfigure configure; PfnFfxQuery query; PfnFfxDispatch dispatch;
    ffxContext swapctx, fgctx;
    int swap_live;                 // the swapchain context exists: swapchains are FG's
    PFN_vkCreateSwapchainFFXAPI p_create; PFN_vkDestroySwapchainFFXAPI p_destroy;
    PFN_getLastPresentCountFFXAPI p_count;
    PFN_vkGetSwapchainImagesKHR p_images; PFN_vkAcquireNextImageKHR p_acquire; PFN_vkQueuePresentKHR p_present;
    VkSwapchainKHR sc; uint32_t dw, dh, fmt_ffx; int enabled;
    uint64_t frame_id;
    slot_t slot[SLOTS]; int cur, next; int cur_open;   // the picture being built; the ring
    uint32_t max_w, max_h;         // the largest render size the slots and the context were made for
    int dlssg_live; uint32_t nimg;   // DLSS-G (NXRT_VK_FG=dlss, vk_dlss.c): the module made its plugins ready; swapchain images
    SRWLOCK lk;                    // the slots: the replay thread builds them, the present thread uses them and frees them on a resize
    uint64_t t_last; uint64_t presents, generated_on;
    VkFormat hudless_vk; uint32_t hudless_ffx; int hudless_ctx;   // the format of the hudless copies the replay made, and the one the FG context was made for (0 none)
    int hudless_on;                // NXRT_VK_FG_HUDLESS=0 turns it off
    int only_generated;            // NXRT_VK_FG_ONLY_GENERATED=1 (a check of the interpolated pictures): the real ones are not shown
} F = {.wanted = -1, .lk = SRWLOCK_INIT};

static void fg_needs_upscaler_hint(void) {
    const char *u = getenv("NXRT_VK_UPSCALE");
    if (!(u && (!strcmp(u, "fsr") || !strcmp(u, "dlss")))) VKRED("frame generation: it needs NXRT_VK_UPSCALE=fsr or dlss (the upscaler's step makes the depth and motion it reads): without it no picture is interpolated");
}

int vkfg_wanted(void) {
    if (F.wanted < 0) { const char *e = getenv("NXRT_VK_FG"); F.wanted = e && (!strcmp(e, "fsr") || !strcmp(e, "1")); if (F.wanted) { VKLOG("frame generation: FSR (NXRT_VK_FG)"); fg_needs_upscaler_hint(); } }
    return F.wanted;
}
int vk_dlss_fg_ready(void);
int vk_dlss_fg_prepare(const liftoff_dlss_fg *f);
void vk_dlss_fg_done(uint32_t frame);
static int fg_on(void) { return F.swap_live || F.dlssg_live; }
int vkfg_active(void) { return fg_on() || vkn_on(); }
// Waiting for the GPU while frame generation runs: its swapchain submits on queues of its own from its own threads, and vkDeviceWaitIdle needs every queue
// to be externally synchronized (a race with them showed as an intermittent device lost when the views changed size): only the game's queue is waited for then
void vkfg_wait_gpu(void) {
    if (!fg_on()) { vkDeviceWaitIdle(g_vk.dev); return; }
    AcquireSRWLockExclusive(&g_vk.qlock); vkQueueWaitIdle(g_vk.q); ReleaseSRWLockExclusive(&g_vk.qlock);
}
int vkfg_swapchain_active(void) { return F.swap_live; }

static void fg_message(uint32_t type, const wchar_t *message) {
    char text[512]; size_t i = 0;
    for (; message && message[i] && i < sizeof text - 1; i++) text[i] = message[i] < 128 ? (char)message[i] : '?';
    text[i] = 0;
    VKLOG("frame generation: AMD %s: %s", type == FFX_API_MESSAGE_TYPE_ERROR ? "error" : "warning", text);
}

static int fg_load(void) {
    if (F.state) return F.state > 0;
    F.state = -1;
    wchar_t path[1024]; const char *dir = getenv("NXRT_VK_FSR_DIR");
    if (dir && *dir) { MultiByteToWideChar(CP_UTF8, 0, dir, -1, path, 960); wcscat(path, L"\\amd_fidelityfx_loader_vk.dll"); }
    else { DWORD n = GetModuleFileNameW(NULL, path, 960); while (n && path[n - 1] != L'\\') n--; path[n] = 0; wcscat(path, L"amd_fidelityfx_loader_vk.dll"); }
    F.dll = LoadLibraryExW(path, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!F.dll) { VKRED("frame generation: amd_fidelityfx_loader_vk.dll was not found (NXRT_VK_FSR_DIR or next to the executable)"); return 0; }
    F.create = (PfnFfxCreateContext)(void *)GetProcAddress(F.dll, "ffxCreateContext");
    F.destroy = (PfnFfxDestroyContext)(void *)GetProcAddress(F.dll, "ffxDestroyContext");
    F.configure = (PfnFfxConfigure)(void *)GetProcAddress(F.dll, "ffxConfigure");
    F.query = (PfnFfxQuery)(void *)GetProcAddress(F.dll, "ffxQuery");
    F.dispatch = (PfnFfxDispatch)(void *)GetProcAddress(F.dll, "ffxDispatch");
    if (!F.create || !F.destroy || !F.configure || !F.query || !F.dispatch) { VKRED("frame generation: the AMD loader lacks its entry points"); return 0; }
    F.state = 1;
    return 1;
}

// vk_dev.c: how many queues of the family to ask for
uint32_t vkfg_queues_wanted(uint32_t available) { return vkfg_wanted() && available >= 4 ? 4 : 1; }

static uint32_t ffx_format(VkFormat f) {
    switch (f) {
    case VK_FORMAT_B8G8R8A8_UNORM: return FFX_API_SURFACE_FORMAT_B8G8R8A8_UNORM;
    case VK_FORMAT_B8G8R8A8_SRGB: return FFX_API_SURFACE_FORMAT_B8G8R8A8_SRGB;
    case VK_FORMAT_R8G8B8A8_UNORM: return FFX_API_SURFACE_FORMAT_R8G8B8A8_UNORM;
    case VK_FORMAT_A2B10G10R10_UNORM_PACK32: return FFX_API_SURFACE_FORMAT_R10G10B10A2_UNORM;
    default: return FFX_API_SURFACE_FORMAT_UNKNOWN;
    }
}

static struct FfxApiResource fg_res(VkImage img, VkFormat f, uint32_t w, uint32_t h, uint32_t state) {
    struct FfxApiResource r = {0};
    r.resource = (void *)img;
    r.description.type = FFX_API_RESOURCE_TYPE_TEXTURE2D;
    r.description.format = f == VK_FORMAT_R32_SFLOAT ? FFX_API_SURFACE_FORMAT_R32_FLOAT : f == VK_FORMAT_R16G16_SFLOAT ? FFX_API_SURFACE_FORMAT_R16G16_FLOAT
                         : f == VK_FORMAT_B8G8R8A8_UNORM ? FFX_API_SURFACE_FORMAT_B8G8R8A8_UNORM : FFX_API_SURFACE_FORMAT_R8G8B8A8_UNORM;
    r.description.width = w; r.description.height = h; r.description.depth = 1; r.description.mipCount = 1; r.description.usage = FFX_API_RESOURCE_USAGE_READ_ONLY;
    r.state = state;
    return r;
}

// AMD calls this on its own thread for each picture it generates: the interpolation work is one more dispatch on the context
static ffxReturnCode_t fg_dispatch_cb(ffxDispatchDescFrameGeneration *params, void *user) { return F.dispatch((ffxContext *)user, &params->header); }

static void fg_destroy_all(void);

// The frame generation context, made for the hudless copies' format when there is one (hudless_ffx: an FfxApiSurfaceFormat, 0 = without hudless)
static int fg_context(uint32_t hudless_ffx) {
    if (F.fgctx) { F.destroy(&F.fgctx, NULL); F.fgctx = NULL; }
    struct ffxCreateBackendVKDesc backend = {{FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_VK, NULL}, {g_vk.dev, g_vk.pd, vkGetDeviceProcAddr}};
    struct ffxCreateContextDescFrameGenerationHudless hl = {{FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION_HUDLESS, NULL}, hudless_ffx};
    if (hudless_ffx) backend.header.pNext = &hl.header;
    struct ffxCreateContextDescFrameGeneration cd = {{FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION, &backend.header}};
    cd.flags = FFX_FRAMEGENERATION_ENABLE_DEPTH_INVERTED | FFX_FRAMEGENERATION_ENABLE_DEPTH_INFINITE;
    cd.displaySize = (struct FfxApiDimensions2D){F.dw, F.dh};
    cd.maxRenderSize = (struct FfxApiDimensions2D){F.max_w, F.max_h};
    cd.backBufferFormat = F.fmt_ffx;
    ffxReturnCode_t fr = F.create(&F.fgctx, &cd.header, NULL);
    if (fr != FFX_API_RETURN_OK) { VKRED("frame generation: no frame generation context (%d): the plain swapchain is used", (int)fr); F.fgctx = NULL; return 0; }
    struct ffxConfigureDescFrameGeneration cfg = {{FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION, NULL}};
    cfg.swapChain = (void *)F.sc; cfg.frameGenerationCallback = fg_dispatch_cb; cfg.frameGenerationCallbackUserContext = &F.fgctx;
    cfg.frameGenerationEnabled = false; cfg.allowAsyncWorkloads = false; cfg.frameID = F.frame_id;
    fr = F.configure(&F.fgctx, &cfg.header);
    if (fr != FFX_API_RETURN_OK) { VKRED("frame generation: configure failed (%d)", (int)fr); F.destroy(&F.fgctx, NULL); F.fgctx = NULL; return 0; }
    F.hudless_ctx = (int)hudless_ffx;
    return 1;
}


// The swapchain, made through AMD's frame generation swapchain: the first time a context is made, after that it is recreated in place.
// 0 on success (the handle is AMD's swapchain), else the plain vkCreateSwapchainKHR is the caller's way
VkResult vkfg_create_swapchain(const VkSwapchainCreateInfoKHR *ci, VkSwapchainKHR *out, uint32_t render_w, uint32_t render_h) {
    if (!vkfg_wanted() || g_vk.fg_queues < 4 || !fg_load()) return VK_ERROR_INITIALIZATION_FAILED;
    VkResult r;
    if (F.swap_live && (ci->imageExtent.width != F.dw || ci->imageExtent.height != F.dh)) vkfg_destroy_swapchain();   // another size: AMD's contexts are made for one, so everything is made again
    if (F.swap_live) {
        VkSwapchainKHR sc = F.sc;
        r = F.p_create(g_vk.dev, ci, NULL, &sc, &F.swapctx);
        if (r == VK_SUCCESS) { *out = sc; F.sc = sc; F.dw = ci->imageExtent.width; F.dh = ci->imageExtent.height; VKLOG("frame generation: swapchain recreated at %ux%u", F.dw, F.dh); }
        else VKRED("frame generation: the swapchain could not be recreated (%d)", (int)r);
        return r;
    }
    VkSwapchainKHR sc = VK_NULL_HANDLE;
    struct ffxCreateContextDescFrameGenerationSwapChainVK d = {{FFX_API_CREATE_CONTEXT_DESC_TYPE_FGSWAPCHAIN_VK, NULL}};
    d.physicalDevice = g_vk.pd; d.device = g_vk.dev; d.swapchain = &sc; d.allocator = NULL; d.createInfo = *ci;
    d.gameQueue = (struct VkQueueInfoFFXAPI){g_vk.q, g_vk.qfam, NULL};
    d.asyncComputeQueue = (struct VkQueueInfoFFXAPI){g_vk.fgq[0], g_vk.qfam, NULL};
    d.presentQueue = (struct VkQueueInfoFFXAPI){g_vk.fgq[1], g_vk.qfam, NULL};
    d.imageAcquireQueue = (struct VkQueueInfoFFXAPI){g_vk.fgq[2], g_vk.qfam, NULL};
    ffxReturnCode_t fr = F.create(&F.swapctx, &d.header, NULL);
    if (fr != FFX_API_RETURN_OK) { VKRED("frame generation: no swapchain context (%d): the plain swapchain is used", (int)fr); F.state = -1; return VK_ERROR_INITIALIZATION_FAILED; }
    struct ffxQueryDescSwapchainReplacementFunctionsVK q = {{FFX_API_QUERY_DESC_TYPE_FGSWAPCHAIN_FUNCTIONS_VK, NULL}};
    fr = F.query(&F.swapctx, &q.header);
    if (fr != FFX_API_RETURN_OK || !q.pOutQueuePresentKHR || !q.pOutAcquireNextImageKHR || !q.pOutGetSwapchainImagesKHR) {
        VKRED("frame generation: the swapchain replacement functions are missing (%d)", (int)fr);
        F.destroy(&F.swapctx, NULL); F.swapctx = NULL; F.state = -1; return VK_ERROR_INITIALIZATION_FAILED;
    }
    F.p_create = q.pOutCreateSwapchainFFXAPI; F.p_destroy = q.pOutDestroySwapchainFFXAPI; F.p_images = q.pOutGetSwapchainImagesKHR;
    F.p_acquire = q.pOutAcquireNextImageKHR; F.p_present = q.pOutQueuePresentKHR; F.p_count = q.pOutGetLastPresentCountFFXAPI;
    F.sc = sc; F.dw = ci->imageExtent.width; F.dh = ci->imageExtent.height; F.fmt_ffx = ffx_format(ci->imageFormat);
    F.swap_live = 1;
    { const char *e = getenv("NXRT_VK_FG_ONLY_GENERATED"); F.only_generated = e && *e == '1'; if (F.only_generated) VKLOG("frame generation: only the interpolated pictures are shown"); }
    F.max_w = render_w ? render_w : F.dw; F.max_h = render_h ? render_h : F.dh;
    { const char *e = getenv("NXRT_VK_FG_HUDLESS"); F.hudless_on = !(e && *e == '0'); }
    // the hudless copies are raw copies of the game's target, which is an RGBA8 texture: the context is made for that format once (re-making it under a live swapchain is not safe)
    F.hudless_ffx = F.hudless_on ? FFX_API_SURFACE_FORMAT_R8G8B8A8_UNORM : 0;
    if (!fg_context(F.hudless_ffx)) { fg_destroy_all(); F.state = -1; return VK_ERROR_INITIALIZATION_FAILED; }
    VKLOG("frame generation: FSR frame generation swapchain %ux%u, render size up to %ux%u", F.dw, F.dh, F.max_w, F.max_h);
    *out = sc;
    return VK_SUCCESS;
}

VkResult vkfg_get_images(VkSwapchainKHR sc, uint32_t *n, VkImage *images) { return F.p_images(g_vk.dev, sc, n, images); }
VkResult vkfg_acquire(VkSwapchainKHR sc, uint64_t timeout, VkSemaphore sem, VkFence fence, uint32_t *idx) { return F.p_acquire(g_vk.dev, sc, timeout, sem, fence, idx); }
VkResult vkfg_present(VkQueue q, const VkPresentInfoKHR *pi) { return F.p_present(q, pi); }

static void slot_free(slot_t *s) {
    if (s->dview) vkDestroyImageView(g_vk.dev, s->dview, NULL);
    if (s->mview) vkDestroyImageView(g_vk.dev, s->mview, NULL);
    if (s->depth) vkDestroyImage(g_vk.dev, s->depth, NULL);
    if (s->motion) vkDestroyImage(g_vk.dev, s->motion, NULL);
    if (s->hview) vkDestroyImageView(g_vk.dev, s->hview, NULL);
    if (s->hudless) vkDestroyImage(g_vk.dev, s->hudless, NULL);
    vk_free_mem(&s->dmem); vk_free_mem(&s->mmem); vk_free_mem(&s->hmem);
    memset(s, 0, sizeof *s);
}

static void fg_destroy_all(void) {
    if (F.fgctx) {
        struct ffxConfigureDescFrameGeneration cfg = {{FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION, NULL}};
        cfg.swapChain = (void *)F.sc; cfg.frameGenerationEnabled = false; cfg.frameID = F.frame_id;
        F.configure(&F.fgctx, &cfg.header);
    }
    if (F.swapctx) {
        struct ffxDispatchDescFrameGenerationSwapChainWaitForPresentsVK w = {{FFX_API_DISPATCH_DESC_TYPE_FGSWAPCHAIN_WAIT_FOR_PRESENTS_VK, NULL}};
        F.dispatch(&F.swapctx, &w.header);
    }
    if (F.fgctx) { F.destroy(&F.fgctx, NULL); F.fgctx = NULL; }
    if (F.swapctx) { F.destroy(&F.swapctx, NULL); F.swapctx = NULL; if (F.p_destroy && F.sc) F.p_destroy(g_vk.dev, F.sc, NULL, NULL); }
    F.sc = VK_NULL_HANDLE; F.swap_live = 0;
}

void vkfg_destroy_swapchain(void) {
    if (!F.swap_live) return;
    AcquireSRWLockExclusive(&F.lk);
    F.swap_live = 0;   // the replay stops building pictures
    fg_destroy_all();
    vkDeviceWaitIdle(g_vk.dev);
    for (int i = 0; i < SLOTS; i++) slot_free(&F.slot[i]);
    F.cur = F.next = 0; F.cur_open = 0; F.hudless_ctx = 0; F.t_last = 0;
    ReleaseSRWLockExclusive(&F.lk);
}

void vkfg_display_size(uint32_t *w, uint32_t *h) { *w = F.dw; *h = F.dh; }

// ---------- the depth and motion of the picture being built (replay thread, vk_upscale.inc) ----------
static int slot_make(slot_t *s, uint32_t w, uint32_t h) {
    const VkImageUsageFlags use = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    for (int k = 0; k < 2; k++) {
        VkFormat f = k ? VK_FORMAT_R16G16_SFLOAT : VK_FORMAT_R32_SFLOAT;
        VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_2D, f, {w, h, 1}, 1, 1, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                                use, VK_SHARING_MODE_EXCLUSIVE, 0, NULL, VK_IMAGE_LAYOUT_UNDEFINED};
        VkImage *img = k ? &s->motion : &s->depth; vk_alloc *mem = k ? &s->mmem : &s->dmem;
        if (vkCreateImage(g_vk.dev, &ci, NULL, img) != VK_SUCCESS) return 0;
        VkMemoryRequirements mr; vkGetImageMemoryRequirements(g_vk.dev, *img, &mr);
        if (vk_alloc_mem(&mr, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0, mem)) return 0;
        vkBindImageMemory(g_vk.dev, *img, mem->mem, mem->off);
    }
    for (int k = 0; k < 2; k++) {   // views for DLSS-G's tags
        VkImageViewCreateInfo vci = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, k ? s->motion : s->depth, VK_IMAGE_VIEW_TYPE_2D, k ? VK_FORMAT_R16G16_SFLOAT : VK_FORMAT_R32_SFLOAT, {0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        if (vkCreateImageView(g_vk.dev, &vci, NULL, k ? &s->mview : &s->dview) != VK_SUCCESS) return 0;
    }
    VkCommandBuffer cb = vk_once_begin();
    vk_image_barrier(cb, s->depth, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
    vk_image_barrier(cb, s->motion, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
    if (vk_once_end(cb)) return 0;
    s->w = w; s->h = h;
    return 1;
}

// A view's depth and motion (what upscale_prep.comp wrote, at the image's origin) into the picture's textures, next to the views before it
static void frame_part_locked(VkCommandBuffer cb, int view, VkImage depth, VkImage motion, uint32_t w, uint32_t h, const float jitter[2], float fov, int reset) {
    if (!fg_on()) return;
    slot_t *s = &F.slot[F.cur];
    if (!F.cur_open) {   // a new picture
        F.cur = F.next; F.next = (F.next + 1) % SLOTS; s = &F.slot[F.cur];
        if (!s->depth && !slot_make(s, F.max_w, F.max_h)) { static int said; if (!said++) VKRED("frame generation: its depth and motion textures could not be made"); slot_free(s); return; }
        s->parts = 0; s->x_next = 0; s->w = 0; s->h = 0; s->reset = 0; s->has_hudless = 0; F.cur_open = 1;
    }
    if (s->parts & (1 << view) || s->x_next + w > F.max_w || h > F.max_h) return;
    VkImage src[2] = {depth, motion}, dst[2] = {s->depth, s->motion};
    for (int k = 0; k < 2; k++) {
        vk_image_barrier(cb, dst[k], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                         VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        vk_image_barrier(cb, src[k], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
        VkImageCopy cp = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {(int32_t)s->x_next, 0, 0}, {w, h, 1}};
        vkCmdCopyImage(cb, src[k], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst[k], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cp);
        vk_image_barrier(cb, dst[k], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                         VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
        vk_image_barrier(cb, src[k], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                         VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
    }
    s->parts |= 1 << view; s->x_next += w; s->w = s->x_next; if (h > s->h) s->h = h;
    s->jitter[0] = jitter[0]; s->jitter[1] = jitter[1]; s->fov = fov; s->reset |= reset;
}

// The game's target as it is after the views and before the HUD pass: a raw copy for the interpolation to tell the HUD from the picture. Only when the
// target is the size of the window (the present pass then shows it as it is). Copied into the picture in the making
static void frame_hudless_locked(VkCommandBuffer cb, VkImage src, VkImageLayout src_layout, uint32_t w, uint32_t h, VkFormat fmt) {
    if (!fg_on() || !F.hudless_on || !F.cur_open || w != F.dw || h != F.dh) return;
    static int said; if (!said++) VKLOG("frame generation: the game's target is format %d (hudless copies %s)", (int)fmt, fmt == VK_FORMAT_R8G8B8A8_UNORM || fmt == VK_FORMAT_R8G8B8A8_SRGB ? "on" : "off: not RGBA8");
    VkFormat twin = VK_FORMAT_R8G8B8A8_UNORM;
    if (fmt != VK_FORMAT_R8G8B8A8_UNORM && fmt != VK_FORMAT_R8G8B8A8_SRGB) return;
    slot_t *s = &F.slot[F.cur];
    if (s->hudless && s->hfmt != twin) { vkfg_wait_gpu(); if (s->hview) vkDestroyImageView(g_vk.dev, s->hview, NULL); s->hview = VK_NULL_HANDLE; vkDestroyImage(g_vk.dev, s->hudless, NULL); vk_free_mem(&s->hmem); s->hudless = VK_NULL_HANDLE; }
    if (!s->hudless) {
        VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_2D, twin, {w, h, 1}, 1, 1, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE, 0, NULL, VK_IMAGE_LAYOUT_UNDEFINED};
        if (vkCreateImage(g_vk.dev, &ci, NULL, &s->hudless) != VK_SUCCESS) { s->hudless = VK_NULL_HANDLE; return; }
        VkMemoryRequirements mr; vkGetImageMemoryRequirements(g_vk.dev, s->hudless, &mr);
        if (vk_alloc_mem(&mr, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0, &s->hmem)) { vkDestroyImage(g_vk.dev, s->hudless, NULL); s->hudless = VK_NULL_HANDLE; return; }
        vkBindImageMemory(g_vk.dev, s->hudless, s->hmem.mem, s->hmem.off);
        VkCommandBuffer once = vk_once_begin();
        vk_image_barrier(once, s->hudless, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
        if (vk_once_end(once)) { vkDestroyImage(g_vk.dev, s->hudless, NULL); vk_free_mem(&s->hmem); s->hudless = VK_NULL_HANDLE; return; }
        s->hfmt = twin;
        VkImageViewCreateInfo hv = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, s->hudless, VK_IMAGE_VIEW_TYPE_2D, twin, {0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        if (vkCreateImageView(g_vk.dev, &hv, NULL, &s->hview) != VK_SUCCESS) s->hview = VK_NULL_HANDLE;
    }
    vk_image_barrier(cb, s->hudless, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkImageCopy cp = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {w, h, 1}};
    vkCmdCopyImage(cb, src, src_layout, s->hudless, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cp);
    vk_image_barrier(cb, s->hudless, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                     VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
    s->has_hudless = 1;
    F.hudless_vk = twin;
}

void vkfg_frame_part(VkCommandBuffer cb, int view, VkImage depth, VkImage motion, uint32_t w, uint32_t h, const float jitter[2], float fov, int reset) {
    if (vkn_on()) { vkn_frame_part(cb, view, depth, motion, w, h, jitter, fov, reset); return; }
    AcquireSRWLockExclusive(&F.lk); frame_part_locked(cb, view, depth, motion, w, h, jitter, fov, reset); ReleaseSRWLockExclusive(&F.lk);
}

void vkfg_frame_hudless(VkCommandBuffer cb, VkImage src, VkImageLayout src_layout, uint32_t w, uint32_t h, VkFormat fmt) {
    if (vkn_on()) { vkn_frame_hudless(cb, src, src_layout, w, h, fmt); return; }
    AcquireSRWLockExclusive(&F.lk); frame_hudless_locked(cb, src, src_layout, w, h, fmt); ReleaseSRWLockExclusive(&F.lk);
}

// The game queued a picture for presentation: the textures built since the last one belong to it (-1: none, no generation for it)
int vkfg_frame_take(void) {
    if (vkn_on()) return vkn_frame_take();
    int r = -1;
    AcquireSRWLockExclusive(&F.lk);
    if (fg_on() && F.cur_open) { F.cur_open = 0; r = F.slot[F.cur].parts ? F.cur : -1; }
    ReleaseSRWLockExclusive(&F.lk);
    return r;
}

// The present thread, just before it presents a picture: the prepare dispatch for it (in cb, which runs before the present) and the
// swapchain's configuration. region: where on the back buffer the game's picture is (the rest is bars)
static liftoff_dlss_image dl_image(VkImage img, VkImageView view, vk_alloc *mem, VkFormat f, uint32_t w, uint32_t h) {
    liftoff_dlss_image i = {img, view, mem ? mem->mem : VK_NULL_HANDLE, f, w, h, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
    return i;
}

// DLSS-G: the same inputs as AMD's frame generation, handed to the module (NVIDIA's layer then makes the interpolated pictures at the present)
static void present_prepare_dlssg(VkCommandBuffer cb, int slot) {
    F.frame_id++; F.presents++;
    slot_t *s = slot >= 0 && slot < SLOTS ? &F.slot[slot] : NULL;
    int use = s && s->parts && s->w && s->h && s->dview && s->mview;
    liftoff_dlss_fg f = {0};
    f.frame = (uint32_t)F.frame_id; f.commands = cb; f.back_width = F.dw; f.back_height = F.dh; f.back_images = F.nimg;
    f.enable = use; f.only_interpolated = F.only_generated;
    if (use) {
        f.depth = dl_image(s->depth, s->dview, &s->dmem, VK_FORMAT_R32_SFLOAT, F.max_w, F.max_h);
        f.motion = dl_image(s->motion, s->mview, &s->mmem, VK_FORMAT_R16G16_SFLOAT, F.max_w, F.max_h);
        if (F.hudless_on && s->has_hudless && s->hudless && s->hview) f.hudless = dl_image(s->hudless, s->hview, &s->hmem, s->hfmt, F.dw, F.dh);
        f.render_width = s->w; f.render_height = s->h; f.jitter_x = -s->jitter[0]; f.jitter_y = -s->jitter[1];
        f.near_plane = 10.0f; f.far_plane = 1e8f; f.vertical_fov = s->fov; f.reset = s->reset != 0;
    }
    int r = vk_dlss_fg_prepare(&f);
    if (r) { static int said; if (said++ < 4) VKRED("frame generation (DLSS-G): prepare failed (%d)", r); }
    if (use && !r) F.generated_on++;
    if (!(F.presents % 300)) VKLOG("frame generation (DLSS-G): game pictures %llu, interpolating from %llu", (unsigned long long)F.presents, (unsigned long long)F.generated_on);
}

static void present_prepare_locked(VkCommandBuffer cb, int slot, int32_t rx, int32_t ry, uint32_t rw, uint32_t rh) {
    if (F.dlssg_live) { present_prepare_dlssg(cb, slot); return; }
    if (!F.swap_live || !F.fgctx) return;
    uint64_t now = now_ns();
    F.frame_id++; F.presents++;
    int use = slot >= 0 && slot < SLOTS && F.slot[slot].parts && F.slot[slot].w && F.slot[slot].h;
    float dt = F.t_last ? (float)((now - F.t_last) / 1e6) : 16.7f; F.t_last = now;
    if (dt <= 0 || dt > 200) dt = 16.7f;
    struct ffxConfigureDescFrameGeneration cfg = {{FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION, NULL}};
    cfg.swapChain = (void *)F.sc; cfg.frameGenerationCallback = fg_dispatch_cb; cfg.frameGenerationCallbackUserContext = &F.fgctx;
    cfg.allowAsyncWorkloads = false; cfg.frameID = F.frame_id; cfg.onlyPresentGenerated = F.only_generated != 0;
    cfg.generationRect = (struct FfxApiRect2D){rx, ry, (int32_t)rw, (int32_t)rh};
    if (use) {
        slot_t *s = &F.slot[slot];
        struct ffxDispatchDescFrameGenerationPrepareV2 p = {{FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE_V2, NULL}};
        p.frameID = F.frame_id; p.flags = 0; p.commandList = (void *)cb;
        p.renderSize = (struct FfxApiDimensions2D){s->w, s->h};
        p.jitterOffset = (struct FfxApiFloatCoords2D){-s->jitter[0], -s->jitter[1]};
        p.motionVectorScale = (struct FfxApiFloatCoords2D){1, 1};
        p.frameTimeDelta = dt;
        p.cameraUp[1] = 1.0f; p.cameraRight[0] = 1.0f; p.cameraForward[2] = 1.0f;   // the camera's own vectors are not used
        p.cameraNear = 10.0f; p.cameraFar = 1e8f; p.cameraFovAngleVertical = s->fov; p.viewSpaceToMetersFactor = 0.01f;
        p.depth = fg_res(s->depth, VK_FORMAT_R32_SFLOAT, F.max_w, F.max_h, FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ);
        p.motionVectors = fg_res(s->motion, VK_FORMAT_R16G16_SFLOAT, F.max_w, F.max_h, FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ);
        p.reset = s->reset != 0;
        ffxReturnCode_t r = F.dispatch(&F.fgctx, &p.header);
        if (r != FFX_API_RETURN_OK) { static int said; if (said++ < 4) VKRED("frame generation: prepare failed (%d)", (int)r); use = 0; }
    }
    // the picture without the HUD, when the replay copied one: AMD's swapchain takes the HUD from the difference and draws it after the interpolation
    if (use && F.hudless_on && F.hudless_ctx && F.slot[slot].has_hudless && F.slot[slot].hudless)
        cfg.HUDLessColor = fg_res(F.slot[slot].hudless, F.slot[slot].hfmt, F.dw, F.dh, FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ);
    cfg.frameGenerationEnabled = use != 0;
    ffxReturnCode_t r = F.configure(&F.fgctx, &cfg.header);
    if (r != FFX_API_RETURN_OK) { static int said; if (said++ < 4) VKRED("frame generation: configure failed (%d)", (int)r); }
    if (use) F.generated_on++;
    if (!(F.presents % 300)) VKLOG("frame generation: game pictures %llu (interpolating from %llu), pictures shown by the swapchain %llu", (unsigned long long)F.presents,
                                   (unsigned long long)F.generated_on, (unsigned long long)(F.p_count ? F.p_count(F.sc) : 0));
}

void vkfg_present_prepare(VkCommandBuffer cb, int slot, int32_t rx, int32_t ry, uint32_t rw, uint32_t rh) {
    if (vkn_on()) return;
    AcquireSRWLockExclusive(&F.lk); present_prepare_locked(cb, slot, rx, ry, rw, rh); ReleaseSRWLockExclusive(&F.lk);
}

void vkfg_present_done(void) {
    if (F.dlssg_live) vk_dlss_fg_done((uint32_t)F.frame_id);
}

// The swapchain was made (or made again): DLSS-G's sizes, and its readiness on the first one
void vkfg_note_display(uint32_t w, uint32_t h, uint32_t images) {
    const char *e = getenv("NXRT_VK_FG");
    if (!(e && !strcmp(e, "dlss")) || F.swap_live) return;
    AcquireSRWLockExclusive(&F.lk);
    if (!F.dlssg_live) {
        F.dlssg_live = vk_dlss_fg_ready();
        const char *g = getenv("NXRT_VK_FG_ONLY_GENERATED"); F.only_generated = g && *g == '1';
        const char *hl = getenv("NXRT_VK_FG_HUDLESS"); F.hudless_on = !(hl && *hl == '0');
        fg_needs_upscaler_hint();
        VKLOG("frame generation: DLSS-G %s", F.dlssg_live ? "is on" : "is not available (NXRT_VK_FG=dlss needs the DLSS module with NVIDIA's frame generation plugins)");
    }
    if (F.dlssg_live && (F.dw != w || F.dh != h)) {
        vkfg_wait_gpu();
        for (int i = 0; i < SLOTS; i++) slot_free(&F.slot[i]);
        F.cur = F.next = 0; F.cur_open = 0;
        F.dw = w; F.dh = h; F.max_w = w; F.max_h = h;
    }
    F.nimg = images;
    ReleaseSRWLockExclusive(&F.lk);
}

#else  // not Windows: nothing yet
void vkfg_wait_gpu(void) { vkDeviceWaitIdle(g_vk.dev); }
int vkfg_wanted(void) { return 0; }
int vkfg_active(void) { return vkn_on(); }
int vkfg_swapchain_active(void) { return 0; }
void vkfg_note_display(uint32_t w, uint32_t h, uint32_t images) { (void)w; (void)h; (void)images; }
void vkfg_present_done(void) {}
uint32_t vkfg_queues_wanted(uint32_t available) { (void)available; return 1; }
VkResult vkfg_create_swapchain(const VkSwapchainCreateInfoKHR *ci, VkSwapchainKHR *out, uint32_t w, uint32_t h) { (void)ci; (void)out; (void)w; (void)h; return VK_ERROR_INITIALIZATION_FAILED; }
VkResult vkfg_get_images(VkSwapchainKHR sc, uint32_t *n, VkImage *images) { (void)sc; (void)n; (void)images; return VK_ERROR_INITIALIZATION_FAILED; }
VkResult vkfg_acquire(VkSwapchainKHR sc, uint64_t t, VkSemaphore s, VkFence f, uint32_t *i) { (void)sc; (void)t; (void)s; (void)f; (void)i; return VK_ERROR_INITIALIZATION_FAILED; }
VkResult vkfg_present(VkQueue q, const VkPresentInfoKHR *pi) { (void)q; (void)pi; return VK_ERROR_INITIALIZATION_FAILED; }
void vkfg_destroy_swapchain(void) {}
void vkfg_display_size(uint32_t *w, uint32_t *h) { *w = *h = 0; }
void vkfg_frame_part(VkCommandBuffer cb, int view, VkImage depth, VkImage motion, uint32_t w, uint32_t h, const float jitter[2], float fov, int reset) { vkn_frame_part(cb, view, depth, motion, w, h, jitter, fov, reset); }
void vkfg_frame_hudless(VkCommandBuffer cb, VkImage src, VkImageLayout l, uint32_t w, uint32_t h, VkFormat fmt) { vkn_frame_hudless(cb, src, l, w, h, fmt); }
int vkfg_frame_take(void) { return vkn_frame_take(); }
void vkfg_present_prepare(VkCommandBuffer cb, int slot, int32_t rx, int32_t ry, uint32_t rw, uint32_t rh) { (void)cb; (void)slot; (void)rx; (void)ry; (void)rw; (void)rh; }
#endif
