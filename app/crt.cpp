#include "crt.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>

#include "retro.h"

namespace vey {

namespace { const char *const kFiles[CrtLooks + 1] = { "shrink", "geom", "lottes", "easymode", "zfast", "lcd", "fg-enlarge" }; constexpr uint32_t kNumbers = 256; }

bool Crt::prepare() {
    if (tried_) return ready_;
    tried_ = true; const VkDevice d = device_->logicalDevice; gpu_.open(device_, VK_NULL_HANDLE);
    VkSamplerCreateInfo si{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO }; si.magFilter = si.minFilter = VK_FILTER_LINEAR; si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; bool ok = vkCreateSampler(d, &si, nullptr, &sampler_) == VK_SUCCESS;
    const VkDescriptorSetLayoutBinding b[] = { { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr }, { 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr }, { 16, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr } };
    VkDescriptorSetLayoutCreateInfo l{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO }; l.bindingCount = 3; l.pBindings = b; ok = ok && vkCreateDescriptorSetLayout(d, &l, nullptr, &layout_) == VK_SUCCESS;
    VkPipelineLayoutCreateInfo pl{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO }; pl.setLayoutCount = 1; pl.pSetLayouts = &layout_; ok = ok && vkCreatePipelineLayout(d, &pl, nullptr, &pipeLayout_) == VK_SUCCESS;
    for (int i = 0; i <= CrtLooks && ok; ++i) {
        std::ifstream f((i < CrtLooks ? shaders_ : shaders_.substr(0, shaders_.rfind('/') + 1)) + kFiles[i] + ".spv", std::ios::binary); const std::vector<char> code{ std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>() }; if (code.size() < 20 || code.size() % 4) { logLine("old screens: %s is missing", kFiles[i]); ok = false; break; }
        std::vector<uint32_t> words(code.size() / 4); std::memcpy(words.data(), code.data(), code.size()); VkShaderModuleCreateInfo m{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO }; m.codeSize = code.size(); m.pCode = words.data(); VkShaderModule module; ok = vkCreateShaderModule(d, &m, nullptr, &module) == VK_SUCCESS; if (!ok) break;
        VkComputePipelineCreateInfo c{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO }; c.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, module, "main", nullptr }; c.layout = pipeLayout_; ok = vkCreateComputePipelines(d, VK_NULL_HANDLE, 1, &c, nullptr, &pipe_[i]) == VK_SUCCESS; vkDestroyShaderModule(d, module, nullptr);
    }
    const uint32_t n = slots_ * 2; const VkDescriptorPoolSize sizes[] = { { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, n }, { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, n }, { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, n } }; VkDescriptorPoolCreateInfo dp{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO }; dp.maxSets = n; dp.poolSizeCount = 3; dp.pPoolSizes = sizes; ok = ok && vkCreateDescriptorPool(d, &dp, nullptr, &pool_) == VK_SUCCESS;
    sets_.assign(n, VK_NULL_HANDLE); for (VkDescriptorSet &s : sets_) if (ok) { VkDescriptorSetAllocateInfo a{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO }; a.descriptorPool = pool_; a.descriptorSetCount = 1; a.pSetLayouts = &layout_; ok = vkAllocateDescriptorSets(d, &a, &s) == VK_SUCCESS; }
    ok = ok && device_->createBuffer(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &numbers_, VkDeviceSize(n) * kNumbers) == VK_SUCCESS && numbers_.map() == VK_SUCCESS;
    if (!ok) logLine("old screens: they could not be made");
    return ready_ = ok;
}

void Crt::close() {
    if (!device_ || !tried_) return;
    const VkDevice d = device_->logicalDevice; vkDeviceWaitIdle(d); gpu_.destroy(grid_); gpu_.destroy(out_);
    for (VkPipeline &p : pipe_) { vkDestroyPipeline(d, p, nullptr); p = VK_NULL_HANDLE; }
    vkDestroyPipelineLayout(d, pipeLayout_, nullptr); vkDestroyDescriptorSetLayout(d, layout_, nullptr); vkDestroyDescriptorPool(d, pool_, nullptr); vkDestroySampler(d, sampler_, nullptr); numbers_.destroy(); numbers_ = {}; sets_.clear();
    pipeLayout_ = VK_NULL_HANDLE; layout_ = VK_NULL_HANDLE; pool_ = VK_NULL_HANDLE; sampler_ = VK_NULL_HANDLE; tried_ = ready_ = false;
}

void Crt::run(VkCommandBuffer cmd, uint32_t slot, uint32_t pass, int shader, const Picture &from, Picture &to) {
    const uint32_t n = slot * 2 + pass, v[8] = { from.width, from.height, to.width, to.height }; std::memcpy(static_cast<char *>(numbers_.mapped) + size_t(n) * kNumbers, v, sizeof(v)); Gpu::to(cmd, to, VK_IMAGE_LAYOUT_GENERAL, true);
    const VkDescriptorBufferInfo b{ numbers_.buffer, VkDeviceSize(n) * kNumbers, sizeof(v) }; const VkDescriptorImageInfo in{ sampler_, from.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }, out{ VK_NULL_HANDLE, to.view, VK_IMAGE_LAYOUT_GENERAL }; VkWriteDescriptorSet w[3];
    for (uint32_t i = 0; i < 3; ++i) { w[i] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET }; w[i].dstSet = sets_[n]; w[i].dstBinding = i < 2 ? i : 16; w[i].descriptorCount = 1; w[i].descriptorType = i == 0 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : i == 1 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE; if (i) w[i].pImageInfo = i == 1 ? &in : &out; else w[i].pBufferInfo = &b; }
    vkUpdateDescriptorSets(device_->logicalDevice, 3, w, 0, nullptr); vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe_[shader]); vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeLayout_, 0, 1, &sets_[n], 0, nullptr);
    vkCmdDispatch(cmd, (to.width + 7) / 8, (to.height + 7) / 8, 1); Gpu::to(cmd, to, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

Picture *Crt::draw(VkCommandBuffer cmd, uint32_t slot, int look, Picture &from, uint32_t width, uint32_t height) {
    if (!device_ || slot >= slots_ || look <= CrtOff || look >= CrtLooks || !width || !height || !prepare()) return nullptr;
    uint32_t w, h; crtGrid(look, from.width, from.height, w, h); const bool small = w != from.width || h != from.height; const VkImageUsageFlags use = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT;
    const auto fit = [&](Picture &p, uint32_t x, uint32_t y) { if (p.image && p.width == x && p.height == y) return true; vkDeviceWaitIdle(device_->logicalDevice); gpu_.destroy(p); return gpu_.make(p, x, y, VK_FORMAT_R8G8B8A8_UNORM, use); };
    if ((small && !fit(grid_, w, h)) || !fit(out_, width, height)) { logLine("old screens: no room for %u x %u", width, height); return nullptr; }
    if (small) run(cmd, slot, 0, 0, from, grid_);
    run(cmd, slot, 1, look, small ? grid_ : from, out_); return &out_;
}

bool Crt::enlarge(VkCommandBuffer cmd, uint32_t slot, Picture &from, Picture &to) {
    if (!device_ || slot >= slots_ || !prepare()) return false;
    run(cmd, slot, 0, CrtLooks, from, to); return true;
}

}  // namespace vey
