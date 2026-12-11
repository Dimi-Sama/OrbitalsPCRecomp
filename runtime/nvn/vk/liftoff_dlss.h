// SPDX-License-Identifier: MIT
// The interface between the runtime and the optional DLSS module (liftoff_dlss.dll / liftoff_dlss.so). The module is a separate program
// under the MIT licence, the only binary that holds NVIDIA's SDK code; the runtime loads it when it is present and DLSS is asked for, and
// only ever calls the functions below. Copyright (C) 2026 the Liftoff contributors.
#pragma once
#include <stdint.h>
#include <vulkan/vulkan.h>

#define LIFTOFF_DLSS_ABI 1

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
} liftoff_dlss_api;

// The module's only export
typedef const liftoff_dlss_api *(*liftoff_dlss_get_fn)(void);
#define LIFTOFF_DLSS_EXPORT "liftoff_dlss_get"
