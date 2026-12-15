// The optional DLSS module (liftoff_dlss.dll, MIT, tools/dlss): loaded when NXRT_VK_UPSCALE=dlss and the module is present, before the
// Vulkan instance, since NVIDIA's layer creates the instance and the device with what DLSS needs. Everything NVIDIA's stays in the module;
// this side only calls the functions of liftoff_dlss.h. NXRT_VK_DLSS_DIR: the folder with the module and NVIDIA's DLLs (default: next to
// the executable).
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#ifndef _WIN32
#include <unistd.h>
#endif
#include "vk_internal.h"
#include "liftoff_dlss.h"

int vkf_use_loader(PFN_vkGetInstanceProcAddr gipa);

static const liftoff_dlss_api *g_dlss;
static int g_dlss_ok;
static liftoff_dlss_fg_available_fn g_fgn_available;   // the Linux module: DLSS-G through NGX, presented by vk_fgn.c
static liftoff_dlss_fg_evaluate_fn g_fgn_evaluate;

static void dlss_log(const char *line) { VKLOG("dlss: %s", line); }

int vk_dlss_wanted(void) {
    static int w = -1;
    if (w < 0) { const char *e = getenv("NXRT_VK_UPSCALE"), *g = getenv("NXRT_VK_FG"); w = (e && !strcmp(e, "dlss")) || (g && !strcmp(g, "dlss")); }   // DLSS-G needs the module's instance too
    return w;
}

// The instance and device extensions the module asks for on top of the runtime's own (NVIDIA's NGX on Linux: push descriptors, buffer device
// address, VK_NVX_binary_import, VK_NVX_image_view_handle; Streamline on Windows adds them through its layer and asks for none)
static const char *const *g_x_inst, *const *g_x_dev;
static uint32_t g_nx_inst, g_nx_dev;
uint32_t vk_dlss_extra_exts(int device, const char *const **out) {
    if (!g_dlss) { *out = NULL; return 0; }
    *out = device ? g_x_dev : g_x_inst;
    return device ? g_nx_dev : g_nx_inst;
}

// Before vkf_load_global: 1 when the instance will be made through the module
int vk_dlss_pre_instance(void) {
    if (!vk_dlss_wanted()) return 0;
    char dir[1024]; const char *e = getenv("NXRT_VK_DLSS_DIR");
#ifdef _WIN32
    const char *file = "liftoff_dlss.dll", sep = '\\';
    if (e && *e) snprintf(dir, sizeof dir, "%s", e);
    else { DWORD n = GetModuleFileNameA(NULL, dir, sizeof dir - 32); while (n && dir[n - 1] != '\\') n--; dir[n ? n - 1 : 0] = 0; }
#else
    const char *file = "liftoff_dlss.so", sep = '/';
    if (e && *e) snprintf(dir, sizeof dir, "%s", e);
    else { ssize_t n = readlink("/proc/self/exe", dir, sizeof dir - 32); if (n < 0) n = 0; dir[n] = 0; char *slash = strrchr(dir, '/'); if (slash) *slash = 0; else dir[0] = 0; }
#endif
    char path[1100]; snprintf(path, sizeof path, "%s%c%s", dir, sep, file);
#ifdef _WIN32
    HMODULE m = LoadLibraryExA(path, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
#else
    HMODULE m = LoadLibraryA(path);
#endif
    if (!m) { VKLOG("dlss: no %s in %s: DLSS is off", file, dir); return 0; }
    liftoff_dlss_get_fn get = (liftoff_dlss_get_fn)(void *)GetProcAddress(m, LIFTOFF_DLSS_EXPORT);
    const liftoff_dlss_api *api = get ? get() : NULL;
    if (!api || api->abi != LIFTOFF_DLSS_ABI) { VKRED("dlss: %s does not match this runtime (ABI %u, %u wanted)", file, api ? api->abi : 0, LIFTOFF_DLSS_ABI); return 0; }
    PFN_vkGetInstanceProcAddr gipa = api->load(dir, dlss_log);
    if (!gipa || vkf_use_loader(gipa)) { VKLOG("dlss: NVIDIA's libraries could not be loaded: DLSS is off"); return 0; }
    liftoff_dlss_extensions_fn ext = (liftoff_dlss_extensions_fn)(void *)GetProcAddress(m, LIFTOFF_DLSS_EXTENSIONS_EXPORT);
    if (ext) ext(&g_x_inst, &g_nx_inst, &g_x_dev, &g_nx_dev);
    g_fgn_available = (liftoff_dlss_fg_available_fn)(void *)GetProcAddress(m, LIFTOFF_DLSS_FG_AVAILABLE_EXPORT);
    g_fgn_evaluate = (liftoff_dlss_fg_evaluate_fn)(void *)GetProcAddress(m, LIFTOFF_DLSS_FG_EVALUATE_EXPORT);
    g_dlss = api;
    VKLOG("dlss: %s, %s", api->version(), ext ? "extra extensions from the module" : "instance and device through NVIDIA's layer");
    return 1;
}

void vk_dlss_post_device(void) {
    if (!g_dlss) return;
    g_dlss_ok = g_dlss->device(g_vk.inst, g_vk.pd, g_vk.dev, g_vk.qfam, 0);
    VKLOG("dlss: %s on this device", g_dlss_ok ? "ready" : "not available");
}

int vk_dlss_ready(void) { return g_dlss_ok; }
int vk_dlss_fg_ready(void) { return g_dlss_ok && g_dlss->fg_ready && g_dlss->fg_ready(); }
int vk_dlss_fg_prepare(const liftoff_dlss_fg *f) { return vk_dlss_fg_ready() ? g_dlss->fg_prepare(f) : -1; }
void vk_dlss_fg_done(uint32_t frame) { if (vk_dlss_fg_ready()) g_dlss->fg_present_done(frame); }
int vk_dlss_upscale(const liftoff_dlss_frame *f) { return g_dlss_ok ? g_dlss->upscale(f) : -1; }
void vk_dlss_release(uint32_t view) { if (g_dlss_ok) g_dlss->release(view); }
int vk_dlss_fgn_available(void) { return g_dlss_ok && g_fgn_available && g_fgn_evaluate && g_fgn_available(); }
int vk_dlss_fgn_evaluate(const liftoff_dlss_fg_eval *e) { return vk_dlss_fgn_available() ? g_fgn_evaluate(e) : -1; }
