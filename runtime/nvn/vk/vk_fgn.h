// Frame generation without a vendor library (vk_fgn.c): the present path shows a picture made between each two the game rendered, from the
// replay's motion. Works on any GPU (NXRT_VK_FG=native; on Linux NXRT_VK_FG=fsr and dlss end up here when the vendor's own path is not there).
#pragma once
#include "vk_internal.h"

int vkn_wanted(void);                       // NXRT_VK_FG asks for it
int vkn_on(void);                           // wanted and the swapchain exists: the replay builds depth and motion for each picture
void vkn_note_swapchain(uint32_t w, uint32_t h, VkFormat fmt, uint32_t images);   // the swapchain was (re)made
// the replay (replay thread): a view's depth and motion, and the game's target without the HUD, for the picture in the making
void vkn_frame_part(VkCommandBuffer cb, int view, VkImage depth, VkImage motion, uint32_t w, uint32_t h, const float jitter[2], float fov, int reset);
void vkn_frame_hudless(VkCommandBuffer cb, VkImage src, VkImageLayout src_layout, uint32_t w, uint32_t h, VkFormat fmt);
int vkn_frame_take(void);                   // the game queued a picture: its slot (-1: none)
// the present thread, in the command buffer that finished composing the picture into img (img in TRANSFER_SRC_OPTIMAL): keeps a copy.
// Returns 0 (no interpolation for this picture), 1 (an extra picture goes first: vkn_extra_*), 2 (check mode, NXRT_VK_FG_ONLY_GENERATED=1: vkn_record_check
// draws the interpolated picture over img instead)
int vkn_copy_picture(VkCommandBuffer cb, VkImage img, VkFormat fmt, VkExtent2D ext, int slot, VkRect2D viewport, int flip);
void vkn_record_check(VkCommandBuffer cb, VkImageView target, VkExtent2D ext, VkFormat fmt);   // img in COLOR_ATTACHMENT_OPTIMAL
// The extra picture: begin gives the semaphore its swapchain image is acquired with (NULL: not now); submit draws it into that image
VkSemaphore vkn_extra_begin(int *ctx);
int vkn_extra_submit(int ctx, VkImage image, VkImageView view, VkSemaphore ready, VkExtent2D ext, VkFormat fmt);   // 0 on success
void vkn_extra_abort(int ctx);              // the image could not be acquired
uint64_t vkn_half_interval_ns(void);        // the pause between the extra picture and the real one when the swapchain does not pace them (not FIFO)
