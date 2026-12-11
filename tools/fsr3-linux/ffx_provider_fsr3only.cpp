// SPDX-License-Identifier: MIT
// The FidelityFX API's provider registry (ffx-api/src/ffx_provider.cpp of the FidelityFX SDK 1.1.4, MIT) reduced to FSR 3.1 upscaling,
// without the Windows driver-side (D3D12) providers: Liftoff's Linux FSR library (libamd_fidelityfx_vk.so).
#include "ffx_provider.h"
#include "ffx_provider_fsr3upscale.h"

static constexpr ffxProvider* providers[] = {
    &ffxProvider_FSR3Upscale::Instance,
};
static constexpr size_t providerCount = sizeof(providers) / sizeof(providers[0]);

const ffxProvider* GetffxProvider(ffxStructType_t descType, uint64_t overrideId, void*)
{
    for (size_t i = 0; i < providerCount; ++i)
        if ((!overrideId || providers[i]->GetId() == overrideId) && providers[i]->CanProvide(descType))
            return providers[i];
    return nullptr;
}

const ffxProvider* GetAssociatedProvider(ffxContext* context)
{
    const InternalContextHeader* hdr = (const InternalContextHeader*)(*context);
    return hdr->provider;
}

uint64_t GetProviderVersions(ffxStructType_t descType, void*, uint64_t capacity, uint64_t* versionIds, const char** versionNames)
{
    uint64_t count = 0;
    for (size_t i = 0; i < providerCount && count < capacity; ++i)
        if (providers[i]->CanProvide(descType))
        {
            if (versionIds) versionIds[count] = providers[i]->GetId();
            if (versionNames) versionNames[count] = providers[i]->GetVersionName();
            count++;
        }
    return count;
}

uint64_t GetProviderCount(ffxStructType_t descType, void* device)
{
    return GetProviderVersions(descType, device, UINT64_MAX, nullptr, nullptr);
}

// The Vulkan backend points its frame generation hook here; frame generation (its swap chain) is not part of this library.
#include <FidelityFX/host/backends/vk/ffx_vk.h>
FfxErrorCode ffxSetFrameGenerationConfigToSwapchainVK(FfxFrameGenerationConfig const*)
{
    return FFX_ERROR_INVALID_ARGUMENT;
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
