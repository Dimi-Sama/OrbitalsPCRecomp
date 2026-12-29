// Guest memory the GPU uses in place, for integrated GPUs on Linux: CPU and GPU share the same RAM there, so a memory pool needs no device copy.
// The game's whole memory is one memfd (plat.c, plat_identity_early: place in the file = guest address). /dev/udmabuf makes a dma-buf of any part of it, and
// Vulkan imports that as the memory of a buffer. The GPU then reads through the CPU's caches. vk_mem.c decides which pools (pool_share_*).
#include "vk_internal.h"
#ifdef __linux__
#include <errno.h>
#include <fcntl.h>
#include <linux/udmabuf.h>
#include <sys/ioctl.h>
#include <unistd.h>

extern int g_guest_fd;   // plat.c: the game's memory as a file, or -1 (not a Steam Deck, no access to /dev/udmabuf, or NXRT_VK_SHARE=0)

int vk_share_on(void) {
    return g_guest_fd >= 0 && g_vk.props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;
}

// A buffer over guest memory [addr, addr+size), whole pages. 0 on success; else nothing is made and the pool keeps its device copy
int vk_share_import(uint64_t addr, uint64_t size, VkBufferUsageFlags usage, VkBuffer *buf, vk_alloc *mem) {
    static int dev = -2;
    static PFN_vkGetMemoryFdPropertiesKHR fd_props;
    if (!vk_share_on() || !g_vk.has.mem_fd || !g_vk.has.mem_dmabuf) return -1;
    if (dev == -2) {
        dev = open("/dev/udmabuf", O_RDWR | O_CLOEXEC);
        fd_props = (PFN_vkGetMemoryFdPropertiesKHR)vkGetDeviceProcAddr(g_vk.dev, "vkGetMemoryFdPropertiesKHR");
    }
    if (dev < 0 || !fd_props) { VKRED("share: no /dev/udmabuf or no vkGetMemoryFdPropertiesKHR"); return -1; }
    struct udmabuf_create c = {.memfd = (uint32_t)g_guest_fd, .flags = UDMABUF_FLAGS_CLOEXEC, .offset = addr, .size = size};
    int fd = ioctl(dev, UDMABUF_CREATE, &c);
    if (fd < 0) { VKRED("share: no dma-buf of %#llx+%#llx (errno %d)", (unsigned long long)addr, (unsigned long long)size, errno); return -1; }

    VkExternalMemoryBufferCreateInfo ei = {VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO, NULL, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT};
    VkBufferCreateInfo bci = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, &ei, 0, size, usage, VK_SHARING_MODE_EXCLUSIVE, 0, NULL};
    VkBuffer b = VK_NULL_HANDLE; VkDeviceMemory m = VK_NULL_HANDLE; const char *what = "vkCreateBuffer";
    VkResult r = vkCreateBuffer(g_vk.dev, &bci, NULL, &b);
    if (r == VK_SUCCESS) {
        VkMemoryRequirements mr; vkGetBufferMemoryRequirements(g_vk.dev, b, &mr);
        VkMemoryFdPropertiesKHR fp = {VK_STRUCTURE_TYPE_MEMORY_FD_PROPERTIES_KHR};
        what = "vkGetMemoryFdPropertiesKHR"; r = fd_props(g_vk.dev, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT, fd, &fp);
        uint32_t types = mr.memoryTypeBits & fp.memoryTypeBits;
        if (r == VK_SUCCESS && (!types || mr.size > size)) { what = "the driver's memory types or size"; r = VK_ERROR_INVALID_EXTERNAL_HANDLE; }
        if (r == VK_SUCCESS) {
            VkMemoryAllocateFlagsInfo af = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, NULL, VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT, 0};
            VkImportMemoryFdInfoKHR im = {VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR, g_vk.f12.bufferDeviceAddress ? &af : NULL, VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT, fd};
            VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &im, size, (uint32_t)__builtin_ctz(types)};
            what = "vkAllocateMemory"; r = vkAllocateMemory(g_vk.dev, &ai, NULL, &m);
            if (r == VK_SUCCESS) { fd = -1; what = "vkBindBufferMemory"; r = vkBindBufferMemory(g_vk.dev, b, m, 0); }   // the driver owns fd now
        }
    }
    if (r != VK_SUCCESS) {
        VKRED("share: cannot import %#llx+%#llx: %s (%d)", (unsigned long long)addr, (unsigned long long)size, what, r);
        if (b) vkDestroyBuffer(g_vk.dev, b, NULL);
        if (m) vkFreeMemory(g_vk.dev, m, NULL);
        if (fd >= 0) close(fd);
        return -1;
    }
    vk_name((uint64_t)b, VK_OBJECT_TYPE_BUFFER, "nvn memory pool, shared");
    *buf = b; *mem = (vk_alloc){.mem = m, .block = -1};   // (vk_free_mem: an allocation of its own, not counted, since it is the game's memory)
    return 0;
}
#else
int vk_share_on(void) { return 0; }
int vk_share_import(uint64_t addr, uint64_t size, VkBufferUsageFlags usage, VkBuffer *buf, vk_alloc *mem) { (void)addr; (void)size; (void)usage; (void)buf; (void)mem; return -1; }
#endif
