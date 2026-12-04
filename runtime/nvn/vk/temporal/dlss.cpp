#include "dlss.h"

#include <string>

namespace liftoff {

Dlss::~Dlss() {
    shutdown();
    if (loader_) FreeLibrary(loader_);
}

bool Dlss::load(const wchar_t *directory) {
    if (loader_ || !directory || !*directory) return false;
    const std::wstring path = std::wstring(directory) + L"\\sl.interposer.dll";
    loader_ = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!loader_) return false;
    auto init = reinterpret_cast<PFun_slInit *>(GetProcAddress(loader_, "slInit"));
    vulkan_ = reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(loader_, "vkGetInstanceProcAddr"));
    shutdown_ = reinterpret_cast<PFun_slShutdown *>(GetProcAddress(loader_, "slShutdown"));
    supported_ = reinterpret_cast<PFun_slIsFeatureSupported *>(GetProcAddress(loader_, "slIsFeatureSupported"));
    token_ = reinterpret_cast<PFun_slGetNewFrameToken *>(GetProcAddress(loader_, "slGetNewFrameToken"));
    constants_ = reinterpret_cast<PFun_slSetConstants *>(GetProcAddress(loader_, "slSetConstants"));
    tag_ = reinterpret_cast<PFun_slSetTagForFrame *>(GetProcAddress(loader_, "slSetTagForFrame"));
    evaluate_ = reinterpret_cast<PFun_slEvaluateFeature *>(GetProcAddress(loader_, "slEvaluateFeature"));
    function_ = reinterpret_cast<PFun_slGetFeatureFunction *>(GetProcAddress(loader_, "slGetFeatureFunction"));
    free_ = reinterpret_cast<PFun_slFreeResources *>(GetProcAddress(loader_, "slFreeResources"));
    if (!init || !vulkan_ || !shutdown_ || !supported_ || !token_ || !constants_ ||
        !tag_ || !evaluate_ || !function_ || !free_) return false;
    sl::Preferences preferences{};
    const wchar_t *plugins[] = {directory};
    preferences.pathsToPlugins = plugins;
    preferences.numPathsToPlugins = 1;
    const sl::Feature features[] = {sl::kFeatureDLSS};
    preferences.featuresToLoad = features;
    preferences.numFeaturesToLoad = 1;
    preferences.renderAPI = sl::RenderAPI::eVulkan;
    preferences.engine = sl::EngineType::eCustom;
    preferences.engineVersion = "Liftoff";
    preferences.projectId = "e6976824-7f6d-44c9-9196-11f0912b3a78";
    preferences.flags = sl::PreferenceFlags::eDisableCLStateTracking |
                        sl::PreferenceFlags::eUseFrameBasedResourceTagging |
                        sl::PreferenceFlags::eDisableDebugText;
    initialized_ = init(preferences, sl::kSDKVersion) == sl::Result::eOk;
    return initialized_;
}

sl::Result Dlss::supported(VkPhysicalDevice physical) const {
    if (!initialized_) return sl::Result::eErrorNotInitialized;
    if (!physical) return sl::Result::eErrorInvalidParameter;
    sl::AdapterInfo adapter{};
    adapter.vkPhysicalDevice = physical;
    return supported_(sl::kFeatureDLSS, adapter);
}

sl::Result Dlss::options(const sl::ViewportHandle &view, const sl::DLSSOptions &options) {
    if (!initialized_) return sl::Result::eErrorNotInitialized;
    void *symbol = nullptr;
    const auto result = function_(sl::kFeatureDLSS, "slDLSSSetOptions", symbol);
    if (result != sl::Result::eOk) return result;
    if (!symbol) return sl::Result::eErrorNoPlugins;
    return reinterpret_cast<PFun_slDLSSSetOptions *>(symbol)(view, options);
}

sl::Result Dlss::upscale(uint32_t frame_id, const sl::ViewportHandle &view, const sl::Constants &constants,
                        VkCommandBuffer commands, sl::Resource &color, sl::Resource &depth,
                        sl::Resource &motion, sl::Resource &output) {
    if (!initialized_) return sl::Result::eErrorNotInitialized;
    if (!commands || !color.native || !depth.native || !motion.native || !output.native ||
        color.native == output.native) return sl::Result::eErrorInvalidParameter;
    sl::FrameToken *frame = nullptr;
    auto result = token_(frame, &frame_id);
    if (result != sl::Result::eOk) return result;
    if (!frame) return sl::Result::eErrorMissingInputParameter;
    result = constants_(constants, *frame, view);
    if (result != sl::Result::eOk) return result;
    const sl::ResourceTag tags[] = {
        {&color, sl::kBufferTypeScalingInputColor, sl::eValidUntilEvaluate},
        {&depth, sl::kBufferTypeDepth, sl::eValidUntilEvaluate},
        {&motion, sl::kBufferTypeMotionVectors, sl::eValidUntilEvaluate},
        {&output, sl::kBufferTypeScalingOutputColor, sl::eValidUntilEvaluate},
    };
    auto *cmd = reinterpret_cast<sl::CommandBuffer *>(commands);
    result = tag_(*frame, view, tags, 4, cmd);
    if (result != sl::Result::eOk) return result;
    const sl::BaseStructure *parameters[] = {&view};
    return evaluate_(sl::kFeatureDLSS, *frame, parameters, 1, cmd);
}

sl::Result Dlss::release(const sl::ViewportHandle &view) {
    if (!initialized_) return sl::Result::eErrorNotInitialized;
    return free_(sl::kFeatureDLSS, view);
}

sl::Result Dlss::disable(const sl::ViewportHandle &view) {
    sl::DLSSOptions off{};
    off.mode = sl::DLSSMode::eOff;
    const auto result = options(view, off);
    return result == sl::Result::eOk ? release(view) : result;
}

void Dlss::shutdown() {
    if (initialized_) shutdown_();
    initialized_ = false;
}

} // namespace liftoff
