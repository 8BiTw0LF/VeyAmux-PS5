#include "gpu.h"

#include <algorithm>
#include <cstring>

#include "stb_image.h"

namespace vey {

bool Gpu::make(Picture &p, uint32_t w, uint32_t h, VkFormat format, VkImageUsageFlags usage, uint32_t layers, uint32_t levels, bool array) {
    p = {}; p.width = w; p.height = h; p.format = format; p.layers = layers; p.levels = levels;
    const VkDevice d = vk_->logicalDevice;
    VkImageCreateInfo ci{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ci.imageType = VK_IMAGE_TYPE_2D; ci.format = format; ci.extent = { w, h, 1 }; ci.mipLevels = levels; ci.arrayLayers = layers;
    ci.samples = VK_SAMPLE_COUNT_1_BIT; ci.tiling = VK_IMAGE_TILING_OPTIMAL; ci.usage = usage;
    if (vkCreateImage(d, &ci, nullptr, &p.image) != VK_SUCCESS) return false;
    VkMemoryRequirements r; vkGetImageMemoryRequirements(d, p.image, &r);
    VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; ai.allocationSize = r.size;
    ai.memoryTypeIndex = vk_->getMemoryType(r.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(d, &ai, nullptr, &p.memory) != VK_SUCCESS || vkBindImageMemory(d, p.image, p.memory, 0) != VK_SUCCESS) { destroy(p); return false; }
    VkImageViewCreateInfo vi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vi.image = p.image; vi.viewType = array ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D; vi.format = format;
    if (format == VK_FORMAT_R8_UNORM) vi.components = { VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_ONE };
    vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, 0, layers };
    if (vkCreateImageView(d, &vi, nullptr, &p.view) != VK_SUCCESS) { destroy(p); return false; }
    return true;
}

void Gpu::destroy(Picture &p) {
    if (!vk_) return;
    const VkDevice d = vk_->logicalDevice;
    vkDestroyImageView(d, p.view, nullptr); vkDestroyImage(d, p.image, nullptr); vkFreeMemory(d, p.memory, nullptr);
    p = {};
}

void Gpu::to(VkCommandBuffer cmd, Picture &p, VkImageLayout layout, bool forget) {
    VkImageMemoryBarrier b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
    b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT; b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.oldLayout = forget ? VK_IMAGE_LAYOUT_UNDEFINED : p.layout; b.newLayout = layout; b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = p.image; b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, p.levels, 0, p.layers };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    p.layout = layout;
}

void Gpu::begin(VkCommandBuffer cmd, Picture &p, bool clear) {
    to(cmd, p, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, true);
    VkRenderingAttachmentInfo a{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    a.imageView = p.view; a.imageLayout = p.layout; a.loadOp = clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_DONT_CARE; a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo r{ VK_STRUCTURE_TYPE_RENDERING_INFO }; r.renderArea = { { 0, 0 }, { p.width, p.height } }; r.layerCount = 1; r.colorAttachmentCount = 1; r.pColorAttachments = &a;
    vkCmdBeginRendering(cmd, &r);
    const VkViewport v{ 0, 0, float(p.width), float(p.height), 0, 1 };
    vkCmdSetViewport(cmd, 0, 1, &v); vkCmdSetScissor(cmd, 0, 1, &r.renderArea);
}

bool Gpu::upload(Picture &p, const uint8_t *px, uint32_t w, uint32_t h, int ch, uint32_t layers, uint32_t levels, bool array) {
    std::vector<uint8_t> all; std::vector<VkBufferImageCopy> regions;
    for (uint32_t l = 0; l < layers; ++l) {
        std::vector<uint8_t> level(px + size_t(l) * w * h * size_t(ch), px + size_t(l + 1) * w * h * size_t(ch));
        uint32_t lw = w, lh = h;
        for (uint32_t m = 0; m < levels; ++m) {
            VkBufferImageCopy r{}; r.bufferOffset = all.size(); r.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, m, l, 1 }; r.imageExtent = { lw, lh, 1 };
            regions.push_back(r); all.insert(all.end(), level.begin(), level.end()); all.resize((all.size() + 15) / 16 * 16);
            if (m + 1 == levels) break;
            const uint32_t nw = std::max(1u, lw / 2), nh = std::max(1u, lh / 2); std::vector<uint8_t> next(size_t(nw) * nh * size_t(ch));
            for (uint32_t y = 0; y < nh; ++y) for (uint32_t x = 0; x < nw; ++x) for (int c = 0; c < ch; ++c) {
                const auto at = [&](uint32_t dx, uint32_t dy) { return int(level[(size_t(std::min(y * 2 + dy, lh - 1)) * lw + std::min(x * 2 + dx, lw - 1)) * size_t(ch) + size_t(c)]); };
                next[(size_t(y) * nw + x) * size_t(ch) + size_t(c)] = uint8_t((at(0, 0) + at(1, 0) + at(0, 1) + at(1, 1) + 2) / 4); }
            level.swap(next); lw = nw; lh = nh;
        }
    }
    if (!make(p, w, h, ch == 1 ? VK_FORMAT_R8_UNORM : VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, layers, levels, array)) return false;
    vks::Buffer staging;
    if (vk_->createBuffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &staging, all.size(), all.data()) != VK_SUCCESS) { destroy(p); return false; }
    VkCommandBuffer cmd = vk_->createCommandBuffer(VK_COMMAND_BUFFER_LEVEL_PRIMARY, true);
    to(cmd, p, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, true);
    vkCmdCopyBufferToImage(cmd, staging.buffer, p.image, p.layout, uint32_t(regions.size()), regions.data());
    to(cmd, p, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vk_->flushCommandBuffer(cmd, queue_);
    staging.destroy();
    return true;
}

bool Gpu::load(Picture &p, const std::string &file, int ch, uint32_t levels) {
    int w = 0, h = 0, n = 0;
    uint8_t *px = stbi_load(file.c_str(), &w, &h, &n, ch);
    const bool ok = px && upload(p, px, uint32_t(w), uint32_t(h), ch, 1, levels);
    stbi_image_free(px);
    return ok;
}

bool Gpu::loadLayers(Picture &p, const std::vector<std::string> &files) {
    std::vector<uint8_t> all; int w0 = 0, h0 = 0;
    for (const std::string &f : files) {
        int w = 0, h = 0, n = 0;
        uint8_t *px = stbi_load(f.c_str(), &w, &h, &n, 4);
        if (!px || (w0 && (w != w0 || h != h0))) { stbi_image_free(px); return false; }
        w0 = w; h0 = h; all.insert(all.end(), px, px + size_t(w) * size_t(h) * 4);
        stbi_image_free(px);
    }
    return w0 && upload(p, all.data(), uint32_t(w0), uint32_t(h0), 4, uint32_t(files.size()), 4, true);
}

}  // namespace vey
