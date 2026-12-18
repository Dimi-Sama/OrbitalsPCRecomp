// SPDX-License-Identifier: MIT
// Frame generation without a vendor library (NXRT_VK_FG=native; on Linux also fsr and dlss when the vendor's own path is not there).
//
// The game's pictures are shown as they are, and between each two of them a picture is made from the two and the replay's motion (the camera's motion
// at every pixel, vk_upscale.inc: the game has no velocity buffer): the present thread keeps a copy of each finished picture, and before presenting the
// real one it draws the picture half way between the previous copy and this one (shaders/interp.frag) into a second swapchain image and presents that
// first. It runs on any GPU. What it cannot do is what a velocity buffer would: something that moves by itself is blended, not moved.
//
// The depth and motion the replay builds for the upscaler (the same slots as AMD's frame generation, vk_fsrfg.c) are needed: NXRT_VK_UPSCALE=fsr or dlss.
#include "vk_internal.h"
#include "vk_fgn.h"
#include "interp_vert.h"
#include "interp_frag.h"
#include "liftoff_dlss.h"
#include <stdio.h>
#include <string.h>

enum { SLOTS = 8, NSET = 8, NINT = 3 };

typedef struct {
    VkImage depth, motion; VkImageView dview, mview; vk_alloc dmem, mmem;
    VkImage hudless; VkImageView hview; vk_alloc hmem; int has_hudless;
    uint32_t w, h;                 // the part of the textures this picture filled
    int reset;
    int parts;                     // views copied in so far (bit per view)
    uint32_t x_next;               // where the next view goes
} slot_t;

#ifndef _WIN32
#include <dlfcn.h>
#include <unistd.h>
#endif
int vk_dlss_fgn_available(void);
int vk_dlss_fgn_evaluate(const liftoff_dlss_fg_eval *e);

// AMD's frame interpolation with its optical flow, built for Linux (tools/fsr3-linux, libliftoff_fg.so): NXRT_VK_FG=amd on Linux (experimental, not working on RADV yet)
typedef struct { VkImage image; VkFormat format; uint32_t width, height; } lfg_image;
typedef void *(*lfg_create_fn)(VkDevice, VkPhysicalDevice, PFN_vkGetDeviceProcAddr, uint32_t, uint32_t, uint32_t, uint32_t, VkFormat);
typedef int (*lfg_prepare_fn)(void *, VkCommandBuffer, const lfg_image *, const lfg_image *, uint32_t, uint32_t, float, float, float, float, float, float, uint64_t);
typedef int (*lfg_generate_fn)(void *, VkCommandBuffer, const lfg_image *, const lfg_image *, int, uint64_t);
typedef void (*lfg_destroy_fn)(void *);
static struct { void *lib; lfg_create_fn create; lfg_prepare_fn prepare; lfg_generate_fn generate; lfg_destroy_fn destroy; void *ctx; int state; } L;   // state: 0 not tried, 1 library loaded, -1 none

static int lfg_load(void) {
    if (L.state) return L.state > 0;
    L.state = -1;
#ifndef _WIN32
    const char *e = getenv("NXRT_VK_FG");
    if (!(e && !strcmp(e, "amd"))) return 0;   // opt-in: NXRT_VK_FG=amd (libliftoff_fg.so crashed RADV on the Steam Deck while it made the optical flow pipelines, 2026-12-16)
    char dir[1024]; const char *d = getenv("NXRT_VK_FSR_DIR");
    if (d && *d) snprintf(dir, sizeof dir, "%s", d);
    else { ssize_t n = readlink("/proc/self/exe", dir, sizeof dir - 32); if (n < 0) n = 0; dir[n] = 0; char *slash = strrchr(dir, '/'); if (slash) *slash = 0; else dir[0] = 0; }
    char path[1100]; snprintf(path, sizeof path, "%s/libliftoff_fg.so", dir);
    L.lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!L.lib) { VKLOG("frame generation: no libliftoff_fg.so in %s (AMD's frame interpolation for Linux, tools/fsr3-linux): Liftoff's own interpolation is used", dir); return 0; }
    L.create = (lfg_create_fn)dlsym(L.lib, "lfg_create"); L.prepare = (lfg_prepare_fn)dlsym(L.lib, "lfg_prepare");
    L.generate = (lfg_generate_fn)dlsym(L.lib, "lfg_generate"); L.destroy = (lfg_destroy_fn)dlsym(L.lib, "lfg_destroy");
    if (!L.create || !L.prepare || !L.generate || !L.destroy) { VKRED("frame generation: libliftoff_fg.so lacks its entry points"); return 0; }
    L.state = 1;
    return 1;
#else
    return 0;
#endif
}

typedef struct { VkCommandPool pool; VkCommandBuffer cb; VkFence fence; VkSemaphore acq; int made; } ictx_t;

static struct {
    int wanted;                    // -1 not read
    int only;                      // NXRT_VK_FG_ONLY_GENERATED=1: check mode
    uint32_t dw, dh; VkFormat fmt;
    slot_t slot[SLOTS]; int cur, next, cur_open;
    SRWLOCK lk;
    VkImage img[2]; VkImageView view[2]; vk_alloc mem[2]; uint32_t cw, ch; VkFormat cfmt; int ci;   // copies of the finished pictures (the one being made, the one before)
    VkImage out; VkImageView out_view; vk_alloc out_mem; int ngx, amd;   // DLSS-G through the DLSS module (NXRT_VK_FG=dlss on Linux): where NGX writes the picture
    int prev_ci, prev_valid, prev_slot;
    struct { int on, cur, prev, slot, prev_slot, flip; VkRect2D vp; } pend;   // the interpolation of the picture being presented
    VkPipeline pipe; VkFormat pipe_fmt; VkPipelineLayout pl; VkDescriptorSetLayout dsl; VkDescriptorPool dp; VkDescriptorSet sets[NSET]; int si; VkSampler samp;
    ictx_t ic[NINT]; int ii;
    uint64_t t_last, dt_ema, pictures, shown;
} N = {.wanted = -1, .lk = SRWLOCK_INIT};

int vkn_wanted(void) {
    if (N.wanted < 0) {
        const char *e = getenv("NXRT_VK_FG");
        int on = e && !strcmp(e, "native");
#if !defined(_WIN32)
        on = on || (e && (!strcmp(e, "fsr") || !strcmp(e, "dlss") || !strcmp(e, "1")));
#endif
        N.wanted = on;
        const char *g = getenv("NXRT_VK_FG_ONLY_GENERATED"); N.only = g && *g == '1';
        if (on) {
            VKLOG("frame generation: Liftoff interpolation (NXRT_VK_FG=%s)%s", e, N.only ? ", only the interpolated pictures are shown" : "");
            const char *u = getenv("NXRT_VK_UPSCALE");
            if (!(u && (!strcmp(u, "fsr") || !strcmp(u, "dlss")))) VKRED("frame generation: it needs NXRT_VK_UPSCALE=fsr or dlss (the upscaler's step makes the motion it reads): without it no picture is interpolated");
        }
    }
    return N.wanted;
}
int vkn_on(void) { return vkn_wanted() && N.dw; }

// ---------- the depth and motion of the picture being built (replay thread) ----------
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
    for (int k = 0; k < 2; k++) {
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

void vkn_frame_part(VkCommandBuffer cb, int view, VkImage depth, VkImage motion, uint32_t w, uint32_t h, const float jitter[2], float fov, int reset) {
    (void)jitter; (void)fov;
    if (!vkn_on()) return;
    AcquireSRWLockExclusive(&N.lk);
    slot_t *s = &N.slot[N.cur];
    if (!N.cur_open) {   // a new picture
        N.cur = N.next; N.next = (N.next + 1) % SLOTS; s = &N.slot[N.cur];
        if (!s->depth && !slot_make(s, N.dw, N.dh)) { static int said; if (!said++) VKRED("frame generation: its depth and motion textures could not be made"); slot_free(s); ReleaseSRWLockExclusive(&N.lk); return; }
        s->parts = 0; s->x_next = 0; s->w = 0; s->h = 0; s->reset = 0; s->has_hudless = 0; N.cur_open = 1;
    }
    if (s->parts & (1 << view) || s->x_next + w > N.dw || h > N.dh) { ReleaseSRWLockExclusive(&N.lk); return; }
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
    s->reset |= reset;
    ReleaseSRWLockExclusive(&N.lk);
}

// The game's target as it is after the views and before the HUD pass (only when it is the size of the window and RGBA8)
void vkn_frame_hudless(VkCommandBuffer cb, VkImage src, VkImageLayout src_layout, uint32_t w, uint32_t h, VkFormat fmt) {
    if (!vkn_on() || !N.cur_open || w != N.dw || h != N.dh) return;
    if (fmt != VK_FORMAT_R8G8B8A8_UNORM && fmt != VK_FORMAT_R8G8B8A8_SRGB) return;
    AcquireSRWLockExclusive(&N.lk);
    slot_t *s = &N.slot[N.cur];
    if (!s->hudless) {
        VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_2D, VK_FORMAT_R8G8B8A8_UNORM, {w, h, 1}, 1, 1, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE, 0, NULL, VK_IMAGE_LAYOUT_UNDEFINED};
        if (vkCreateImage(g_vk.dev, &ci, NULL, &s->hudless) != VK_SUCCESS) { s->hudless = VK_NULL_HANDLE; goto out; }
        VkMemoryRequirements mr; vkGetImageMemoryRequirements(g_vk.dev, s->hudless, &mr);
        if (vk_alloc_mem(&mr, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0, &s->hmem)) { vkDestroyImage(g_vk.dev, s->hudless, NULL); s->hudless = VK_NULL_HANDLE; goto out; }
        vkBindImageMemory(g_vk.dev, s->hudless, s->hmem.mem, s->hmem.off);
        VkCommandBuffer once = vk_once_begin();
        vk_image_barrier(once, s->hudless, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
        if (vk_once_end(once)) { vkDestroyImage(g_vk.dev, s->hudless, NULL); vk_free_mem(&s->hmem); s->hudless = VK_NULL_HANDLE; goto out; }
        VkImageViewCreateInfo hv = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, s->hudless, VK_IMAGE_VIEW_TYPE_2D, VK_FORMAT_R8G8B8A8_UNORM, {0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        if (vkCreateImageView(g_vk.dev, &hv, NULL, &s->hview) != VK_SUCCESS) s->hview = VK_NULL_HANDLE;
    }
    if (!s->hview) goto out;
    vk_image_barrier(cb, s->hudless, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkImageCopy cp = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {w, h, 1}};
    vkCmdCopyImage(cb, src, src_layout, s->hudless, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cp);
    vk_image_barrier(cb, s->hudless, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                     VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
    s->has_hudless = 1;
out:
    ReleaseSRWLockExclusive(&N.lk);
}

int vkn_frame_take(void) {
    int r = -1;
    AcquireSRWLockExclusive(&N.lk);
    if (vkn_on() && N.cur_open) { N.cur_open = 0; r = N.slot[N.cur].parts ? N.cur : -1; }
    ReleaseSRWLockExclusive(&N.lk);
    return r;
}

// ---------- copies of the finished pictures, the pipeline ----------
static void copies_free(void) {
    for (int i = 0; i < 2; i++) {
        if (N.view[i]) vkDestroyImageView(g_vk.dev, N.view[i], NULL);
        if (N.img[i]) vkDestroyImage(g_vk.dev, N.img[i], NULL);
        vk_free_mem(&N.mem[i]); N.view[i] = VK_NULL_HANDLE; N.img[i] = VK_NULL_HANDLE;
    }
    if (L.ctx) { vkDeviceWaitIdle(g_vk.dev); L.destroy(L.ctx); L.ctx = NULL; }
    if (N.out_view) vkDestroyImageView(g_vk.dev, N.out_view, NULL);
    if (N.out) vkDestroyImage(g_vk.dev, N.out, NULL);
    vk_free_mem(&N.out_mem); N.out_view = VK_NULL_HANDLE; N.out = VK_NULL_HANDLE;
    N.cw = N.ch = 0; N.prev_valid = 0; N.ci = 0;
}

static int copies_make(VkFormat fmt, VkExtent2D ext) {
    if (N.cw == ext.width && N.ch == ext.height && N.cfmt == fmt && N.img[0]) return 1;
    vkDeviceWaitIdle(g_vk.dev);
    copies_free();
    for (int i = 0; i < 2; i++) {
        VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_2D, fmt, {ext.width, ext.height, 1}, 1, 1, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE, 0, NULL, VK_IMAGE_LAYOUT_UNDEFINED};
        if (vkCreateImage(g_vk.dev, &ci, NULL, &N.img[i]) != VK_SUCCESS) { N.img[i] = VK_NULL_HANDLE; copies_free(); return 0; }
        VkMemoryRequirements mr; vkGetImageMemoryRequirements(g_vk.dev, N.img[i], &mr);
        if (vk_alloc_mem(&mr, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0, &N.mem[i])) { copies_free(); return 0; }
        vkBindImageMemory(g_vk.dev, N.img[i], N.mem[i].mem, N.mem[i].off);
        VkImageViewCreateInfo vci = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, N.img[i], VK_IMAGE_VIEW_TYPE_2D, fmt, {0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        if (vkCreateImageView(g_vk.dev, &vci, NULL, &N.view[i]) != VK_SUCCESS) { copies_free(); return 0; }
    }
    const char *fge = getenv("NXRT_VK_FG");
    N.ngx = fge && !strcmp(fge, "dlss") && vk_dlss_fgn_available();
    N.amd = 0;
    if (!N.ngx && lfg_load()) {
        L.ctx = L.create(g_vk.dev, g_vk.pd, vkGetDeviceProcAddr, ext.width, ext.height, ext.width, ext.height, fmt);
        N.amd = L.ctx != NULL;
        if (N.amd) VKLOG("frame generation: AMD's frame interpolation and optical flow (libliftoff_fg.so) at %ux%u", ext.width, ext.height);
        else VKRED("frame generation: AMD's frame interpolation could not be set up: Liftoff's own interpolation is used");
    }
    if (N.ngx || N.amd) {   // NGX's picture goes to an image of its own (storage), copied into the swapchain image
        VkImageCreateInfo oi = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_2D, fmt, {ext.width, ext.height, 1}, 1, 1, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SHARING_MODE_EXCLUSIVE, 0, NULL, VK_IMAGE_LAYOUT_UNDEFINED};
        VkMemoryRequirements mr; int ok = vkCreateImage(g_vk.dev, &oi, NULL, &N.out) == VK_SUCCESS;
        if (ok) { vkGetImageMemoryRequirements(g_vk.dev, N.out, &mr); ok = !vk_alloc_mem(&mr, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0, &N.out_mem); }
        if (ok) { vkBindImageMemory(g_vk.dev, N.out, N.out_mem.mem, N.out_mem.off);
                  VkImageViewCreateInfo ov = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, N.out, VK_IMAGE_VIEW_TYPE_2D, fmt, {0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
                  ok = vkCreateImageView(g_vk.dev, &ov, NULL, &N.out_view) == VK_SUCCESS; }
        if (!ok) { VKRED("frame generation: DLSS-G's output image could not be made: Liftoff's own interpolation is used"); N.ngx = 0; }
        else if (N.ngx) VKLOG("frame generation: DLSS-G (NGX) makes the interpolated pictures");
    }
    VkCommandBuffer cb = vk_once_begin();
    if (N.ngx || N.amd) vk_image_barrier(cb, N.out, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, N.amd ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_TRANSFER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT);
    for (int i = 0; i < 2; i++)
        vk_image_barrier(cb, N.img[i], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
    if (vk_once_end(cb)) { copies_free(); return 0; }
    N.cw = ext.width; N.ch = ext.height; N.cfmt = fmt;
    return 1;
}

static int pipeline_make(VkFormat fmt) {
    if (N.pipe && N.pipe_fmt == fmt) return 1;
    if (N.pipe) { vkDeviceWaitIdle(g_vk.dev); vkDestroyPipeline(g_vk.dev, N.pipe, NULL); N.pipe = VK_NULL_HANDLE; }
    if (!N.pl) {
        VkDescriptorSetLayoutBinding b[5];
        for (int i = 0; i < 5; i++) b[i] = (VkDescriptorSetLayoutBinding){(uint32_t)i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, NULL};
        VkDescriptorSetLayoutCreateInfo dl = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, NULL, 0, 5, b};
        if (vkCreateDescriptorSetLayout(g_vk.dev, &dl, NULL, &N.dsl) != VK_SUCCESS) return 0;
        VkPushConstantRange pr = {VK_SHADER_STAGE_FRAGMENT_BIT, 0, 48};
        VkPipelineLayoutCreateInfo pli = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, NULL, 0, 1, &N.dsl, 1, &pr};
        if (vkCreatePipelineLayout(g_vk.dev, &pli, NULL, &N.pl) != VK_SUCCESS) return 0;
        VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, NSET * 5};
        VkDescriptorPoolCreateInfo dpi = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, NULL, 0, NSET, 1, &ps};
        if (vkCreateDescriptorPool(g_vk.dev, &dpi, NULL, &N.dp) != VK_SUCCESS) return 0;
        VkDescriptorSetLayout ls[NSET]; for (int i = 0; i < NSET; i++) ls[i] = N.dsl;
        VkDescriptorSetAllocateInfo ai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, NULL, N.dp, NSET, ls};
        if (vkAllocateDescriptorSets(g_vk.dev, &ai, N.sets) != VK_SUCCESS) return 0;
        VkSamplerCreateInfo sci = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, NULL, 0, VK_FILTER_LINEAR, VK_FILTER_LINEAR, VK_SAMPLER_MIPMAP_MODE_NEAREST,
                                   VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, 0, VK_FALSE, 1, VK_FALSE, VK_COMPARE_OP_ALWAYS, 0, 0, VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK, VK_FALSE};
        if (vkCreateSampler(g_vk.dev, &sci, NULL, &N.samp) != VK_SUCCESS) return 0;
    }
    VkShaderModuleCreateInfo vsi = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, NULL, 0, sizeof interp_vert_spv, interp_vert_spv};
    VkShaderModuleCreateInfo fsi = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, NULL, 0, sizeof interp_frag_spv, interp_frag_spv};
    VkShaderModule vs = VK_NULL_HANDLE, fs = VK_NULL_HANDLE; vk_module(&vsi, &vs, "internal-interp", "runtime"); vk_module(&fsi, &fs, "internal-interp", "runtime");
    VkPipelineShaderStageCreateInfo st[2] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, NULL, 0, VK_SHADER_STAGE_VERTEX_BIT, vs, "main", NULL},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, NULL, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main", NULL}};
    VkPipelineVertexInputStateCreateInfo vi = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, NULL, 0, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_FALSE};
    VkPipelineViewportStateCreateInfo vp = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, NULL, 0, 1, NULL, 1, NULL};
    VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, NULL, 0, VK_FALSE, VK_FALSE, VK_POLYGON_MODE_FILL,
                                                 VK_CULL_MODE_NONE, VK_FRONT_FACE_COUNTER_CLOCKWISE, VK_FALSE, 0, 0, 0, 1.0f};
    VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, NULL, 0, VK_SAMPLE_COUNT_1_BIT};
    VkPipelineColorBlendAttachmentState ba = {VK_FALSE, 0, 0, 0, 0, 0, 0, 0xf};
    VkPipelineColorBlendStateCreateInfo cbs = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, NULL, 0, VK_FALSE, 0, 1, &ba};
    VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo ds = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, NULL, 0, 2, dyn};
    VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, NULL, 0, 1, &fmt, VK_FORMAT_UNDEFINED, VK_FORMAT_UNDEFINED};
    VkGraphicsPipelineCreateInfo pci = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri, 0, 2, st, &vi, &ia, NULL, &vp, &rs, &ms, NULL, &cbs, &ds, N.pl, VK_NULL_HANDLE, 0, VK_NULL_HANDLE, -1};
    vkpc_use_begin(); VkResult r = vkCreateGraphicsPipelines(g_vk.dev, g_vk.pcache, 1, &pci, NULL, &N.pipe); vkpc_use_end();
    void vkpc_note_created(int n); vkpc_note_created(1);
    if (vs) vkDestroyShaderModule(g_vk.dev, vs, NULL);
    if (fs) vkDestroyShaderModule(g_vk.dev, fs, NULL);
    if (r != VK_SUCCESS) { VKRED("frame generation: no interpolation pipeline (%d)", r); N.pipe = VK_NULL_HANDLE; return 0; }
    N.pipe_fmt = fmt;
    return 1;
}

void vkn_note_swapchain(uint32_t w, uint32_t h, VkFormat fmt, uint32_t images) {
    (void)images;
    if (!vkn_wanted()) return;
    AcquireSRWLockExclusive(&N.lk);
    if (N.dw != w || N.dh != h) {
        if (N.dw) vkDeviceWaitIdle(g_vk.dev);
        for (int i = 0; i < SLOTS; i++) slot_free(&N.slot[i]);
        N.cur = N.next = 0; N.cur_open = 0;
        copies_free();
        N.dw = w; N.dh = h;
        VKLOG("frame generation: Liftoff interpolation at %ux%u", w, h);
    }
    N.fmt = fmt;
    ReleaseSRWLockExclusive(&N.lk);
}

// ---------- the interpolation ----------
static void record_draw(VkCommandBuffer cb, VkImageView target, VkExtent2D ext, VkFormat fmt) {
    slot_t *s = &N.slot[N.pend.slot], *ps = N.pend.prev_slot >= 0 ? &N.slot[N.pend.prev_slot] : NULL;
    int hl = s->has_hudless && s->hview && ps && ps->has_hudless && ps->hview && N.pend.vp.offset.x == 0 && N.pend.vp.offset.y == 0 &&
             N.pend.vp.extent.width == ext.width && N.pend.vp.extent.height == ext.height && N.cfmt != VK_FORMAT_R8G8B8A8_SRGB && N.cfmt != VK_FORMAT_B8G8R8A8_SRGB;
    VkDescriptorSet set = N.sets[N.si++ % NSET];
    VkDescriptorImageInfo di[5] = {
        {N.samp, N.view[N.pend.cur], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}, {N.samp, N.view[N.pend.prev], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
        {N.samp, s->mview, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
        {N.samp, hl ? s->hview : N.view[N.pend.cur], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}, {N.samp, hl ? ps->hview : N.view[N.pend.prev], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
    VkWriteDescriptorSet w[5];
    for (int i = 0; i < 5; i++) w[i] = (VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, set, (uint32_t)i, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &di[i], NULL, NULL};
    vkUpdateDescriptorSets(g_vk.dev, 5, w, 0, NULL);
    VkRenderingAttachmentInfo ca = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, NULL, target, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0, VK_NULL_HANDLE,
                                    VK_IMAGE_LAYOUT_UNDEFINED, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_STORE, {{{0, 0, 0, 1}}}};
    VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO, NULL, 0, {{0, 0}, ext}, 1, 0, 1, &ca, NULL, NULL};
    vkCmdBeginRendering(cb, &ri);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, N.pipe);
    VkViewport vp = {0, 0, (float)ext.width, (float)ext.height, 0, 1}; VkRect2D sc = {{0, 0}, ext};
    vkCmdSetViewport(cb, 0, 1, &vp); vkCmdSetScissor(cb, 0, 1, &sc);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, N.pl, 0, 1, &set, 0, NULL);
    float pc[12] = {(float)N.pend.vp.offset.x, (float)N.pend.vp.offset.y, (float)N.pend.vp.extent.width, (float)N.pend.vp.extent.height,
                    (float)ext.width, (float)ext.height, (float)s->w, (float)s->h, hl ? 1.0f : 0.0f, N.pend.flip ? 1.0f : 0.0f, 0, 0};
    vkCmdPushConstants(cb, N.pl, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, pc);
    vkCmdDraw(cb, 3, 1, 0, 0);
    vkCmdEndRendering(cb);
    (void)fmt;
}

int vkn_copy_picture(VkCommandBuffer cb, VkImage img, VkFormat fmt, VkExtent2D ext, int slot, VkRect2D viewport, int flip) {
    if (!vkn_on()) return 0;
    AcquireSRWLockExclusive(&N.lk);
    int mode = 0;
    if (ext.width != N.dw || ext.height != N.dh || !copies_make(fmt, ext) || !pipeline_make(fmt)) { ReleaseSRWLockExclusive(&N.lk); return 0; }
    slot_t *s = slot >= 0 && slot < SLOTS ? &N.slot[slot] : NULL;
    int valid = s && s->parts && s->w && s->h && s->mview;
    uint64_t now = now_ns();
    if (N.t_last) { uint64_t dt = now - N.t_last; if (dt < 500000000ull) N.dt_ema = N.dt_ema ? (N.dt_ema * 7 + dt) / 8 : dt; }
    N.t_last = now; N.pictures++;
    int ci = N.ci;
    vk_image_barrier(cb, N.img[ci], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkImageCopy cp = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {ext.width, ext.height, 1}};
    vkCmdCopyImage(cb, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, N.img[ci], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cp);
    vk_image_barrier(cb, N.img[ci], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                     VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
    N.pend.on = 0;
    if (valid && N.prev_valid && !s->reset) {
        N.pend.on = 1; N.pend.cur = ci; N.pend.prev = N.prev_ci; N.pend.slot = slot; N.pend.prev_slot = N.prev_slot; N.pend.vp = viewport; N.pend.flip = flip;
        mode = N.only ? 2 : 1;
        N.shown++;
    }
    N.prev_ci = ci; N.ci ^= 1; N.prev_valid = valid; N.prev_slot = valid ? slot : -1;
    if (!(N.pictures % 300)) VKLOG("frame generation: Liftoff interpolation, %llu pictures, %llu with an interpolated one before them", (unsigned long long)N.pictures, (unsigned long long)N.shown);
    ReleaseSRWLockExclusive(&N.lk);
    return mode;
}

void vkn_record_check(VkCommandBuffer cb, VkImageView target, VkExtent2D ext, VkFormat fmt) {
    AcquireSRWLockExclusive(&N.lk);
    if (N.pend.on) record_draw(cb, target, ext, fmt);
    ReleaseSRWLockExclusive(&N.lk);
}

static int ictx_make(ictx_t *c) {
    if (c->made) return 1;
    VkCommandPoolCreateInfo pi = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, NULL, VK_COMMAND_POOL_CREATE_TRANSIENT_BIT, g_vk.qfam};
    if (vkCreateCommandPool(g_vk.dev, &pi, NULL, &c->pool) != VK_SUCCESS) return 0;
    VkCommandBufferAllocateInfo ai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL, c->pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
    if (vkAllocateCommandBuffers(g_vk.dev, &ai, &c->cb) != VK_SUCCESS) return 0;
    VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, NULL, VK_FENCE_CREATE_SIGNALED_BIT};
    if (vkCreateFence(g_vk.dev, &fi, NULL, &c->fence) != VK_SUCCESS) return 0;
    VkSemaphoreCreateInfo si = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    if (vkCreateSemaphore(g_vk.dev, &si, NULL, &c->acq) != VK_SUCCESS) return 0;
    c->made = 1;
    return 1;
}

VkSemaphore vkn_extra_begin(int *ctx) {
    AcquireSRWLockExclusive(&N.lk);
    int on = N.pend.on;
    ReleaseSRWLockExclusive(&N.lk);
    if (!on) return VK_NULL_HANDLE;
    int i = N.ii; N.ii = (N.ii + 1) % NINT;
    ictx_t *c = &N.ic[i];
    if (!ictx_make(c)) return VK_NULL_HANDLE;
    if (vkWaitForFences(g_vk.dev, 1, &c->fence, VK_TRUE, UINT64_MAX) != VK_SUCCESS) return VK_NULL_HANDLE;
    *ctx = i;
    return c->acq;
}
void vkn_extra_abort(int ctx) { (void)ctx; }

int vkn_extra_submit(int ctx, VkImage image, VkImageView view, VkSemaphore ready, VkExtent2D ext, VkFormat fmt) {
    ictx_t *c = &N.ic[ctx];
    vkResetFences(g_vk.dev, 1, &c->fence);
    vkResetCommandPool(g_vk.dev, c->pool, 0);
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, NULL};
    vkBeginCommandBuffer(c->cb, &bi);
    vk_image_barrier(c->cb, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                     VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, 0, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    AcquireSRWLockExclusive(&N.lk);
    int done = 0;
    if (N.amd && L.ctx && N.out) {   // AMD's optical flow and frame interpolation (libliftoff_fg.so) write N.out, which is copied over the swapchain image
        slot_t *s = &N.slot[N.pend.slot];
        lfg_image di = {s->depth, VK_FORMAT_R32_SFLOAT, N.dw, N.dh}, mi = {s->motion, VK_FORMAT_R16G16_SFLOAT, N.dw, N.dh};
        lfg_image pi = {N.img[N.pend.cur], fmt, ext.width, ext.height}, oi = {N.out, fmt, ext.width, ext.height};
        uint64_t frame = N.pictures; float ms = N.dt_ema ? (float)(N.dt_ema / 1e6) : 16.7f;
        vk_mem_barrier(c->cb, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT);
        int r = L.prepare(L.ctx, c->cb, &di, &mi, s->w, s->h, 0.0f, 0.0f, 1.0f, 10.0f, 1e8f, ms, frame);
        if (!r) r = L.generate(L.ctx, c->cb, &pi, &oi, s->reset != 0, frame);
        if (!r) {
            vk_image_barrier(c->cb, N.out, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                             VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
            vk_image_barrier(c->cb, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                             VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
            VkImageCopy cp = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {ext.width, ext.height, 1}};
            vkCmdCopyImage(c->cb, N.out, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cp);
            vk_image_barrier(c->cb, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                             VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
            vk_image_barrier(c->cb, N.out, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                             VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT);
            done = 1;
        } else { static int said; if (!said++) VKRED("frame generation: AMD's frame interpolation failed (%d): Liftoff's own interpolation is used", r); }
    }
    if (!done && N.ngx && N.out) {   // DLSS-G: NGX writes the picture into N.out, which is copied over the swapchain image
        slot_t *s = &N.slot[N.pend.slot];
        int hl = s->has_hudless && s->hview && N.pend.vp.offset.x == 0 && N.pend.vp.offset.y == 0 && N.pend.vp.extent.width == ext.width && N.pend.vp.extent.height == ext.height;
        const VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        liftoff_dlss_fg_eval e = {0};
        e.frame = (uint32_t)N.pictures; e.commands = c->cb; e.back_width = ext.width; e.back_height = ext.height; e.render_width = s->w; e.render_height = s->h;
        e.backbuffer = (liftoff_dlss_image){N.img[N.pend.cur], N.view[N.pend.cur], VK_NULL_HANDLE, fmt, ext.width, ext.height, ro, VK_IMAGE_USAGE_SAMPLED_BIT};
        e.depth = (liftoff_dlss_image){s->depth, s->dview, VK_NULL_HANDLE, VK_FORMAT_R32_SFLOAT, N.dw, N.dh, ro, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT};
        e.motion = (liftoff_dlss_image){s->motion, s->mview, VK_NULL_HANDLE, VK_FORMAT_R16G16_SFLOAT, N.dw, N.dh, ro, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT};
        if (hl) e.hudless = (liftoff_dlss_image){s->hudless, s->hview, VK_NULL_HANDLE, VK_FORMAT_R8G8B8A8_UNORM, ext.width, ext.height, ro, VK_IMAGE_USAGE_SAMPLED_BIT};
        e.output = (liftoff_dlss_image){N.out, N.out_view, VK_NULL_HANDLE, fmt, ext.width, ext.height, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
        e.near_plane = 10.0f; e.far_plane = 1e8f; e.vertical_fov = 1.0f;
        vk_mem_barrier(c->cb, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT);
        if (vk_dlss_fgn_evaluate(&e) == 0) {
            vk_image_barrier(c->cb, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                             VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
            VkImageCopy cp = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {ext.width, ext.height, 1}};
            vkCmdCopyImage(c->cb, N.out, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cp);
            vk_image_barrier(c->cb, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                             VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
            done = 1;
        } else { static int said; if (!said++) VKRED("frame generation: DLSS-G did not make the picture: Liftoff's own interpolation is used"); N.ngx = 0; }
    }
    if (!done) record_draw(c->cb, view, ext, fmt);
    ReleaseSRWLockExclusive(&N.lk);
    vk_image_barrier(c->cb, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                     VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, 0);
    vkEndCommandBuffer(c->cb);
    VkSemaphoreSubmitInfo wait = {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, NULL, c->acq, 0, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, 0};
    VkSemaphoreSubmitInfo sig = {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, NULL, ready, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, 0};
    VkCommandBufferSubmitInfo cbi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO, NULL, c->cb, 0};
    VkSubmitInfo2 si = {VK_STRUCTURE_TYPE_SUBMIT_INFO_2, NULL, 0, 1, &wait, 1, &cbi, 1, &sig};
    AcquireSRWLockExclusive(&g_vk.qlock);
    VkResult r = vkQueueSubmit2(g_vk.q, 1, &si, c->fence);
    ReleaseSRWLockExclusive(&g_vk.qlock);
    (void)image;
    if (r != VK_SUCCESS) { VKRED("frame generation: submit failed (%d)", r); return -1; }
    return 0;
}

uint64_t vkn_half_interval_ns(void) { return N.dt_ema / 2; }
