// Run-time loading of the Vulkan entry points (vk_fn.h). Written from the Vulkan specification's "Command Function Pointers" chapter.
#include "vk_fn.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdio.h>

#define VKF_DEF(n) VKF_HIDDEN PFN_##n n;
VKF_GLOBAL(VKF_DEF)
VKF_INSTANCE(VKF_DEF)
VKF_INSTANCE_OPT(VKF_DEF)
VKF_DEVICE(VKF_DEF)
VKF_DEVICE_OPT(VKF_DEF)
VKF_HIDDEN PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr;
#undef VKF_DEF

static HMODULE g_lib;

int vkf_load_global(void) {
    if (vkGetInstanceProcAddr) return 0;
#ifdef _WIN32
    if (!g_lib) g_lib = LoadLibraryW(L"vulkan-1.dll");
#else
    if (!g_lib) g_lib = LoadLibraryA("libvulkan.so.1");
    if (!g_lib) g_lib = LoadLibraryA("libvulkan.so");
#endif
    if (!g_lib) return -1;
    vkGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)(void (*)(void))GetProcAddress(g_lib, "vkGetInstanceProcAddr");
    if (!vkGetInstanceProcAddr) return -1;
#define L(n) n = (PFN_##n)vkGetInstanceProcAddr(NULL, #n);
    VKF_GLOBAL(L)
#undef L
    return vkCreateInstance && vkEnumerateInstanceExtensionProperties ? 0 : -1;
}

// The instance and the device created through another vkGetInstanceProcAddr (the DLSS module's: NVIDIA's layer adds what DLSS needs).
// Before vkf_load_global; the Vulkan loader is still loaded, the other one forwards to it.
int vkf_use_loader(PFN_vkGetInstanceProcAddr gipa) {
    if (!gipa) return -1;
    vkGetInstanceProcAddr = gipa;
#define L(n) n = (PFN_##n)vkGetInstanceProcAddr(NULL, #n);
    VKF_GLOBAL(L)
#undef L
    return vkCreateInstance && vkEnumerateInstanceExtensionProperties ? 0 : -1;
}

int vkf_load_instance(VkInstance inst) {
    int missing = 0;
#define L(n) if (!(n = (PFN_##n)vkGetInstanceProcAddr(inst, #n))) { fprintf(stderr, "vulkan: no %s\n", #n); missing++; }
    VKF_INSTANCE(L)
#undef L
#define O(n) n = (PFN_##n)vkGetInstanceProcAddr(inst, #n);
    VKF_INSTANCE_OPT(O)
#undef O
    return missing ? -1 : 0;
}


// research/xperf-phase4 pass_barrier=2: every command that reads or writes memory outside a render pass (copies, fills, updates, clears, blits,
// resolves, dispatches, barriers of other sites) marks the recording thread "worked since the last pass" (vkf_worked). pass_begin then emits its
// full barrier only when that flag is up (or the command buffer changed, or the game's own nvnCommandBufferBarrier came): two passes with nothing
// in between need no barrier of their own. State setting, draws, queries and timestamps do not mark
_Thread_local int vkf_worked = 1;
#define W(n, args, call) static PFN_##n r_##n; static VKAPI_ATTR void VKAPI_CALL w_##n args { vkf_worked = 1; r_##n call; }
W(vkCmdCopyBuffer, (VkCommandBuffer c, VkBuffer a, VkBuffer b, uint32_t n, const VkBufferCopy *r), (c, a, b, n, r))
W(vkCmdCopyBufferToImage, (VkCommandBuffer c, VkBuffer a, VkImage b, VkImageLayout l, uint32_t n, const VkBufferImageCopy *r), (c, a, b, l, n, r))
W(vkCmdCopyImageToBuffer, (VkCommandBuffer c, VkImage a, VkImageLayout l, VkBuffer b, uint32_t n, const VkBufferImageCopy *r), (c, a, l, b, n, r))
W(vkCmdCopyImage, (VkCommandBuffer c, VkImage a, VkImageLayout la, VkImage b, VkImageLayout lb, uint32_t n, const VkImageCopy *r), (c, a, la, b, lb, n, r))
W(vkCmdBlitImage, (VkCommandBuffer c, VkImage a, VkImageLayout la, VkImage b, VkImageLayout lb, uint32_t n, const VkImageBlit *r, VkFilter f), (c, a, la, b, lb, n, r, f))
W(vkCmdResolveImage, (VkCommandBuffer c, VkImage a, VkImageLayout la, VkImage b, VkImageLayout lb, uint32_t n, const VkImageResolve *r), (c, a, la, b, lb, n, r))
W(vkCmdFillBuffer, (VkCommandBuffer c, VkBuffer b, VkDeviceSize o, VkDeviceSize s, uint32_t d), (c, b, o, s, d))
W(vkCmdUpdateBuffer, (VkCommandBuffer c, VkBuffer b, VkDeviceSize o, VkDeviceSize s, const void *d), (c, b, o, s, d))
W(vkCmdClearColorImage, (VkCommandBuffer c, VkImage i, VkImageLayout l, const VkClearColorValue *v, uint32_t n, const VkImageSubresourceRange *r), (c, i, l, v, n, r))
W(vkCmdClearDepthStencilImage, (VkCommandBuffer c, VkImage i, VkImageLayout l, const VkClearDepthStencilValue *v, uint32_t n, const VkImageSubresourceRange *r), (c, i, l, v, n, r))
W(vkCmdDispatch, (VkCommandBuffer c, uint32_t x, uint32_t y, uint32_t z), (c, x, y, z))
W(vkCmdDispatchIndirect, (VkCommandBuffer c, VkBuffer b, VkDeviceSize o), (c, b, o))
W(vkCmdPipelineBarrier2, (VkCommandBuffer c, const VkDependencyInfo *d), (c, d))
#undef W
static void vkf_wrap_work(void) {
#define S(n) r_##n = n; n = w_##n;
    S(vkCmdCopyBuffer) S(vkCmdCopyBufferToImage) S(vkCmdCopyImageToBuffer) S(vkCmdCopyImage) S(vkCmdBlitImage) S(vkCmdResolveImage) S(vkCmdFillBuffer)
    S(vkCmdUpdateBuffer) S(vkCmdClearColorImage) S(vkCmdClearDepthStencilImage) S(vkCmdDispatch) S(vkCmdDispatchIndirect) S(vkCmdPipelineBarrier2)
#undef S
}

int vkf_load_device(VkDevice dev) {
    int missing = 0;
#define L(n) if (!(n = (PFN_##n)vkGetDeviceProcAddr(dev, #n))) { fprintf(stderr, "vulkan: no %s\n", #n); missing++; }
    VKF_DEVICE(L)
#undef L
#define O(n) n = (PFN_##n)vkGetDeviceProcAddr(dev, #n);
    VKF_DEVICE_OPT(O)
#undef O
    { const char *e = getenv("NXRT_VK_PASS_BARRIER"); if (!missing && (!e || atoi(e) == 2)) vkf_wrap_work(); }   // pass_barrier=2 is the default
    return missing ? -1 : 0;
}
