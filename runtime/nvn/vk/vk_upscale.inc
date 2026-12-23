// The game's enlargement of each view to the output, taken over by the runtime: the place where a temporal upscaler (FSR, DLSS) goes.
// Orbitals enlarges each view in two full-screen draws after its tonemap and FXAA: UPSCALE_STEP1 (the view, 800x452 for two views at
// scene_resolution=540, into a 480x540 intermediate) then UPSCALE_STEP2 (the intermediate into the 1920x1080 output, at the view's
// viewport). With NXRT_VK_UPSCALE set, the first draw only notes its source and the second is replaced by the runtime's own step.
// NXRT_VK_UPSCALE=blit: one linear blit from the view's part of the source into the view's viewport (checks the hook: the picture
//   should look the same as the game's, give or take the filter).
// NXRT_VK_UPSCALE=fsr (Windows): AMD FSR through AMD's signed Vulkan loader (amd_fidelityfx_loader_vk.dll in NXRT_VK_FSR_DIR, else next to
//   the executable). The provider is AMD's choice for the device: FSR 4 on the GPUs it supports, FSR 3.1 elsewhere. Per view: its colour
//   (after the game's tonemap), its depth and the camera's motion (upscale_prep.comp, from the view uniform buffer's matrices; the game
//   has no velocity buffer). The scene is jittered by moving the views' viewports (NXRT_VK_UPSCALE_JITTER=0 turns that off).
// NXRT_VK_UPSCALE=dlss (Windows): NVIDIA DLSS through the optional module liftoff_dlss.dll (vk_dlss.c, tools/dlss), same inputs.
#define UPSCALE_STEP1 0x2f85c99f9ad2ed4dull
#define UPSCALE_STEP2 0x4c0eb1fff8a74f4eull
enum { UPSCALE_OFF, UPSCALE_BLIT, UPSCALE_FSR, UPSCALE_DLSS };

static VkImageLayout xfer_in(VkCommandBuffer cb, vkt_image *im, int dst);
static void xfer_out(VkCommandBuffer cb, vkt_image *im, VkImageLayout l);
void vkd_drain(void);
#include "liftoff_dlss.h"
#include "vk_fsrfg.h"
int vk_dlss_ready(void);
int vk_dlss_upscale(const liftoff_dlss_frame *f);

static _Atomic int g_temporal_choice = -1;   // the F10 menu's choice (nvn_temporal_set): 0 the game's own enlargement, 1 FSR, 2 DLSS; -1 follows NXRT_VK_UPSCALE
static int upscale_mode(void) {
    int request = atomic_load_explicit(&g_temporal_choice, memory_order_relaxed);
    if (request >= 0) return request == 1 ? UPSCALE_FSR : request == 2 && vk_dlss_ready() ? UPSCALE_DLSS : UPSCALE_OFF;
    static int mode = -1;
    if (mode < 0) {
        const char *e = getenv("NXRT_VK_UPSCALE");
        mode = !e ? UPSCALE_OFF : !strcmp(e, "blit") ? UPSCALE_BLIT : !strcmp(e, "fsr") ? UPSCALE_FSR : !strcmp(e, "dlss") ? UPSCALE_DLSS : UPSCALE_OFF;
        if (mode) VKLOG("upscale: the game's view enlargement replaced (%s)", e);
    }
    return mode;
}

int nvn_temporal_get(void) { int m = upscale_mode(); return m == UPSCALE_FSR ? 1 : m == UPSCALE_DLSS ? 2 : 0; }
void nvn_temporal_set(int choice) { if (choice >= 0 && choice <= 2) atomic_store_explicit(&g_temporal_choice, choice, memory_order_relaxed); }
int nvn_temporal_available(int choice) { return choice == 0 || choice == 1 || (choice == 2 && vk_dlss_ready()); }   // DLSS needs the module loaded with the instance, so it is the launcher's choice at start

static vkt_image *g_upscale_source;   // what UPSCALE_STEP1 sampled, until UPSCALE_STEP2 uses it
static uint64_t g_upscale_done;       // views enlarged by the runtime so far

// The one texture a full-screen fragment shader samples
static vkt_image *upscale_bound_texture(const vks_shader *shader) {
    vkt_image *found = NULL;
    for (int i = 0; i < shader->nb; i++) {
        const vks_bind *b = &shader->b[i];
        if (b->kind != VKB_TEX && b->kind != VKB_TEX_UBO) continue;
        uint64_t handle = b->kind == VKB_TEX_UBO ? ubo_handle_word(1, b->reg, b->ubo_off) : tex_slot_h(1, (unsigned)b->reg);
        vkt_reg reg;
        if (!(handle & 0xfffff) || !vkt_reg_copy((int)(handle & 0xfffff), &reg) || reg.gone) continue;
        vkt_image *im = vkt_by_serial(reg.t.serial);
        if (!im || (found && found != im)) return NULL;
        found = im;
    }
    return found;
}

// ---------- The camera of each view (Unreal's view uniform buffer, 6048 bytes in Orbitals) ----------
// Offsets found with NXRT_VK_PD_CBUF_BYTES (perf-v019/RAPPORT-temporal.md): +0 TranslatedWorldToClip (rows, row vectors), +448 ViewToClip,
// +944 the camera's world position. A point p in the world: clip = [p - camera, 1] * TranslatedWorldToClip.
#define UP_VIEW_UB_BYTES 6048
#define UP_VIEW_TO_CLIP 448
#define UP_CAMERA 944
typedef struct {
    float m[16], camera[3], y_scale;   // this frame's (captured from the view's geometry draws)
    float pm[16], pcamera[3];          // the previous frame's
    uint64_t frame, pframe;            // the frames they come from
    vkt_image *depth;                  // the depth buffer the view was drawn with
    int32_t vx, vy;                    // the view's top-left pixel in it (the depth buffer can be larger than the view)
    int have, phave;
} up_camera;
static up_camera g_up_cam[2];
static uint64_t g_up_frame;
#include "vk_up_view.h"
static up_view_state g_up_view[2];

// The sub-pixel jitter (FSR and DLSS reconstruct detail from it): Halton (2, 3), 32 phases, in render pixels, y down. The scene's draws of
// each view are moved by it through their viewport (upscale_jitter_viewport), so the game's matrices stay as they are.
static float g_up_jitter[2];
static float up_halton(uint32_t i, uint32_t base) { float f = 1, r = 0; while (i) { f /= (float)base; r += f * (float)(i % base); i /= base; } return r; }
static int up_jitter_on(void) { static int on = -1; if (on < 0) { const char *e = getenv("NXRT_VK_UPSCALE_JITTER"); on = !(e && *e == '0'); } return on; }
static void upscale_frame(uint64_t frame) {
    g_up_frame = frame;
    g_upscale_source = NULL; // never pair enlargement passes across frames
    uint32_t i = (uint32_t)(frame % 32) + 1;
    g_up_jitter[0] = up_jitter_on() ? up_halton(i, 2) - 0.5f : 0;
    g_up_jitter[1] = up_jitter_on() ? up_halton(i, 3) - 0.5f : 0;
}
// A draw of the scene into a view (the depth buffer the view's camera was captured with, a viewport of the view's size): moved by the jitter
static void upscale_jitter_viewport(VkViewport *vp, vkt_image *depth) {
    if (!up_jitter_on() || !depth) return;
    const up_camera *c = &g_up_cam[vp->x > 0.5f];
    const up_view_state *prev = &g_up_view[vp->x > 0.5f];
    if (!c->have || c->frame != g_up_frame || c->depth != depth || !prev->rendered ||
        prev->frame + 1 != g_up_frame) return;
    float w = vp->width, h = vp->height < 0 ? -vp->height : vp->height;
    if (w * 2 > (float)depth->w + 0.5f || w < (float)depth->w / 4 || h < (float)depth->h / 4) return;
    vp->x += g_up_jitter[0]; vp->y += g_up_jitter[1];
}

// From a draw of the scene: the view's matrices, once a frame (the first draw of the view whose vertex stage has the view buffer bound)
static void upscale_note_camera(const vks_shader *vs, VkViewport vp, vkt_image *depth) {
    if (!vs || !depth || vp.width <= 0 || vp.width * 2 > (float)depth->w + 0.5f) return;
    int v = vp.x > 0.5f;
    up_camera *c = &g_up_cam[v];
    if (c->have && c->frame == g_up_frame) return;
    for (int i = 0; i < vs->nb; i++) {
        const vks_bind *b = &vs->b[i];
        if (b->kind != VKB_CBUF || b->reg < 0 || b->reg >= 16) continue;
        const p_bind_buf *u = &S->ubo[0][b->reg];
        if (!u->addr || u->size != UP_VIEW_UB_BYTES) continue;
        const float *w = (const float *)(uintptr_t)u->addr;
        float m[16], cam[3], ys = w[UP_VIEW_TO_CLIP / 4 + 5];
        memcpy(m, w, sizeof m); memcpy(cam, w + UP_CAMERA / 4, sizeof cam);
        int ok = ys > 0 && isfinite(ys);
        for (int k = 0; k < 16 && ok; k++) ok = isfinite(m[k]);
        if (!ok) continue;
        if (c->have && c->frame != g_up_frame) { memcpy(c->pm, c->m, sizeof c->pm); memcpy(c->pcamera, c->camera, sizeof c->pcamera); c->pframe = c->frame; c->phave = 1; }
        memcpy(c->m, m, sizeof m); memcpy(c->camera, cam, sizeof cam); c->y_scale = ys; c->frame = g_up_frame; c->have = 1; c->depth = depth;
        c->vx = (int32_t)lroundf(vp.x); c->vy = (int32_t)lroundf(vp.height < 0 ? vp.y + vp.height : vp.y);
        return;
    }
}

static int up_invert(const float *m, float *out) {   // 4x4 inverse (row-major), 0 when singular
    float inv[16];
    inv[0] = m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15] + m[9]*m[7]*m[14] + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
    inv[4] = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15] - m[8]*m[7]*m[14] - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
    inv[8] = m[4]*m[9]*m[15] - m[4]*m[11]*m[13] - m[8]*m[5]*m[15] + m[8]*m[7]*m[13] + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
    inv[12] = -m[4]*m[9]*m[14] + m[4]*m[10]*m[13] + m[8]*m[5]*m[14] - m[8]*m[6]*m[13] - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];
    inv[1] = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15] - m[9]*m[3]*m[14] - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
    inv[5] = m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15] + m[8]*m[3]*m[14] + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
    inv[9] = -m[0]*m[9]*m[15] + m[0]*m[11]*m[13] + m[8]*m[1]*m[15] - m[8]*m[3]*m[13] - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
    inv[13] = m[0]*m[9]*m[14] - m[0]*m[10]*m[13] - m[8]*m[1]*m[14] + m[8]*m[2]*m[13] + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];
    inv[2] = m[1]*m[6]*m[15] - m[1]*m[7]*m[14] - m[5]*m[2]*m[15] + m[5]*m[3]*m[14] + m[13]*m[2]*m[7] - m[13]*m[3]*m[6];
    inv[6] = -m[0]*m[6]*m[15] + m[0]*m[7]*m[14] + m[4]*m[2]*m[15] - m[4]*m[3]*m[14] - m[12]*m[2]*m[7] + m[12]*m[3]*m[6];
    inv[10] = m[0]*m[5]*m[15] - m[0]*m[7]*m[13] - m[4]*m[1]*m[15] + m[4]*m[3]*m[13] + m[12]*m[1]*m[7] - m[12]*m[3]*m[5];
    inv[14] = -m[0]*m[5]*m[14] + m[0]*m[6]*m[13] + m[4]*m[1]*m[14] - m[4]*m[2]*m[13] - m[12]*m[1]*m[6] + m[12]*m[2]*m[5];
    inv[3] = -m[1]*m[6]*m[11] + m[1]*m[7]*m[10] + m[5]*m[2]*m[11] - m[5]*m[3]*m[10] - m[9]*m[2]*m[7] + m[9]*m[3]*m[6];
    inv[7] = m[0]*m[6]*m[11] - m[0]*m[7]*m[10] - m[4]*m[2]*m[11] + m[4]*m[3]*m[10] + m[8]*m[2]*m[7] - m[8]*m[3]*m[6];
    inv[11] = -m[0]*m[5]*m[11] + m[0]*m[7]*m[9] + m[4]*m[1]*m[11] - m[4]*m[3]*m[9] - m[8]*m[1]*m[7] + m[8]*m[3]*m[5];
    inv[15] = m[0]*m[5]*m[10] - m[0]*m[6]*m[9] - m[4]*m[1]*m[10] + m[4]*m[2]*m[9] + m[8]*m[1]*m[6] - m[8]*m[2]*m[5];
    double det = (double)m[0]*inv[0] + (double)m[1]*inv[4] + (double)m[2]*inv[8] + (double)m[3]*inv[12];
    if (det == 0 || !isfinite(det)) return 0;
    for (int i = 0; i < 16; i++) out[i] = (float)(inv[i] / det);
    return 1;
}
static void up_mul(const float *a, const float *b, float *out) {   // row-major a * b
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) {
        double s = 0; for (int k = 0; k < 4; k++) s += (double)a[r * 4 + k] * b[k * 4 + c];
        out[r * 4 + c] = (float)s;
    }
}
// Current NDC -> previous clip, as a row-major matrix for row vectors: inverse(M) * translate(camera - previous camera) * previous M.
// Laid out row by row it reads, in GLSL's column-major mat4, as the transposed matrix, so the shader multiplies m * v. 0: no history.
static int up_reprojection(const up_camera *c, float *out) {
    if (!c->have || !c->phave || c->pframe + 1 != c->frame) return 0;
    {   // a camera cut (the cutscene's end, a second player's view): the picture before it is of another place, its history would flash over the new one
        float fa[3] = {c->m[3], c->m[7], c->m[11]}, fb[3] = {c->pm[3], c->pm[7], c->pm[11]};
        float la = sqrtf(fa[0]*fa[0] + fa[1]*fa[1] + fa[2]*fa[2]), lb = sqrtf(fb[0]*fb[0] + fb[1]*fb[1] + fb[2]*fb[2]);
        float dx = c->camera[0] - c->pcamera[0], dy = c->camera[1] - c->pcamera[1], dz = c->camera[2] - c->pcamera[2];
        if (la > 0 && lb > 0 && (fa[0]*fb[0] + fa[1]*fb[1] + fa[2]*fb[2]) / (la * lb) < 0.9f) return 0;   // turned more than ~25 degrees in one frame
        if (dx*dx + dy*dy + dz*dz > 1000.0f * 1000.0f) return 0;                                           // moved more than 10 m (Unreal's units are cm) in one frame
    }
    float inv[16], t[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, c->camera[0] - c->pcamera[0], c->camera[1] - c->pcamera[1], c->camera[2] - c->pcamera[2], 1}, a[16];
    if (!up_invert(c->m, inv)) return 0;
    up_mul(inv, t, a); up_mul(a, c->pm, out);
    return 1;
}

// ---------- FSR through AMD's loader (Windows) or the FSR 3.1 library built from AMD's MIT sources (Linux) ----------
#if 1
#if !defined(_WIN32)
#include <unistd.h>
#endif
#include "third_party/ffx_api/ffx_api.h"
#include "third_party/ffx_api/ffx_upscale.h"
#include "third_party/ffx_api/vk/ffx_api_vk.h"
typedef struct {
    uint32_t w, h, ow, oh;   // render and output sizes the images and the context were made for
    VkImage img[4]; vk_alloc mem[4]; VkImageView view[4];   // colour, depth, motion (inputs); output
    ffxContext ctx; int made;
    uint64_t last_ns;
} up_fsr_view;
static struct {
    int state;   // 0 not tried, 1 ready, -1 unusable (logged once)
    int prep;    // upscale_prep.comp's pipeline: 0 not made, 1 made, -1 failed
    int fsr4;    // Linux: the library is fsr4up-vk's FSR 4.1.2 (the 2.4 API), not the FSR 3.1 one
    HMODULE dll; PfnFfxCreateContext create; PfnFfxDestroyContext destroy; PfnFfxDispatch dispatch; PfnFfxQuery query;
    VkPipeline pipe; VkPipelineLayout layout; VkDescriptorSetLayout dsl;
    up_fsr_view v[2];
} g_fsr;
enum { UP_COLOR, UP_DEPTH, UP_MOTION, UP_OUT };
#include "upscale_prep_comp.h"   // shaders/upscale_prep.comp (tools/build_nvn.py)

static int up_prep_init(void) {
    if (g_fsr.prep) return g_fsr.prep > 0;
    g_fsr.prep = -1;
    if (!vkCmdPushDescriptorSetKHR || !g_vk.max_push_desc) { VKRED("upscale: the device has no push descriptors"); return 0; }
    VkDescriptorSetLayoutBinding b[3] = {
        {0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL},
        {2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL}};
    VkDescriptorSetLayoutCreateInfo dci = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, NULL, VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR, 3, b};
    if (vkCreateDescriptorSetLayout(g_vk.dev, &dci, NULL, &g_fsr.dsl)) return 0;
    VkPushConstantRange pr = {VK_SHADER_STAGE_COMPUTE_BIT, 0, 96};
    VkPipelineLayoutCreateInfo lci = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, NULL, 0, 1, &g_fsr.dsl, 1, &pr};
    if (vkCreatePipelineLayout(g_vk.dev, &lci, NULL, &g_fsr.layout)) return 0;
    VkShaderModuleCreateInfo mci = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, NULL, 0, sizeof upscale_prep_comp_spv, upscale_prep_comp_spv};
    VkShaderModule m; if (vkCreateShaderModule(g_vk.dev, &mci, NULL, &m)) return 0;
    VkComputePipelineCreateInfo pci = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, NULL, 0,
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, NULL, 0, VK_SHADER_STAGE_COMPUTE_BIT, m, "main", NULL}, g_fsr.layout, VK_NULL_HANDLE, -1};
    VkResult r = vkCreateComputePipelines(g_vk.dev, VK_NULL_HANDLE, 1, &pci, NULL, &g_fsr.pipe);
    vkDestroyShaderModule(g_vk.dev, m, NULL);
    if (r) return 0;
    g_fsr.prep = 1;
    return 1;
}

static int fsr_load(void) {
    if (g_fsr.state) return g_fsr.state > 0;
    g_fsr.state = -1;
    if (!vkCmdPushDescriptorSetKHR || !g_vk.max_push_desc) { VKRED("upscale fsr: the device has no push descriptors"); return 0; }
    const char *dir = getenv("NXRT_VK_FSR_DIR");
#if defined(_WIN32)
    wchar_t path[1024];
    if (dir && *dir) { MultiByteToWideChar(CP_UTF8, 0, dir, -1, path, 960); wcscat(path, L"\\amd_fidelityfx_loader_vk.dll"); }
    else { DWORD n = GetModuleFileNameW(NULL, path, 960); while (n && path[n - 1] != L'\\') n--; path[n] = 0; wcscat(path, L"amd_fidelityfx_loader_vk.dll"); }
    g_fsr.dll = LoadLibraryExW(path, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    const char *name = "AMD's amd_fidelityfx_loader_vk.dll";
#else
    // amd_fidelityfx_upscaler_vk.so: FSR 4.1.2 that the player built from AMD's own DLL (fsr4up-vk, MIT; the Steam Deck gets its INT8 Lite network),
    // else libamd_fidelityfx_vk.so: FSR 3.1 built from AMD's MIT sources (tools/fsr3-linux), or one the player supplies. NXRT_VK_FSR_LIB=3 skips FSR 4.
    char base[1100], path[1200]; const char *name = NULL; const char *want = getenv("NXRT_VK_FSR_LIB");
    if (dir && *dir) snprintf(base, sizeof base, "%s/", dir);
    else { ssize_t n = readlink("/proc/self/exe", base, 1000); if (n < 0) n = 0; base[n] = 0; char *slash = strrchr(base, '/'); if (slash) slash[1] = 0; else base[0] = 0; }
    g_fsr.dll = NULL;
    if (!(want && *want == '3')) {
        snprintf(path, sizeof path, "%samd_fidelityfx_upscaler_vk.so", base);
        g_fsr.dll = LoadLibraryA(path);
        if (g_fsr.dll) { g_fsr.fsr4 = 1; name = "amd_fidelityfx_upscaler_vk.so"; }
    }
    if (!g_fsr.dll) { snprintf(path, sizeof path, "%slibamd_fidelityfx_vk.so", base); g_fsr.dll = LoadLibraryA(path); name = "libamd_fidelityfx_vk.so"; }
#endif
    if (!g_fsr.dll) { VKRED("upscale fsr: %s was not found (NXRT_VK_FSR_DIR or next to the executable): the game's own enlargement is kept", name ? name : "libamd_fidelityfx_vk.so"); return 0; }
    g_fsr.create = (PfnFfxCreateContext)(void *)GetProcAddress(g_fsr.dll, "ffxCreateContext");
    g_fsr.destroy = (PfnFfxDestroyContext)(void *)GetProcAddress(g_fsr.dll, "ffxDestroyContext");
    g_fsr.dispatch = (PfnFfxDispatch)(void *)GetProcAddress(g_fsr.dll, "ffxDispatch");
    g_fsr.query = (PfnFfxQuery)(void *)GetProcAddress(g_fsr.dll, "ffxQuery");
    if (!g_fsr.create || !g_fsr.destroy || !g_fsr.dispatch || !g_fsr.query) { VKRED("upscale fsr: the AMD loader lacks its entry points"); return 0; }
    if (!up_prep_init()) return 0;
    g_fsr.state = 1;
    VKLOG("upscale fsr: %s ready%s", name, g_fsr.fsr4 ? " (FSR 4.1.2)" : "");
    return 1;
}

static int up_image(VkFormat f, uint32_t w, uint32_t h, VkImageUsageFlags usage, VkImage *img, vk_alloc *mem, VkImageView *view) {
    VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, NULL, 0, VK_IMAGE_TYPE_2D, f, {w, h, 1}, 1, 1, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                            usage, VK_SHARING_MODE_EXCLUSIVE, 0, NULL, VK_IMAGE_LAYOUT_UNDEFINED};
    if (vkCreateImage(g_vk.dev, &ci, NULL, img) != VK_SUCCESS) return 0;
    VkMemoryRequirements mr; vkGetImageMemoryRequirements(g_vk.dev, *img, &mr);
    if (vk_alloc_mem(&mr, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0, mem)) return 0;
    vkBindImageMemory(g_vk.dev, *img, mem->mem, mem->off);
    if (view) {
        VkImageViewCreateInfo vci = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, NULL, 0, *img, VK_IMAGE_VIEW_TYPE_2D, f, {0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        if (vkCreateImageView(g_vk.dev, &vci, NULL, view) != VK_SUCCESS) return 0;
    }
    return 1;
}

static struct FfxApiResource up_res(VkImage img, VkFormat f, uint32_t w, uint32_t h, uint32_t state, uint32_t usage) {
    struct FfxApiResource r = {0};
    r.resource = (void *)img;
    r.description.type = FFX_API_RESOURCE_TYPE_TEXTURE2D;
    r.description.format = f == VK_FORMAT_R16G16B16A16_SFLOAT ? FFX_API_SURFACE_FORMAT_R16G16B16A16_FLOAT : f == VK_FORMAT_R32_SFLOAT ? FFX_API_SURFACE_FORMAT_R32_FLOAT
                         : f == VK_FORMAT_R16G16_SFLOAT ? FFX_API_SURFACE_FORMAT_R16G16_FLOAT : FFX_API_SURFACE_FORMAT_R8G8B8A8_UNORM;
    r.description.width = w; r.description.height = h; r.description.depth = 1; r.description.mipCount = 1; r.description.usage = usage;
    r.state = state;
    return r;
}

// The view's images and FSR context, made for the largest sizes it can have (the whole source and the whole target: a view grows and
// shrinks during the game's split-screen transitions) and used with smaller ones through FSR's dynamic resolution. Made again only if larger.
// FSR's own messages (errors and warnings) into the log
static void fsr_message(uint32_t type, const wchar_t *message) {
    char text[512]; size_t i = 0;
    for (; message && message[i] && i < sizeof text - 1; i++) text[i] = message[i] < 128 ? (char)message[i] : '?';
    text[i] = 0;
    VKLOG("upscale fsr: AMD %s: %s", type == FFX_API_MESSAGE_TYPE_ERROR ? "error" : "warning", text);
}

static up_fsr_view *fsr_view(int v, uint32_t w, uint32_t h, uint32_t ow, uint32_t oh, int with_fsr) {
    up_fsr_view *u = &g_fsr.v[v];
    if (u->made && u->w >= w && u->h >= h && u->ow >= ow && u->oh >= oh) return u;
    if (u->made) {
        vkfg_wait_gpu();
        if (u->ctx) g_fsr.destroy(&u->ctx, NULL);
        else if (vk_dlss_ready()) { void vk_dlss_release(uint32_t view); vk_dlss_release((uint32_t)v); }
        for (int i = 0; i < 4; i++) { if (u->view[i]) vkDestroyImageView(g_vk.dev, u->view[i], NULL); if (u->img[i]) vkDestroyImage(g_vk.dev, u->img[i], NULL); vk_free_mem(&u->mem[i]); }
        memset(u, 0, sizeof *u);
    }
    const VkImageUsageFlags in = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (!up_image(VK_FORMAT_R16G16B16A16_SFLOAT, w, h, in, &u->img[UP_COLOR], &u->mem[UP_COLOR], &u->view[UP_COLOR]) ||
        !up_image(VK_FORMAT_R32_SFLOAT, w, h, in, &u->img[UP_DEPTH], &u->mem[UP_DEPTH], &u->view[UP_DEPTH]) ||
        !up_image(VK_FORMAT_R16G16_SFLOAT, w, h, in, &u->img[UP_MOTION], &u->mem[UP_MOTION], &u->view[UP_MOTION]) ||
        !up_image(VK_FORMAT_R8G8B8A8_UNORM, ow, oh, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, &u->img[UP_OUT], &u->mem[UP_OUT], &u->view[UP_OUT])) {
        VKRED("upscale fsr: its images could not be made"); g_fsr.state = -1; return NULL;
    }
    VkCommandBuffer cb = vk_once_begin();
    for (int i = 0; i < 4; i++)
        vk_image_barrier(cb, u->img[i], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, i == UP_OUT ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                         VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
    if (vk_once_end(cb)) { g_fsr.state = -1; return NULL; }
    u->w = w; u->h = h; u->ow = ow; u->oh = oh; u->made = 1;
    if (!with_fsr) { VKLOG("upscale dlss: view %d, up to %ux%u -> %ux%u", v, w, h, ow, oh); return u; }
// The Linux library is FSR 3.1 from the SDK 1.1.4, whose Vulkan backend description has the type 2.4 calls _DEPRECATED (same layout)
#if defined(_WIN32)
    struct ffxCreateBackendVKDesc backend = {{FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_VK, NULL}, {g_vk.dev, g_vk.pd, vkGetDeviceProcAddr}};
#else
    struct ffxCreateBackendVKDesc backend = {{g_fsr.fsr4 ? FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_VK : FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_VK_DEPRECATED, NULL}, {g_vk.dev, g_vk.pd, vkGetDeviceProcAddr}};
#endif
    struct ffxOverrideVersion fsr4_version = {{FFX_API_DESC_TYPE_OVERRIDE_VERSION, NULL}, 0xf5a5ca1e01001002ull};   // fsr4up-vk's only provider: 4.1.2
    if (g_fsr.fsr4) backend.header.pNext = &fsr4_version.header;
    struct ffxCreateContextDescUpscale desc = {{FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE, &backend.header}};
    desc.flags = FFX_UPSCALE_ENABLE_DEPTH_INVERTED | FFX_UPSCALE_ENABLE_DEPTH_INFINITE | FFX_UPSCALE_ENABLE_AUTO_EXPOSURE | FFX_UPSCALE_ENABLE_DYNAMIC_RESOLUTION;
    desc.maxRenderSize = (struct FfxApiDimensions2D){w, h}; desc.maxUpscaleSize = (struct FfxApiDimensions2D){ow, oh};
    desc.fpMessage = fsr_message;
    ffxReturnCode_t r = g_fsr.create(&u->ctx, &desc.header, NULL);
    if (r != FFX_API_RETURN_OK) { VKRED("upscale fsr: no FSR context (%d) for %ux%u -> %ux%u", (int)r, w, h, ow, oh); g_fsr.state = -1; return NULL; }
    struct ffxQueryGetProviderVersion pv = {{FFX_API_QUERY_DESC_TYPE_GET_PROVIDER_VERSION, NULL}};
    g_fsr.query(&u->ctx, &pv.header);
    VKLOG("upscale fsr: view %d, %ux%u -> %ux%u, provider %s", v, w, h, ow, oh, pv.versionName ? pv.versionName : "?");
    u->w = w; u->h = h; u->ow = ow; u->oh = oh; u->made = 1;
    return u;
}

// The depth aspect of the game's depth buffer. The view belongs to the image and goes with it: a view kept here and recognised by its VkImage
// handle outlived the image when a split screen started or ended, and the driver gives a new image the handle of a freed one.
static VkImageView fsr_depth_view(vkt_image *d) {
    return vkt_view_raw_(d, d->fi->vk, VK_IMAGE_VIEW_TYPE_2D, 0, 1, 0, 1, VK_IMAGE_ASPECT_DEPTH_BIT, NULL);
}

// One view through FSR or DLSS: source (sx0, sy0, sw, sh) of the source colour into (x0, y0, w, h) of the pass's target. 1: done
static int fsr_view_upscale(int v, vkt_image *source, int32_t sx0, int32_t sy0, uint32_t sw, uint32_t sh, vkt_image *target, int32_t x0, int32_t y0, uint32_t w, uint32_t h, int dlss) {
    up_camera *c = &g_up_cam[v];
    up_view_state *view = &g_up_view[v];
    const int32_t rect[9] = {sx0, sy0, (int32_t)sw, (int32_t)sh, x0, y0, (int32_t)w, (int32_t)h, dlss};
    int ready = up_view_ready(view, g_up_frame, rect);
    int previous = view->rendered;
    view->rendered = 0; // only a successful dispatch can seed the next frame
    const float *jitter = previous ? g_up_jitter : (const float[2]){0, 0};
    vkt_image *current_depth = c->have && c->frame == g_up_frame ? c->depth : NULL;
    {   // why a view is not upscaled is said once per reason (a player's log shows it)
        const char *why = !(dlss ? up_prep_init() && vk_dlss_ready() : fsr_load()) ? (dlss ? "the DLSS module or the depth/motion pass is not ready" : "the FSR library is not loaded")
                        : (sw < 128 || sh < 128) ? "the view is too small yet (a split screen opening): linear scaling"
                        : (!c->have || c->frame != g_up_frame) ? "no current camera for this view" : !c->depth ? "no depth image for this view"
                        : source->fi->vk != VK_FORMAT_R16G16B16A16_SFLOAT ? "the game's colour is not RGBA16F"
                        : (c->depth->w < source->w || c->depth->h < source->h) ? "the depth is smaller than the colour"
                        : ((c->depth->w != source->w || c->depth->h != source->h) && (c->vx < 0 || c->vy < 0 || c->vx + (int32_t)sw > (int32_t)c->depth->w || c->vy + (int32_t)sh > (int32_t)c->depth->h)) ? "the view lies outside the larger depth buffer" : NULL;
        static const char *last[2]; static int count[2];
        if (why) { if (last[v & 1] != why && count[v & 1]++ < 6) VKLOG("upscale %s: view %d not upscaled: %s (colour %ux%u, depth %ux%u)", dlss ? "dlss" : "fsr", v, why, source->w, source->h, current_depth ? current_depth->w : 0, current_depth ? current_depth->h : 0); last[v & 1] = why; return 0; }
    }
    {   // A view whose size changes from one picture to the next (the split screen's divider sliding open: 128, 133, 140, 149 ... pixels wide)
        // uses linear scaling until its rectangle has stayed the same for ten consecutive intervals. The upscaler is made for one size:
        // DLSS through NGX waits for the device to be idle, releases its feature and makes it again at each new size, and doing that every
        // picture while the game's other threads submit work ended in a submission that never completed (bug report d7448f58, RTX 5080, Linux).
        static int said[2];
        int k2 = v & 1;
        if (!ready) {
            if (said[k2]++ < 3) VKLOG("upscale %s: view %d not upscaled: waiting for a stable view (%ux%u -> %ux%u): linear scaling", dlss ? "dlss" : "fsr", v, sw, sh, w, h);
            return 0;
        }
    }
    up_fsr_view *u = fsr_view(v, source->w, source->h, target->w, target->h, !dlss);
    if (!u) return 0;
    VkImageView dview = fsr_depth_view(c->depth);
    if (!dview) return 0;
    float k[16]; int history = previous && up_reprojection(c, k);
    if (!history) { static const float id[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}; memcpy(k, id, sizeof k); }
    VkCommandBuffer cb = vks_cb();
    barrier_all(cb);
    // colour: the view's part of the source
    vk_image_barrier(cb, u->img[UP_COLOR], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkImageLayout ls = xfer_in(cb, source, 0);
    VkImageCopy cp = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {sx0, sy0, 0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {sw, sh, 1}};
    vkCmdCopyImage(cb, source->img, ls, u->img[UP_COLOR], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cp);
    xfer_out(cb, source, ls);
    vk_image_barrier(cb, u->img[UP_COLOR], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                     VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
    // depth and motion: upscale_prep.comp
    vkt_image *d = c->depth;
    VkImageLayout dread = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    if (d->rest != VK_IMAGE_LAYOUT_GENERAL)
        vk_image_barrier(cb, d->img, d->aspect, d->rest, dread, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT,
                         VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);
    else dread = VK_IMAGE_LAYOUT_GENERAL;
    for (int i = UP_DEPTH; i <= UP_MOTION; i++)
        vk_image_barrier(cb, u->img[i], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                         VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, g_fsr.pipe);
    VkDescriptorImageInfo ii[3] = {{VK_NULL_HANDLE, dview, dread}, {VK_NULL_HANDLE, u->view[UP_DEPTH], VK_IMAGE_LAYOUT_GENERAL}, {VK_NULL_HANDLE, u->view[UP_MOTION], VK_IMAGE_LAYOUT_GENERAL}};
    VkWriteDescriptorSet wr[3];
    for (uint32_t i = 0; i < 3; i++) wr[i] = (VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, NULL, VK_NULL_HANDLE, i, 0, 1,
                                                                    i ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &ii[i], NULL, NULL};
    vkCmdPushDescriptorSetKHR(cb, VK_PIPELINE_BIND_POINT_COMPUTE, g_fsr.layout, 0, 3, wr);
    int same_depth = d->w == source->w && d->h == source->h;   // else the depth buffer is shared and larger: the view's place in it is where its scene was drawn
    struct { float k[16]; int32_t origin[2], extent[2]; float jitter[4]; } pc = {{0}, {same_depth ? sx0 : c->vx, same_depth ? sy0 : c->vy}, {(int32_t)sw, (int32_t)sh}, {jitter[0], jitter[1], 0, 0}};
    memcpy(pc.k, k, sizeof pc.k);
    vkCmdPushConstants(cb, g_fsr.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof pc, &pc);
    // (checkpoints: a lost device's report names these passes instead of the game's last dispatch before them)
    vk_checkpoint(cb, 'c', "upscale: depth and motion", (sw + 7) / 8, (sh + 7) / 8, 1, 0);
    vkCmdDispatch(cb, (sw + 7) / 8, (sh + 7) / 8, 1);
    if (dread != VK_IMAGE_LAYOUT_GENERAL)
        vk_image_barrier(cb, d->img, d->aspect, dread, d->rest, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                         VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT);
    for (int i = UP_DEPTH; i <= UP_MOTION; i++)
        vk_image_barrier(cb, u->img[i], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                         VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
    // frame generation: this view's depth and motion into the texture of the picture in the making (vk_fsrfg.c)
    if (vkfg_active()) vkfg_frame_part(cb, v, u->img[UP_DEPTH], u->img[UP_MOTION], sw, sh, jitter, 2.0f * atanf(1.0f / c->y_scale), !history);
    vk_checkpoint(cb, 'c', dlss ? "upscale: DLSS" : "upscale: FSR", sw, sh, 1, 0);
    // FSR and DLSS record with the driver's own entry points: what the deferral ring holds goes into cb first
    vkd_drain();
    uint64_t now = now_ns();
    uint32_t dw = w, dh = h;   // what the upscaler writes; then scaled into (w, h) if smaller
    if (dlss) {
        // DLSS has no dynamic resolution here: its output must be the render size times a mode's exact factor (ultra performance 3,
        // performance 2, balanced 1.724, quality 1.5, DLAA 1). The largest that fits the viewport; the rest is a linear scale.
        static const float factors[] = {3.0f, 2.0f, 1.7241f, 1.5f, 1.0f};
        for (int i = 0; i < 5; i++) {
            uint32_t fw = (uint32_t)((float)sw * factors[i] + 0.5f), fh = (uint32_t)((float)sh * factors[i] + 0.5f);
            if (fw <= w && fh <= h) { dw = fw; dh = fh; break; }
            if (i == 4) { dw = sw; dh = sh; }
        }
        static uint32_t frame;
        liftoff_dlss_frame f = {(uint32_t)v, frame++, cb,
            {u->img[UP_COLOR], u->view[UP_COLOR], u->mem[UP_COLOR].mem, VK_FORMAT_R16G16B16A16_SFLOAT, u->w, u->h, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT},
            {u->img[UP_DEPTH], u->view[UP_DEPTH], u->mem[UP_DEPTH].mem, VK_FORMAT_R32_SFLOAT, u->w, u->h, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT},
            {u->img[UP_MOTION], u->view[UP_MOTION], u->mem[UP_MOTION].mem, VK_FORMAT_R16G16_SFLOAT, u->w, u->h, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT},
            {u->img[UP_OUT], u->view[UP_OUT], u->mem[UP_OUT].mem, VK_FORMAT_R8G8B8A8_UNORM, u->ow, u->oh, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT},
            sw, sh, dw, dh, jitter[0], jitter[1], 1, 1, !history, 1, 10.0f, 1e8f, 2.0f * atanf(1.0f / c->y_scale), 0};
        int r = vk_dlss_upscale(&f);
        if (r) { static int said; if (said++ < 4) VKRED("upscale dlss: view %d failed (%d)", v, r); return 0; }
        u->last_ns = now;
    } else {
    struct ffxDispatchDescUpscale dd = {{FFX_API_DISPATCH_DESC_TYPE_UPSCALE, NULL}};
    dd.commandList = (void *)cb;
    dd.color = up_res(u->img[UP_COLOR], VK_FORMAT_R16G16B16A16_SFLOAT, u->w, u->h, FFX_API_RESOURCE_STATE_COMPUTE_READ, FFX_API_RESOURCE_USAGE_READ_ONLY);
    dd.depth = up_res(u->img[UP_DEPTH], VK_FORMAT_R32_SFLOAT, u->w, u->h, FFX_API_RESOURCE_STATE_COMPUTE_READ, FFX_API_RESOURCE_USAGE_READ_ONLY);
    dd.motionVectors = up_res(u->img[UP_MOTION], VK_FORMAT_R16G16_SFLOAT, u->w, u->h, FFX_API_RESOURCE_STATE_COMPUTE_READ, FFX_API_RESOURCE_USAGE_READ_ONLY);
    dd.output = up_res(u->img[UP_OUT], VK_FORMAT_R8G8B8A8_UNORM, u->ow, u->oh, FFX_API_RESOURCE_STATE_UNORDERED_ACCESS, FFX_API_RESOURCE_USAGE_UAV);
    dd.jitterOffset = (struct FfxApiFloatCoords2D){jitter[0], jitter[1]};
    dd.motionVectorScale = (struct FfxApiFloatCoords2D){1, 1};
    dd.renderSize = (struct FfxApiDimensions2D){sw, sh};
    dd.upscaleSize = (struct FfxApiDimensions2D){w, h};
    // FSR's sharpening (0.3) flattened the picture against the game's own (contrast -9 %, a little less red: measured on the co-op route), so it is off;
    // NXRT_VK_FSR_SHARP=<0..100> gives it back at that percentage
    { const char *sh = getenv("NXRT_VK_FSR_SHARP"); dd.enableSharpening = sh && atoi(sh) > 0; dd.sharpness = sh ? (float)atoi(sh) / 100.0f : 0.0f; }
    dd.frameTimeDelta = history && u->last_ns ? (float)((now - u->last_ns) / 1e6) : 16.7f;
    if (dd.frameTimeDelta <= 0 || dd.frameTimeDelta > 200) dd.frameTimeDelta = 16.7f;
    dd.preExposure = 1.0f;
    dd.reset = !history;
    dd.cameraNear = 10.0f; dd.cameraFar = 1e8f;
    dd.cameraFovAngleVertical = 2.0f * atanf(1.0f / c->y_scale);
    dd.viewSpaceToMetersFactor = 0.01f;   // Unreal units: centimetres
    dd.flags = 0;
    u->last_ns = now;
    ffxReturnCode_t r = g_fsr.dispatch(&u->ctx, &dd.header);
    if (r != FFX_API_RETURN_OK) { VKRED("upscale fsr: dispatch failed (%d): the game's own enlargement from now on", (int)r); g_fsr.state = -1; return 0; }
    }
    if (!previous) {
        static unsigned resumed[2];
        if (resumed[v]++ < 12)
            VKLOG("upscale %s: view %d started with fresh history at frame %llu (%ux%u -> %ux%u)",
                  dlss ? "dlss" : "fsr", v, (unsigned long long)g_up_frame, sw, sh, w, h);
    }
    view->rendered = 1;
    vk_checkpoint(cb, 'c', "upscale: result", w, h, 1, 0);
    // the result into the view's viewport
    vk_image_barrier(cb, u->img[UP_OUT], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                     VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    VkImageLayout ld = xfer_in(cb, target, 1);
    VkImageBlit bl = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{0, 0, 0}, {(int32_t)dw, (int32_t)dh, 1}},
                      {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{x0, y0, 0}, {x0 + (int32_t)w, y0 + (int32_t)h, 1}}};
    vkCmdBlitImage(cb, u->img[UP_OUT], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, target->img, ld, 1, &bl, dw == w && dh == h ? VK_FILTER_NEAREST : VK_FILTER_LINEAR);
    xfer_out(cb, target, ld);
    vk_image_barrier(cb, u->img[UP_OUT], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
                     VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_WRITE_BIT);
    // frame generation: the target as it is now (the views, not yet the HUD) for the interpolation to tell the HUD from the picture
    if (vkfg_active()) { VkImageLayout lh = xfer_in(cb, target, 0); vkfg_frame_hudless(cb, target->img, lh, target->w, target->h, target->fi->vk); xfer_out(cb, target, lh); }
    g_last_pipe = VK_NULL_HANDLE; ds_forget();   // FSR / DLSS bound pipelines and sets of their own
    return 1;
}
#else
static int fsr_view_upscale(int v, vkt_image *source, int32_t sx0, int32_t sy0, uint32_t sw, uint32_t sh, vkt_image *target, int32_t x0, int32_t y0, uint32_t w, uint32_t h, int dlss) {
    (void)dlss; (void)v; (void)source; (void)sx0; (void)sy0; (void)sw; (void)sh; (void)target; (void)x0; (void)y0; (void)w; (void)h;
    static int said; if (!said++) VKRED("upscale fsr: not available on this platform yet: the game's own enlargement is kept");
    return 0;
}
#endif

// 1: the draw was handled here (skipped, or replaced); vp is the Vulkan viewport the draw would use
static int upscale_draw(const vks_shader *ps, VkViewport vp) {
    if (!ps || !upscale_mode()) return 0;
    uint64_t key = vkf_key(ps->key);
    static int said1, said2;
    if (key == UPSCALE_STEP1) {
        vkt_image *source = upscale_bound_texture(ps);
        if (!source || source->samples != VK_SAMPLE_COUNT_1_BIT || (source->aspect & ~VK_IMAGE_ASPECT_COLOR_BIT)) {
            if (!said1++) VKLOG("upscale: the game's enlargement step 1 was seen but its texture is not usable (%s)", source ? "multisampled or not colour" : "none bound");
            return 0;
        }
        if (!said1++) VKLOG("upscale: the game's enlargement step 1 seen, source %ux%u", source->w, source->h);
        g_upscale_source = source;
        return 1;
    }
    if (key != UPSCALE_STEP2 || !g_upscale_source || !P.ci[0] || P.ci[0] == g_upscale_source) {
        if (key == UPSCALE_STEP2 && !said2++) VKLOG("upscale: the game's enlargement step 2 seen without a usable step 1 (source %s, target %s)", g_upscale_source ? "set" : "none", P.ci[0] ? "set" : "none");
        return 0;
    }
    vkt_image *source = g_upscale_source, *target = P.ci[0];
    g_upscale_source = NULL;
    // The view's share of the output, and the same share of the source (views side by side, as the game lays them out)
    float x0 = vp.x, y0 = vp.height < 0 ? vp.y + vp.height : vp.y, w = vp.width, h = vp.height < 0 ? -vp.height : vp.height;
    if (w <= 0 || h <= 0 || x0 < 0 || y0 < 0 || x0 + w > (float)P.w || y0 + h > (float)P.h) {
        static int said3; if (!said3++) VKLOG("upscale: the view %.0f,%.0f %.0fx%.0f does not fit the pass %ux%u: the game's own enlargement is replaced by a plain one", x0, y0, w, h, P.w, P.h);
        return 0;
    }
    int32_t sx0 = (int32_t)(x0 / (float)P.w * (float)source->w + 0.5f), sx1 = (int32_t)((x0 + w) / (float)P.w * (float)source->w + 0.5f);
    int32_t sy0 = (int32_t)(y0 / (float)P.h * (float)source->h + 0.5f), sy1 = (int32_t)((y0 + h) / (float)P.h * (float)source->h + 0.5f);
    PASS_END();
    if (upscale_mode() >= UPSCALE_FSR &&
        fsr_view_upscale(x0 > 0.5f, source, sx0, sy0, (uint32_t)(sx1 - sx0), (uint32_t)(sy1 - sy0), target, (int32_t)x0, (int32_t)y0, (uint32_t)w, (uint32_t)h,
                         upscale_mode() == UPSCALE_DLSS)) {
        target->content = 1;
        if (!g_upscale_done++) VKLOG("upscale: first view through %s, %dx%d -> %.0fx%.0f", upscale_mode() == UPSCALE_DLSS ? "DLSS" : "FSR", sx1 - sx0, sy1 - sy0, w, h);
        return 1;
    }
    VkCommandBuffer cb = vks_cb();
    barrier_all(cb);
    VkImageLayout ls = xfer_in(cb, source, 0), ld = xfer_in(cb, target, 1);
    VkImageBlit r = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{sx0, sy0, 0}, {sx1, sy1, 1}},
                     {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{(int32_t)x0, (int32_t)y0, 0}, {(int32_t)(x0 + w), (int32_t)(y0 + h), 1}}};
    vkCmdBlitImage(cb, source->img, ls, target->img, ld, 1, &r, VK_FILTER_LINEAR);
    xfer_out(cb, target, ld);
    xfer_out(cb, source, ls);
    target->content = 1;
    if (!g_upscale_done++) VKLOG("upscale: first view enlarged by the runtime, %dx%d of %ux%u -> %.0fx%.0f at %.0f,%.0f of %ux%u",
                                 sx1 - sx0, sy1 - sy0, source->w, source->h, w, h, x0, y0, P.w, P.h);
    return 1;
}
