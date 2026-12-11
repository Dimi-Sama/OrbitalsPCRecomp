// The optional DLSS module (liftoff_dlss.dll, MIT, tools/dlss): loaded when NXRT_VK_UPSCALE=dlss and the module is present, before the
// Vulkan instance, since NVIDIA's layer creates the instance and the device with what DLSS needs. Everything NVIDIA's stays in the module;
// this side only calls the functions of liftoff_dlss.h. NXRT_VK_DLSS_DIR: the folder with the module and NVIDIA's DLLs (default: next to
// the executable).
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "vk_internal.h"
#include "liftoff_dlss.h"

int vkf_use_loader(PFN_vkGetInstanceProcAddr gipa);

static const liftoff_dlss_api *g_dlss;
static int g_dlss_ok;

static void dlss_log(const char *line) { VKLOG("dlss: %s", line); }

int vk_dlss_wanted(void) {
    static int w = -1;
    if (w < 0) { const char *e = getenv("NXRT_VK_UPSCALE"); w = e && !strcmp(e, "dlss"); }
    return w;
}

// Before vkf_load_global: 1 when the instance will be made through the module
int vk_dlss_pre_instance(void) {
#ifdef _WIN32
    if (!vk_dlss_wanted()) return 0;
    char dir[1024]; const char *e = getenv("NXRT_VK_DLSS_DIR");
    if (e && *e) snprintf(dir, sizeof dir, "%s", e);
    else { DWORD n = GetModuleFileNameA(NULL, dir, sizeof dir - 32); while (n && dir[n - 1] != '\\') n--; dir[n ? n - 1 : 0] = 0; }
    char path[1100]; snprintf(path, sizeof path, "%s\\liftoff_dlss.dll", dir);
    HMODULE m = LoadLibraryExA(path, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!m) { VKLOG("dlss: no liftoff_dlss.dll in %s: DLSS is off", dir); return 0; }
    liftoff_dlss_get_fn get = (liftoff_dlss_get_fn)(void *)GetProcAddress(m, LIFTOFF_DLSS_EXPORT);
    const liftoff_dlss_api *api = get ? get() : NULL;
    if (!api || api->abi != LIFTOFF_DLSS_ABI) { VKRED("dlss: liftoff_dlss.dll does not match this runtime (ABI %u, %u wanted)", api ? api->abi : 0, LIFTOFF_DLSS_ABI); return 0; }
    PFN_vkGetInstanceProcAddr gipa = api->load(dir, dlss_log);
    if (!gipa || vkf_use_loader(gipa)) { VKLOG("dlss: NVIDIA's libraries could not be loaded: DLSS is off"); return 0; }
    g_dlss = api;
    VKLOG("dlss: %s, instance and device through NVIDIA's layer", api->version());
    return 1;
#else
    return 0;
#endif
}

void vk_dlss_post_device(void) {
    if (!g_dlss) return;
    g_dlss_ok = g_dlss->device(g_vk.inst, g_vk.pd, g_vk.dev, g_vk.qfam, 0);
    VKLOG("dlss: %s on this device", g_dlss_ok ? "ready" : "not available");
}

int vk_dlss_ready(void) { return g_dlss_ok; }
int vk_dlss_upscale(const liftoff_dlss_frame *f) { return g_dlss_ok ? g_dlss->upscale(f) : -1; }
void vk_dlss_release(uint32_t view) { if (g_dlss_ok) g_dlss->release(view); }
