// SPDX-License-Identifier: MIT
// The interface between the runtime and the optional DLSS module (liftoff_dlss.dll / liftoff_dlss.so). The module is a separate program
// under the MIT licence, the only binary that holds NVIDIA's SDK code; the runtime loads it when it is present and DLSS is asked for, and
// only ever calls the functions below. Copyright (C) 2026 the Liftoff contributors.
#pragma once
#include <stdint.h>
#include <vulkan/vulkan.h>

#define LIFTOFF_DLSS_ABI 2

typedef struct {
    VkImage image; VkImageView view; VkDeviceMemory memory;
    VkFormat format; uint32_t width, height;
    VkImageLayout layout;          // the layout the image is in when the module records its work (it is left in it)
    VkImageUsageFlags usage;
} liftoff_dlss_image;

typedef struct {
    uint32_t view;                 // 0 or 1 (split screen), one DLSS instance each
    uint32_t frame;                // a number that grows by one each frame
    VkCommandBuffer commands;      // recorded into, outside a render pass
    liftoff_dlss_image color, depth, motion, output;
    uint32_t render_width, render_height, output_width, output_height;
    float jitter_x, jitter_y;      // render pixels, y down (as applied to the scene)
    float motion_scale_x, motion_scale_y;   // motion vector -> pixels
    int reset;                     // no history (a cut, a new view)
    int depth_inverted;            // 1: near = 1, far = 0
    float near_plane, far_plane, vertical_fov;   // radians
    int quality;                   // 0 DLAA, 1 quality, 2 balanced, 3 performance, 4 ultra performance
} liftoff_dlss_frame;

// One presented picture for DLSS frame generation (DLSS-G): the depth and motion the replay built for it (both views side by side), the picture
// without the HUD when there is one, and what the swapchain shows. The module sets the camera constants, tags the buffers on `commands` and
// sets DLSS-G's options for the present that follows (vkQueuePresentKHR goes through NVIDIA's layer, which makes the interpolated pictures).
typedef struct {
    uint32_t frame;                // a number that grows by one for each presented picture
    VkCommandBuffer commands;      // the present command buffer, outside a render pass
    liftoff_dlss_image depth, motion, hudless;   // hudless.image == VK_NULL_HANDLE: none
    uint32_t render_width, render_height;        // the part of depth and motion that holds the picture
    uint32_t back_width, back_height, back_images;   // the swapchain
    float jitter_x, jitter_y, near_plane, far_plane, vertical_fov;
    int reset;
    int enable;                    // 1: interpolate from this picture, 0: DLSS-G off for this present
    int only_interpolated;         // a check of the interpolated pictures: the real ones are not shown
} liftoff_dlss_fg;

typedef struct {
    uint32_t abi;                  // LIFTOFF_DLSS_ABI
    // Before the Vulkan instance: loads NVIDIA's libraries from dir (UTF-8). Returns the vkGetInstanceProcAddr the runtime creates its
    // instance and device with (NVIDIA's own layer adds what DLSS needs), or NULL when DLSS cannot be used.
    PFN_vkGetInstanceProcAddr (*load)(const char *dir, void (*log)(const char *line));
    // After the device: 1 if DLSS runs on it. queue_family / queue_index: the queue the runtime submits on.
    int (*device)(VkInstance instance, VkPhysicalDevice physical, VkDevice device, uint32_t queue_family, uint32_t queue_index);
    // Upscales one view; 0 on success.
    int (*upscale)(const liftoff_dlss_frame *frame);
    // A view is gone (or its sizes changed): its instance is freed after the GPU is done.
    void (*release)(uint32_t view);
    void (*shutdown)(void);
    const char *(*version)(void);  // e.g. "DLSS 310.9.16 (Streamline 2.14.16)"
    // Frame generation (NXRT_VK_FG=dlss; the module loads its plugins then): 1 when DLSS-G runs on this device
    int (*fg_ready)(void);
    // Before the present of a picture: constants, tags, options and the present-start marker; 0 on success
    int (*fg_prepare)(const liftoff_dlss_fg *frame);
    // After the present of that picture (the present-end marker)
    void (*fg_present_done)(uint32_t frame);
} liftoff_dlss_api;

// The module's export
typedef const liftoff_dlss_api *(*liftoff_dlss_get_fn)(void);
#define LIFTOFF_DLSS_EXPORT "liftoff_dlss_get"

// Optional second export (the Linux module, NVIDIA's NGX without Streamline): the instance and device extensions DLSS needs that the runtime
// must enable itself. Called right after load(); the lists stay valid for the module's life. A module without it (Streamline) adds them through
// its own layer.
typedef void (*liftoff_dlss_extensions_fn)(const char *const **instance, uint32_t *n_instance, const char *const **device, uint32_t *n_device);
#define LIFTOFF_DLSS_EXTENSIONS_EXPORT "liftoff_dlss_extensions"

// Third and fourth optional exports (the Linux module, NVIDIA's NGX): DLSS-G without Streamline. NGX makes the interpolated picture and the application
// presents it itself (vk_fgn.c does: a second swapchain image shown before the real one). fg_available: 1 when the GPU and the driver offer DLSS-G (after
// api->device); fg_evaluate records the interpolation into `commands`.
typedef struct {
    uint32_t frame;
    VkCommandBuffer commands;      // outside a render pass
    liftoff_dlss_image backbuffer; // the real picture, display size
    liftoff_dlss_image depth, motion, hudless;   // hudless.image == VK_NULL_HANDLE: none
    liftoff_dlss_image output;     // the interpolated picture (written)
    uint32_t render_width, render_height, back_width, back_height;
    float jitter_x, jitter_y, near_plane, far_plane, vertical_fov;
    int reset;
} liftoff_dlss_fg_eval;
typedef int (*liftoff_dlss_fg_available_fn)(void);
typedef int (*liftoff_dlss_fg_evaluate_fn)(const liftoff_dlss_fg_eval *frame);
#define LIFTOFF_DLSS_FG_AVAILABLE_EXPORT "liftoff_dlss_fg_available"
#define LIFTOFF_DLSS_FG_EVALUATE_EXPORT "liftoff_dlss_fg_evaluate"
