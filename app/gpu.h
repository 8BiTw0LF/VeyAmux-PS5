// The little Vulkan VeyAmux needs beside the foundation's base class: pictures, their uploads and barriers.
#pragma once
#include "VulkanDevice.h"
#include "VulkanTools.h"
#include <string>
#include <vector>

namespace vey {

struct Picture {
    VkImage image = VK_NULL_HANDLE; VkDeviceMemory memory = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE;
    uint32_t width = 0, height = 0, layers = 1, levels = 1; VkFormat format = VK_FORMAT_UNDEFINED;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
};

class Gpu {
public:
    void open(vks::VulkanDevice *device, VkQueue queue) { vk_ = device; queue_ = queue; }
    bool make(Picture &p, uint32_t w, uint32_t h, VkFormat format, VkImageUsageFlags usage, uint32_t layers = 1, uint32_t levels = 1, bool array = false);
    void destroy(Picture &p);
    // whole pictures from memory (channels 1 or 4), with smaller copies when levels > 1; waits for the queue
    bool upload(Picture &p, const uint8_t *px, uint32_t w, uint32_t h, int channels, uint32_t layers = 1, uint32_t levels = 1, bool array = false);
    bool load(Picture &p, const std::string &file, int channels = 4, uint32_t levels = 1);
    bool loadLayers(Picture &p, const std::vector<std::string> &files);
    // everything before is finished with the picture before anything after touches it
    static void to(VkCommandBuffer cmd, Picture &p, VkImageLayout layout, bool forget = false);
    static void begin(VkCommandBuffer cmd, Picture &p, bool clear = false);     // drawing into it, its old content forgotten (clear: black)
    vks::VulkanDevice *device() const { return vk_; }
private:
    vks::VulkanDevice *vk_ = nullptr;
    VkQueue queue_ = VK_NULL_HANDLE;
};

}  // namespace vey
