#include "between.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>

namespace vey {

namespace {
const char *const kNames[] = { "luma", "flow", "fill", "select", "still", "held", "cut", "between", "mixed", "doubt", "guard", "calm" };
constexpr int kInputs[] = { 1, 3, 1, 3, 2, 1, 3, 6, 8, 1, 3, 5 };
constexpr uint32_t kNumbers = 256;                     // bytes between the passes' numbers
}

bool Between::open(vks::VulkanDevice *device, const std::string &shaders, uint32_t width, uint32_t height, uint32_t slots, std::string &error, bool fine, const std::string &network) {
    close(); int finest = 2; if (fine) for (finest = 0; finest < 2 && (width >> (finest + 1)) >= 950;) ++finest;
    if (fg_plan_make_at(&plan_, width, height, finest)) { error = "no frame generation for " + std::to_string(width) + " x " + std::to_string(height); return false; }
    device_ = device; slots_ = slots; const VkDevice d = device->logicalDevice; const auto fail = [&](const std::string &what) { error = what; close(); return false; };
    Gpu gpu; gpu.open(device, VK_NULL_HANDLE);
    const VkFormat formats[] = { VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8_UNORM, VK_FORMAT_R16_SFLOAT, VK_FORMAT_R16G16B16A16_SFLOAT };
    for (int i = FG_WORK; i < plan_.images; ++i) if (!gpu.make(image_[i], plan_.image[i].width, plan_.image[i].height, formats[plan_.image[i].format], VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT)) return fail("no memory for frame generation");
    VkSamplerCreateInfo si{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO }; si.magFilter = si.minFilter = VK_FILTER_LINEAR; si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler(d, &si, nullptr, &sampler_) != VK_SUCCESS) return fail("a sampler");
    if (!network.empty()) {                            // (without it the method still works: said, and gone on)
        std::ifstream f(network, std::ios::binary); const std::vector<char> file{ std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>() }; char why[256] = "its file is missing";
        fg_create_info ci{}; ci.device = d; ci.physical_device = device->physicalDevice; ci.width = width; ci.height = height; ci.slots = std::min(slots, 8u); ci.output_format = VK_FORMAT_R8G8B8A8_UNORM;
        if (slots > 8 || file.empty() || fg_context_create(&ci, &net_, why, sizeof(why)) != VK_SUCCESS || fg_context_load_network(net_, file.data(), file.size(), why, sizeof(why)) != VK_SUCCESS) { if (net_) fg_context_destroy(net_); net_ = nullptr; error = std::string("without MihawkGen: ") + why; }
    }
    for (int s = 0; s < kShaders; ++s) {
        if (s == kCalm ? !fine : s >= kMixed && !net_) continue;
        std::vector<VkDescriptorSetLayoutBinding> b{ { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr }, { 16, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr } };
        for (int k = 0; k < kInputs[s]; ++k) b.push_back({ uint32_t(1 + k), VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr });
        if (s == kCalm) b.push_back({ 17, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr });
        VkDescriptorSetLayoutCreateInfo l{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO }; l.bindingCount = uint32_t(b.size()); l.pBindings = b.data(); if (vkCreateDescriptorSetLayout(d, &l, nullptr, &layout_[s]) != VK_SUCCESS) return fail("a layout");
        VkPipelineLayoutCreateInfo p{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO }; p.setLayoutCount = 1; p.pSetLayouts = &layout_[s]; if (vkCreatePipelineLayout(d, &p, nullptr, &pipeLayout_[s]) != VK_SUCCESS) return fail("a pipeline's layout");
        std::ifstream f(shaders + kNames[s] + ".spv", std::ios::binary); const std::vector<char> code{ std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>() }; if (code.size() < 20 || code.size() % 4) return fail(std::string("the shader ") + kNames[s] + " is missing");
        std::vector<uint32_t> words(code.size() / 4); std::memcpy(words.data(), code.data(), code.size()); VkShaderModuleCreateInfo m{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO }; m.codeSize = code.size(); m.pCode = words.data(); VkShaderModule module; if (vkCreateShaderModule(d, &m, nullptr, &module) != VK_SUCCESS) return fail("a shader");
        VkComputePipelineCreateInfo c{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO }; c.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, module, "main", nullptr }; c.layout = pipeLayout_[s];
        const VkResult r = vkCreateComputePipelines(d, VK_NULL_HANDLE, 1, &c, nullptr, &pipe_[s]); vkDestroyShaderModule(d, module, nullptr); if (r != VK_SUCCESS) return fail("a pipeline");
    }
    const uint32_t sets = slots * kSets; const VkDescriptorPoolSize sizes[] = { { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sets }, { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, sets * 2 }, { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, sets * (FG_INPUTS + 2) } };
    VkDescriptorPoolCreateInfo dp{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO }; dp.maxSets = sets; dp.poolSizeCount = 3; dp.pPoolSizes = sizes; if (vkCreateDescriptorPool(d, &dp, nullptr, &pool_) != VK_SUCCESS) return fail("a descriptor pool");
    if (device->createBuffer(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &numbers_, VkDeviceSize(sets) * kNumbers) != VK_SUCCESS || numbers_.map() != VK_SUCCESS) return fail("no memory for its numbers");
    sets_.assign(sets, VK_NULL_HANDLE);
    for (uint32_t slot = 0; slot < slots; ++slot) for (int c = 0; c < 2; ++c) for (int i = 0; i < plan_.passes[c]; ++i) {
        const uint32_t n = slot * kSets + uint32_t(c * FG_PASSES + i); const fg_pass &p = plan_.pass[c][i]; if (p.inputs != kInputs[p.shader]) return fail("the plan and the shaders disagree");
        VkDescriptorSetAllocateInfo a{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO }; a.descriptorPool = pool_; a.descriptorSetCount = 1; a.pSetLayouts = &layout_[kind(p)]; if (vkAllocateDescriptorSets(d, &a, &sets_[n]) != VK_SUCCESS) return fail("a descriptor set");
        std::memcpy(static_cast<char *>(numbers_.mapped) + size_t(n) * kNumbers, p.number, sizeof(p.number));
    }
    if (net_) {
        const uint32_t dw = (width + 15) / 16, dh = (height + 15) / 16, size[4] = { width, height, 0, 0 }; const VkImageUsageFlags use = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT;
        if (!gpu.make(mixed_, width, height, VK_FORMAT_R8G8B8A8_UNORM, use) || !gpu.make(doubt_, dw, dh, VK_FORMAT_R8_UNORM, use)) return fail("no memory for frame generation");
        for (uint32_t slot = 0; slot < slots; ++slot) for (uint32_t i = 0; i < 2; ++i) {
            const uint32_t n = slot * kSets + 2 * FG_PASSES + i; VkDescriptorSetAllocateInfo a{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO }; a.descriptorPool = pool_; a.descriptorSetCount = 1; a.pSetLayouts = &layout_[kDoubt + i]; if (vkAllocateDescriptorSets(d, &a, &sets_[n]) != VK_SUCCESS) return fail("a descriptor set");
            std::memcpy(static_cast<char *>(numbers_.mapped) + size_t(n) * kNumbers, size, sizeof(size));
        }
    }
    if (fine) {
        const VkImageUsageFlags use = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT; for (Picture &p : aligned_) if (!gpu.make(p, width, height, VK_FORMAT_R8G8B8A8_UNORM, use)) return fail("no memory for frame generation");
        for (uint32_t slot = 0; slot < slots; ++slot) { VkDescriptorSetAllocateInfo a{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO }; a.descriptorPool = pool_; a.descriptorSetCount = 1; a.pSetLayouts = &layout_[kCalm]; if (vkAllocateDescriptorSets(d, &a, &sets_[slot * kSets + 2 * FG_PASSES + 2]) != VK_SUCCESS) return fail("a descriptor set"); }
    }
    fresh_ = true; number_ = -1; side_ = 0; calmed_ = -1; turn_ = 0;
    return true;
}

void Between::close() {
    if (!device_) return;
    const VkDevice d = device_->logicalDevice; vkDeviceWaitIdle(d); Gpu gpu; gpu.open(device_, VK_NULL_HANDLE);
    if (net_) fg_context_destroy(net_);
    net_ = nullptr; for (Picture &p : aligned_) gpu.destroy(p);
    gpu.destroy(mixed_); gpu.destroy(doubt_); for (Picture &p : image_) gpu.destroy(p);
    for (int s = 0; s < kShaders; ++s) { vkDestroyPipeline(d, pipe_[s], nullptr); vkDestroyPipelineLayout(d, pipeLayout_[s], nullptr); vkDestroyDescriptorSetLayout(d, layout_[s], nullptr); pipe_[s] = VK_NULL_HANDLE; pipeLayout_[s] = VK_NULL_HANDLE; layout_[s] = VK_NULL_HANDLE; }
    vkDestroyDescriptorPool(d, pool_, nullptr); vkDestroySampler(d, sampler_, nullptr); pool_ = VK_NULL_HANDLE; sampler_ = VK_NULL_HANDLE; numbers_.destroy(); numbers_ = {}; sets_.clear(); device_ = nullptr;
}

void Between::run(VkCommandBuffer cmd, uint32_t slot, int c, int from, int to) {
    for (int i = from; i < to; ++i) {
        const fg_pass &p = plan_.pass[c][i]; const uint32_t n = slot * kSets + uint32_t(c * FG_PASSES + i); const VkDescriptorSet set = sets_[n];
        const VkDescriptorBufferInfo b{ numbers_.buffer, VkDeviceSize(n) * kNumbers, sizeof(p.number) }; VkDescriptorImageInfo im[FG_INPUTS + 3]; VkWriteDescriptorSet w[FG_INPUTS + 4]; uint32_t count = 0; const int s = kind(p);
        const auto view = [&](int k) { return k < FG_WORK ? now_[k] : image_[k].view; };
        const auto put = [&](uint32_t binding, VkDescriptorType type) -> VkWriteDescriptorSet & { VkWriteDescriptorSet &x = w[count++]; x = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET }; x.dstSet = set; x.dstBinding = binding; x.descriptorCount = 1; x.descriptorType = type; return x; };
        put(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER).pBufferInfo = &b;
        for (int k = 0; k < p.inputs; ++k) { im[k] = { sampler_, view(p.input[k]), p.input[k] < FG_WORK ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL }; put(uint32_t(1 + k), VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER).pImageInfo = &im[k]; }
        if (s == kMixed) for (int k = 0; k < 2; ++k) { im[FG_INPUTS + k] = { sampler_, field_[k], VK_IMAGE_LAYOUT_GENERAL }; put(uint32_t(FG_INPUTS + 1 + k), VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER).pImageInfo = &im[FG_INPUTS + k]; }
        im[FG_INPUTS + 2] = { VK_NULL_HANDLE, view(p.output), VK_IMAGE_LAYOUT_GENERAL }; put(16, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE).pImageInfo = &im[FG_INPUTS + 2];
        vkUpdateDescriptorSets(device_->logicalDevice, count, w, 0, nullptr);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe_[s]); vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeLayout_[s], 0, 1, &set, 0, nullptr); vkCmdDispatch(cmd, p.across, p.down, 1);
        if (!p.alone) continue;
        const VkMemoryBarrier m{ VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT }; vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &m, 0, nullptr, 0, nullptr);
    }
}

void Between::calm(VkCommandBuffer cmd, uint32_t slot, int64_t number, int field, VkImageView after, const Calm &c) {
    const uint32_t n = slot * kSets + 2 * FG_PASSES + 2; const bool history = c.history && calmed_ == number - 1; Gpu::to(cmd, *c.out, VK_IMAGE_LAYOUT_GENERAL, true);
    struct { uint32_t width, height; float threshold, strength; uint32_t history; float scale; uint32_t rest[2]; } v{ c.out->width, c.out->height, .02f, 1, history, float(plan_.image[FG_GAME].width) / float(plan_.image[field].width), {} }; v.scale = v.scale > 3 ? 4 : v.scale > 1.5f ? 2 : 1; std::memcpy(static_cast<char *>(numbers_.mapped) + size_t(n) * kNumbers, &v, sizeof(v));
    const VkDescriptorBufferInfo b{ numbers_.buffer, VkDeviceSize(n) * kNumbers, sizeof(v) }; const VkImageLayout seen = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, own = VK_IMAGE_LAYOUT_GENERAL;
    const VkDescriptorImageInfo im[] = { { sampler_, after, seen }, { sampler_, c.earlier, seen }, { sampler_, aligned_[turn_].view, own }, { sampler_, image_[field].view, own }, { sampler_, c.first, seen }, { VK_NULL_HANDLE, c.out->view, own }, { VK_NULL_HANDLE, aligned_[turn_ ^ 1].view, own } };
    VkWriteDescriptorSet w[8]; for (uint32_t k = 0; k < 8; ++k) { w[k] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET }; w[k].dstSet = sets_[n]; w[k].dstBinding = k < 6 ? k : k + 10; w[k].descriptorCount = 1; w[k].descriptorType = !k ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : k < 6 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE; if (!k) w[k].pBufferInfo = &b; else w[k].pImageInfo = &im[k - 1]; }
    vkUpdateDescriptorSets(device_->logicalDevice, 8, w, 0, nullptr); const VkMemoryBarrier m{ VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT }; vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &m, 0, nullptr, 0, nullptr);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe_[kCalm]); vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeLayout_[kCalm], 0, 1, &sets_[n], 0, nullptr); vkCmdDispatch(cmd, (c.out->width + 7) / 8, (c.out->height + 7) / 8, 1);
    Gpu::to(cmd, *c.out, seen); turn_ ^= 1; calmed_ = number;
}
void Between::record(VkCommandBuffer cmd, uint32_t slot, int64_t number, VkImageView before, VkImageView after, float t, VkImageView out, const Calm *calm) {
    if (!device_ || slot >= slots_) return;
    if (fresh_) {                                      // (all zero: nothing has stood still yet)
        fresh_ = false;
        if (aligned_[0].image) for (Picture &p : aligned_) Gpu::to(cmd, p, VK_IMAGE_LAYOUT_GENERAL, true);
        for (int i = FG_WORK; i < plan_.images; ++i) { Gpu::to(cmd, image_[i], VK_IMAGE_LAYOUT_GENERAL, true); const VkClearColorValue zero{}; const VkImageSubresourceRange all{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 }; vkCmdClearColorImage(cmd, image_[i].image, VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &all); Gpu::to(cmd, image_[i], VK_IMAGE_LAYOUT_GENERAL); }
    } else { const VkMemoryBarrier m{ VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT }; vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &m, 0, nullptr, 0, nullptr); }
    int c = side_;
    if (number != number_) {
        const bool follows = number_ >= 0 && number == number_ + 1; c = follows ? 1 - side_ : side_;     // (then the earlier one's brightness is there already, on the other side)
        now_[FG_GAME + c] = after; now_[FG_GAME + 1 - c] = before;
        if (!follows) run(cmd, slot, 1 - c, 0, plan_.first[1 - c]);
        run(cmd, slot, c, 0, plan_.passes[c] - 1);
        if (calm && aligned_[0].image) this->calm(cmd, slot, number, plan_.pass[c][plan_.passes[c] - 1].input[2], after, *calm);
        side_ = c; number_ = number;
    }
    if (net_) { Gpu::to(cmd, mixed_, VK_IMAGE_LAYOUT_GENERAL, true); Gpu::to(cmd, doubt_, VK_IMAGE_LAYOUT_GENERAL, true); }
    if (calm && calmed_ == number) now_[FG_GAME + c] = after = calm->out->view;
    const int last = plan_.passes[c] - 1; now_[FG_OURS + c] = net_ ? mixed_.view : out;
    float *const numbers = reinterpret_cast<float *>(static_cast<char *>(numbers_.mapped) + size_t(slot * kSets + uint32_t(c * FG_PASSES + last)) * kNumbers); numbers[12] = t;
    if (net_) {                                        // its motion and mask at t
        const VkMemoryBarrier m{ VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT }; const auto wait = [&] { vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &m, 0, nullptr, 0, nullptr); };
        fg_frame_pair pair{}; pair.prev_color = before; pair.next_color = after; pair.t = t; pair.field_only = 1; wait(); fg_record_generate(net_, cmd, slot, FG_METHOD_NEURAL, &pair, out); wait();
        if (!fg_context_neural_field(net_, slot, &field_[0], &field_[1], &numbers[13], &numbers[14])) return;
    }
    run(cmd, slot, c, last, last + 1); if (!net_) return;
    for (uint32_t i = 0; i < 2; ++i) {                 // where it cannot be right, and the last word
        const VkMemoryBarrier m{ VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT }; vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &m, 0, nullptr, 0, nullptr);
        const uint32_t n = slot * kSets + 2 * FG_PASSES + i; const VkDescriptorBufferInfo b{ numbers_.buffer, VkDeviceSize(n) * kNumbers, 16 };
        const VkDescriptorImageInfo im[] = { { sampler_, mixed_.view, VK_IMAGE_LAYOUT_GENERAL }, { sampler_, before, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }, { sampler_, doubt_.view, VK_IMAGE_LAYOUT_GENERAL }, { VK_NULL_HANDLE, i ? out : doubt_.view, VK_IMAGE_LAYOUT_GENERAL } };
        VkWriteDescriptorSet w[5]; const uint32_t inputs = uint32_t(kInputs[kDoubt + i]);
        for (uint32_t k = 0; k < inputs + 2; ++k) { w[k] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET }; w[k].dstSet = sets_[n]; w[k].dstBinding = k <= inputs ? k : 16; w[k].descriptorCount = 1; w[k].descriptorType = !k ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : k <= inputs ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE; if (!k) w[k].pBufferInfo = &b; else w[k].pImageInfo = &im[k <= inputs ? k - 1 : 3]; }
        vkUpdateDescriptorSets(device_->logicalDevice, inputs + 2, w, 0, nullptr); vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe_[kDoubt + i]); vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeLayout_[kDoubt + i], 0, 1, &sets_[n], 0, nullptr);
        const Picture &size = i ? mixed_ : doubt_; vkCmdDispatch(cmd, (size.width + 7) / 8, (size.height + 7) / 8, 1);
    }
}

}  // namespace vey
