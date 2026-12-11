// The game's enlargement of each view to the output, taken over by the runtime: the place where a temporal upscaler (FSR, DLSS) goes.
// Orbitals enlarges each view in two full-screen draws after its tonemap and FXAA: UPSCALE_STEP1 (the view, 800x452 for two views at
// scene_resolution=540, into a 480x540 intermediate) then UPSCALE_STEP2 (the intermediate into the 1920x1080 output, at the view's
// viewport). With NXRT_VK_UPSCALE set, the first draw only notes its source and the second is replaced by the runtime's own step.
// NXRT_VK_UPSCALE=blit: one linear blit from the view's part of the source into the view's viewport (checks the hook: the picture
// should look the same as the game's, give or take the filter).
#define UPSCALE_STEP1 0x2f85c99f9ad2ed4dull
#define UPSCALE_STEP2 0x4c0eb1fff8a74f4eull
enum { UPSCALE_OFF, UPSCALE_BLIT };

static VkImageLayout xfer_in(VkCommandBuffer cb, vkt_image *im, int dst);
static void xfer_out(VkCommandBuffer cb, vkt_image *im, VkImageLayout l);

static int upscale_mode(void) {
    static int mode = -1;
    if (mode < 0) {
        const char *e = getenv("NXRT_VK_UPSCALE");
        mode = e && !strcmp(e, "blit") ? UPSCALE_BLIT : UPSCALE_OFF;
        if (mode) VKLOG("upscale: the game's view enlargement replaced (%s)", e);
    }
    return mode;
}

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

// 1: the draw was handled here (skipped, or replaced); vp is the Vulkan viewport the draw would use
static int upscale_draw(const vks_shader *ps, VkViewport vp) {
    if (!ps || !upscale_mode()) return 0;
    uint64_t key = vkf_key(ps->key);
    if (key == UPSCALE_STEP1) {
        vkt_image *source = upscale_bound_texture(ps);
        if (!source || source->samples != VK_SAMPLE_COUNT_1_BIT || (source->aspect & ~VK_IMAGE_ASPECT_COLOR_BIT)) return 0;
        g_upscale_source = source;
        return 1;
    }
    if (key != UPSCALE_STEP2 || !g_upscale_source || !P.ci[0] || P.ci[0] == g_upscale_source) return 0;
    vkt_image *source = g_upscale_source, *target = P.ci[0];
    g_upscale_source = NULL;
    // The view's share of the output, and the same share of the source (views side by side, as the game lays them out)
    float x0 = vp.x, y0 = vp.height < 0 ? vp.y + vp.height : vp.y, w = vp.width, h = vp.height < 0 ? -vp.height : vp.height;
    if (w <= 0 || h <= 0 || x0 < 0 || y0 < 0 || x0 + w > (float)P.w || y0 + h > (float)P.h) return 0;
    int32_t sx0 = (int32_t)(x0 / (float)P.w * (float)source->w + 0.5f), sx1 = (int32_t)((x0 + w) / (float)P.w * (float)source->w + 0.5f);
    int32_t sy0 = (int32_t)(y0 / (float)P.h * (float)source->h + 0.5f), sy1 = (int32_t)((y0 + h) / (float)P.h * (float)source->h + 0.5f);
    PASS_END();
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
