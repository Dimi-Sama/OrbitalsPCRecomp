// AMD FSR frame generation (vk_fsrfg.c): the present path through AMD's frame generation swapchain. Off unless NXRT_VK_FG=fsr.
#pragma once
#include "vk_internal.h"

int vkfg_wanted(void);
int vkfg_active(void);                                    // pictures' depth and motion are built (FSR frame generation or DLSS-G is on)
int vkfg_swapchain_active(void);                          // the swapchain is AMD's (FSR frame generation)
uint32_t vkfg_queues_wanted(uint32_t available);          // vk_dev.c: queues of the graphics family to create (4 with frame generation, else 1)
VkResult vkfg_create_swapchain(const VkSwapchainCreateInfoKHR *ci, VkSwapchainKHR *out, uint32_t render_w, uint32_t render_h);
VkResult vkfg_get_images(VkSwapchainKHR sc, uint32_t *n, VkImage *images);
VkResult vkfg_acquire(VkSwapchainKHR sc, uint64_t timeout, VkSemaphore sem, VkFence fence, uint32_t *idx);
VkResult vkfg_present(VkQueue q, const VkPresentInfoKHR *pi);
void vkfg_destroy_swapchain(void);
void vkfg_wait_gpu(void);                                 // wait for the GPU in a way that is safe while frame generation's own queues are busy
void vkfg_display_size(uint32_t *w, uint32_t *h);
// the replay: a view's depth and motion for the picture in the making; the game queued a picture
void vkfg_frame_part(VkCommandBuffer cb, int view, VkImage depth, VkImage motion, uint32_t w, uint32_t h, const float jitter[2], float fov, int reset);
void vkfg_frame_hudless(VkCommandBuffer cb, VkImage src, VkImageLayout src_layout, uint32_t w, uint32_t h, VkFormat fmt);   // the game's target before the HUD pass
int vkfg_frame_take(void);
// the present thread: before presenting a picture (slot from vkfg_frame_take)
void vkfg_present_prepare(VkCommandBuffer cb, int slot, int32_t rx, int32_t ry, uint32_t rw, uint32_t rh);
void vkfg_note_display(uint32_t w, uint32_t h, uint32_t images);   // the swapchain was (re)made: DLSS-G's sizes
void vkfg_present_done(void);                                         // after the present of the picture vkfg_present_prepare was called for
