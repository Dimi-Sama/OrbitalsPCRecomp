// Optional Windows Vulkan backend for NVIDIA Streamline.
#pragma once

#include <vulkan/vulkan.h>
#include <windows.h>
#include "sl.h"
#include "sl_dlss.h"

namespace liftoff {

class Dlss {
public:
    Dlss() = default;
    ~Dlss();
    Dlss(const Dlss &) = delete;
    Dlss &operator=(const Dlss &) = delete;

    // Load before Vulkan device creation. The caller verifies the signed SDK.
    bool load(const wchar_t *sdk_directory);
    PFN_vkGetInstanceProcAddr vulkan_loader() const { return vulkan_; }
    sl::Result supported(VkPhysicalDevice physical) const;
    sl::Result options(const sl::ViewportHandle &view, const sl::DLSSOptions &options);
    // Evaluate outside a rendering pass. The caller restores command-buffer state afterwards.
    sl::Result upscale(uint32_t frame_id, const sl::ViewportHandle &view, const sl::Constants &constants,
                       VkCommandBuffer commands, sl::Resource &color, sl::Resource &depth,
                       sl::Resource &motion, sl::Resource &output);
    sl::Result release(const sl::ViewportHandle &view);
    // At a frame boundary after submitted work stops using this viewport.
    sl::Result disable(const sl::ViewportHandle &view);
    // Flush GPU work before shutdown or release. Shutdown before destroying the Vulkan device.
    void shutdown();

private:
    HMODULE loader_ = nullptr;
    PFN_vkGetInstanceProcAddr vulkan_ = nullptr;
    PFun_slShutdown *shutdown_ = nullptr;
    PFun_slIsFeatureSupported *supported_ = nullptr;
    PFun_slGetNewFrameToken *token_ = nullptr;
    PFun_slSetConstants *constants_ = nullptr;
    PFun_slSetTagForFrame *tag_ = nullptr;
    PFun_slEvaluateFeature *evaluate_ = nullptr;
    PFun_slGetFeatureFunction *function_ = nullptr;
    PFun_slFreeResources *free_ = nullptr;
    bool initialized_ = false;
};

} // namespace liftoff
