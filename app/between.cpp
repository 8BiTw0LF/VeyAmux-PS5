#include "between.h"

#include <cstring>
#include <fstream>
#include <iterator>

namespace vey {

namespace {
const char *const kNames[FG_SHADERS] = { "luma", "flow", "fill", "select", "still", "cut", "between" };
constexpr int kInputs[FG_SHADERS] = { 1, 3, 1, 3, 2, 3, 6 };
constexpr uint32_t kNumbers = 256;                     // bytes between the passes' numbers
}

bool Between::open(vks::VulkanDevice *device, const std::string &shaders, uint32_t width, uint32_t height, uint32_t slots, std::string &error) {
    close();
    if (fg_plan_make(&plan_, width, height)) { error = "no frame generation for " + std::to_string(width) + " x " + std::to_string(height); return false; }
    device_ = device; slots_ = slots; const VkDevice d = device->logicalDevice; const auto fail = [&](const std::string &what) { error = what; close(); return false; };
    Gpu gpu; gpu.open(device, VK_NULL_HANDLE);
    const VkFormat formats[] = { VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8_UNORM, VK_FORMAT_R16_SFLOAT, VK_FORMAT_R16G16B16A16_SFLOAT };
    for (int i = FG_WORK; i < plan_.images; ++i) if (!gpu.make(image_[i], plan_.image[i].width, plan_.image[i].height, formats[plan_.image[i].format], VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT)) return fail("no memory for frame generation");
    VkSamplerCreateInfo si{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO }; si.magFilter = si.minFilter = VK_FILTER_LINEAR; si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler(d, &si, nullptr, &sampler_) != VK_SUCCESS) return fail("a sampler");
    for (int s = 0; s < FG_SHADERS; ++s) {
        std::vector<VkDescriptorSetLayoutBinding> b{ { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr }, { 16, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr } };
        for (int k = 0; k < kInputs[s]; ++k) b.push_back({ uint32_t(1 + k), VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr });
        VkDescriptorSetLayoutCreateInfo l{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO }; l.bindingCount = uint32_t(b.size()); l.pBindings = b.data(); if (vkCreateDescriptorSetLayout(d, &l, nullptr, &layout_[s]) != VK_SUCCESS) return fail("a layout");
        VkPipelineLayoutCreateInfo p{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO }; p.setLayoutCount = 1; p.pSetLayouts = &layout_[s]; if (vkCreatePipelineLayout(d, &p, nullptr, &pipeLayout_[s]) != VK_SUCCESS) return fail("a pipeline's layout");
        std::ifstream f(shaders + kNames[s] + ".spv", std::ios::binary); const std::vector<char> code{ std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>() }; if (code.size() < 20 || code.size() % 4) return fail(std::string("the shader ") + kNames[s] + " is missing");
        std::vector<uint32_t> words(code.size() / 4); std::memcpy(words.data(), code.data(), code.size()); VkShaderModuleCreateInfo m{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO }; m.codeSize = code.size(); m.pCode = words.data(); VkShaderModule module; if (vkCreateShaderModule(d, &m, nullptr, &module) != VK_SUCCESS) return fail("a shader");
        VkComputePipelineCreateInfo c{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO }; c.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, module, "main", nullptr }; c.layout = pipeLayout_[s];
        const VkResult r = vkCreateComputePipelines(d, VK_NULL_HANDLE, 1, &c, nullptr, &pipe_[s]); vkDestroyShaderModule(d, module, nullptr); if (r != VK_SUCCESS) return fail("a pipeline");
    }
    const uint32_t sets = slots * kSets; const VkDescriptorPoolSize sizes[] = { { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sets }, { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, sets }, { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, sets * FG_INPUTS } };
    VkDescriptorPoolCreateInfo dp{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO }; dp.maxSets = sets; dp.poolSizeCount = 3; dp.pPoolSizes = sizes; if (vkCreateDescriptorPool(d, &dp, nullptr, &pool_) != VK_SUCCESS) return fail("a descriptor pool");
    if (device->createBuffer(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &numbers_, VkDeviceSize(sets) * kNumbers) != VK_SUCCESS || numbers_.map() != VK_SUCCESS) return fail("no memory for its numbers");
    sets_.assign(sets, VK_NULL_HANDLE);
    for (uint32_t slot = 0; slot < slots; ++slot) for (int c = 0; c < 2; ++c) for (int i = 0; i < plan_.passes[c]; ++i) {
        const uint32_t n = slot * kSets + uint32_t(c * FG_PASSES + i); const fg_pass &p = plan_.pass[c][i]; if (p.inputs != kInputs[p.shader]) return fail("the plan and the shaders disagree");
        VkDescriptorSetAllocateInfo a{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO }; a.descriptorPool = pool_; a.descriptorSetCount = 1; a.pSetLayouts = &layout_[p.shader]; if (vkAllocateDescriptorSets(d, &a, &sets_[n]) != VK_SUCCESS) return fail("a descriptor set");
        std::memcpy(static_cast<char *>(numbers_.mapped) + size_t(n) * kNumbers, p.number, sizeof(p.number));
    }
    fresh_ = true; number_ = -1; side_ = 0;
    return true;
}

void Between::close() {
    if (!device_) return;
    const VkDevice d = device_->logicalDevice; vkDeviceWaitIdle(d); Gpu gpu; gpu.open(device_, VK_NULL_HANDLE);
    for (Picture &p : image_) gpu.destroy(p);
    for (int s = 0; s < FG_SHADERS; ++s) { vkDestroyPipeline(d, pipe_[s], nullptr); vkDestroyPipelineLayout(d, pipeLayout_[s], nullptr); vkDestroyDescriptorSetLayout(d, layout_[s], nullptr); pipe_[s] = VK_NULL_HANDLE; pipeLayout_[s] = VK_NULL_HANDLE; layout_[s] = VK_NULL_HANDLE; }
    vkDestroyDescriptorPool(d, pool_, nullptr); vkDestroySampler(d, sampler_, nullptr); pool_ = VK_NULL_HANDLE; sampler_ = VK_NULL_HANDLE; numbers_.destroy(); numbers_ = {}; sets_.clear(); device_ = nullptr;
}

void Between::run(VkCommandBuffer cmd, uint32_t slot, int c, int from, int to) {
    for (int i = from; i < to; ++i) {
        const fg_pass &p = plan_.pass[c][i]; const uint32_t n = slot * kSets + uint32_t(c * FG_PASSES + i); const VkDescriptorSet set = sets_[n];
        const VkDescriptorBufferInfo b{ numbers_.buffer, VkDeviceSize(n) * kNumbers, sizeof(p.number) }; VkDescriptorImageInfo im[FG_INPUTS + 1]; VkWriteDescriptorSet w[FG_INPUTS + 2]; uint32_t count = 0;
        const auto view = [&](int k) { return k < FG_WORK ? now_[k] : image_[k].view; };
        const auto put = [&](uint32_t binding, VkDescriptorType type) -> VkWriteDescriptorSet & { VkWriteDescriptorSet &x = w[count++]; x = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET }; x.dstSet = set; x.dstBinding = binding; x.descriptorCount = 1; x.descriptorType = type; return x; };
        put(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER).pBufferInfo = &b;
        for (int k = 0; k < p.inputs; ++k) { im[k] = { sampler_, view(p.input[k]), p.input[k] < FG_WORK ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL }; put(uint32_t(1 + k), VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER).pImageInfo = &im[k]; }
        im[FG_INPUTS] = { VK_NULL_HANDLE, view(p.output), VK_IMAGE_LAYOUT_GENERAL }; put(16, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE).pImageInfo = &im[FG_INPUTS];
        vkUpdateDescriptorSets(device_->logicalDevice, count, w, 0, nullptr);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe_[p.shader]); vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeLayout_[p.shader], 0, 1, &set, 0, nullptr); vkCmdDispatch(cmd, p.across, p.down, 1);
        if (!p.alone) continue;
        const VkMemoryBarrier m{ VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT }; vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &m, 0, nullptr, 0, nullptr);
    }
}

void Between::record(VkCommandBuffer cmd, uint32_t slot, int64_t number, VkImageView before, VkImageView after, float t, VkImageView out) {
    if (!device_ || slot >= slots_) return;
    if (fresh_) {                                      // (all zero: nothing has stood still yet)
        fresh_ = false;
        for (int i = FG_WORK; i < plan_.images; ++i) { Gpu::to(cmd, image_[i], VK_IMAGE_LAYOUT_GENERAL, true); const VkClearColorValue zero{}; const VkImageSubresourceRange all{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 }; vkCmdClearColorImage(cmd, image_[i].image, VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &all); Gpu::to(cmd, image_[i], VK_IMAGE_LAYOUT_GENERAL); }
    } else { const VkMemoryBarrier m{ VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT }; vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &m, 0, nullptr, 0, nullptr); }
    int c = side_;
    if (number != number_) {
        const bool follows = number_ >= 0 && number == number_ + 1; c = follows ? 1 - side_ : side_;     // (then the earlier one's brightness is there already, on the other side)
        now_[FG_GAME + c] = after; now_[FG_GAME + 1 - c] = before;
        if (!follows) run(cmd, slot, 1 - c, 0, plan_.first[1 - c]);
        run(cmd, slot, c, 0, plan_.passes[c] - 1);
        side_ = c; number_ = number;
    }
    const int last = plan_.passes[c] - 1; now_[FG_OURS + c] = out;
    float *const numbers = reinterpret_cast<float *>(static_cast<char *>(numbers_.mapped) + size_t(slot * kSets + uint32_t(c * FG_PASSES + last)) * kNumbers); numbers[12] = t;
    run(cmd, slot, c, last, last + 1);
}

}  // namespace vey
