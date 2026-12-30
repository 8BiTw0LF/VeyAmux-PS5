// VeyAmux's own frame generation for games, run on a PC exactly as the PS5 will: the same list of passes (framegen/veyamux/plan.c) and the
// same SPIR-V its PS5 code was made from. A hold-out test as in VeyAmux for Linux (veyamux-fg-test): of a 60 fps clip only every other
// picture is given, and the one made between two of them is compared with the real one.
//   FG_PANEL=1 (or 2: as if the shader did not know): with the small panel on every picture that was shown, as in a game; its own place does not count
//   tools/fg-quality.sh CLIP.rgba WIDTH HEIGHT [PICTURES] [OUT.ppm]          raw RGBA pictures, 512 x 384 and up
// Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later
#include <vulkan/vulkan.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
#include "../framegen/veyamux/plan.h"
#define OK(x) do { const VkResult r = (x); if (r != VK_SUCCESS) { std::fprintf(stderr, "%s: %d\n", #x, int(r)); std::exit(1); } } while (0)
static VkDevice dev; static VkPhysicalDeviceMemoryProperties props;
static uint32_t kind(uint32_t bits, VkMemoryPropertyFlags want) { for (uint32_t i = 0; i < props.memoryTypeCount; ++i) if (bits >> i & 1 && (props.memoryTypes[i].propertyFlags & want) == want) return i; std::exit(1); }
struct Buffer { VkBuffer b; void *at; };
static Buffer buffer(size_t n, VkBufferUsageFlags use) {
    Buffer o; VkBufferCreateInfo i{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO }; i.size = n; i.usage = use; OK(vkCreateBuffer(dev, &i, nullptr, &o.b)); VkMemoryRequirements r; vkGetBufferMemoryRequirements(dev, o.b, &r);
    VkMemoryAllocateInfo a{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; a.allocationSize = r.size; a.memoryTypeIndex = kind(r.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    VkDeviceMemory m; OK(vkAllocateMemory(dev, &a, nullptr, &m)); OK(vkBindBufferMemory(dev, o.b, m, 0)); OK(vkMapMemory(dev, m, 0, VK_WHOLE_SIZE, 0, &o.at)); return o;
}
int main(int argc, char **argv) {
    if (argc < 5) return 2;
    const std::string shaders = argv[1]; const uint32_t W = uint32_t(atoi(argv[3])), H = uint32_t(atoi(argv[4])); const int most = argc > 5 ? atoi(argv[5]) : 24; const char *out = argc > 6 ? argv[6] : nullptr;
    fg_plan plan; if (fg_plan_make(&plan, W, H)) { std::puts("not a size this is made for"); return 1; }
    std::ifstream clip(argv[2], std::ios::binary); std::vector<std::vector<uint8_t>> pictures;
    for (std::vector<uint8_t> p(size_t(W) * H * 4); int(pictures.size()) < 2 * most + 1 && clip.read(reinterpret_cast<char *>(p.data()), std::streamsize(p.size()));) pictures.push_back(p);
    VkApplicationInfo app{ VK_STRUCTURE_TYPE_APPLICATION_INFO }; app.apiVersion = VK_API_VERSION_1_1; VkInstanceCreateInfo ii{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO }; ii.pApplicationInfo = &app; VkInstance in; OK(vkCreateInstance(&ii, nullptr, &in));
    uint32_t n = 1; VkPhysicalDevice gpu; vkEnumeratePhysicalDevices(in, &n, &gpu); vkGetPhysicalDeviceMemoryProperties(gpu, &props);
    const float one = 1; VkDeviceQueueCreateInfo q{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO }; q.queueCount = 1; q.pQueuePriorities = &one; VkPhysicalDeviceFeatures f{}; f.shaderStorageImageWriteWithoutFormat = f.shaderStorageImageReadWithoutFormat = f.shaderStorageImageExtendedFormats = VK_TRUE;
    VkDeviceCreateInfo di{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO }; di.queueCreateInfoCount = 1; di.pQueueCreateInfos = &q; di.pEnabledFeatures = &f; OK(vkCreateDevice(gpu, &di, nullptr, &dev)); VkQueue queue; vkGetDeviceQueue(dev, 0, 0, &queue);
    VkCommandPoolCreateInfo cp{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO }; cp.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; VkCommandPool pool; OK(vkCreateCommandPool(dev, &cp, nullptr, &pool));
    VkCommandBufferAllocateInfo ca{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO }; ca.commandPool = pool; ca.commandBufferCount = 1; VkCommandBuffer cb; OK(vkAllocateCommandBuffers(dev, &ca, &cb));
    const VkFormat formats[] = { VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8_UNORM, VK_FORMAT_R16_SFLOAT, VK_FORMAT_R16G16B16A16_SFLOAT };
    std::vector<VkImage> images; std::vector<VkImageView> views;
    for (int i = 0; i < plan.images; ++i) {
        VkImageCreateInfo c{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO }; c.imageType = VK_IMAGE_TYPE_2D; c.format = formats[plan.image[i].format]; c.extent = { plan.image[i].width, plan.image[i].height, 1 }; c.mipLevels = c.arrayLayers = 1; c.samples = VK_SAMPLE_COUNT_1_BIT;
        c.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT; VkImage im; OK(vkCreateImage(dev, &c, nullptr, &im)); VkMemoryRequirements r; vkGetImageMemoryRequirements(dev, im, &r);
        VkMemoryAllocateInfo a{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; a.allocationSize = r.size; a.memoryTypeIndex = kind(r.memoryTypeBits, 0); VkDeviceMemory m; OK(vkAllocateMemory(dev, &a, nullptr, &m)); OK(vkBindImageMemory(dev, im, m, 0));
        VkImageViewCreateInfo v{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO }; v.image = im; v.viewType = VK_IMAGE_VIEW_TYPE_2D; v.format = c.format; v.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 }; VkImageView view; OK(vkCreateImageView(dev, &v, nullptr, &view)); images.push_back(im); views.push_back(view);
    }
    VkSamplerCreateInfo si{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO }; si.magFilter = si.minFilter = VK_FILTER_LINEAR; si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; VkSampler smp; OK(vkCreateSampler(dev, &si, nullptr, &smp));
    static const char *const names[] = { "luma", "flow", "fill", "select", "still", "held", "cut", "between" }; static const int inputs[] = { 1, 3, 1, 3, 2, 1, 3, 6 }; VkDescriptorSetLayout sl[FG_SHADERS]; VkPipelineLayout pl[FG_SHADERS]; VkPipeline pipe[FG_SHADERS];
    for (int s = 0; s < FG_SHADERS; ++s) {
        std::vector<VkDescriptorSetLayoutBinding> b{ { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr }, { 16, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr } }; for (int k = 0; k < inputs[s]; ++k) b.push_back({ uint32_t(1 + k), VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr });
        VkDescriptorSetLayoutCreateInfo l{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO }; l.bindingCount = uint32_t(b.size()); l.pBindings = b.data(); OK(vkCreateDescriptorSetLayout(dev, &l, nullptr, &sl[s]));
        VkPipelineLayoutCreateInfo p{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO }; p.setLayoutCount = 1; p.pSetLayouts = &sl[s]; OK(vkCreatePipelineLayout(dev, &p, nullptr, &pl[s]));
        std::ifstream file(shaders + names[s] + ".spv", std::ios::binary); std::vector<char> code((std::istreambuf_iterator<char>(file)), {}); VkShaderModuleCreateInfo m{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO }; m.codeSize = code.size(); m.pCode = reinterpret_cast<const uint32_t *>(code.data()); VkShaderModule mod; OK(vkCreateShaderModule(dev, &m, nullptr, &mod));
        VkComputePipelineCreateInfo c{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO }; c.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, mod, "main", nullptr }; c.layout = pl[s]; OK(vkCreateComputePipelines(dev, VK_NULL_HANDLE, 1, &c, nullptr, &pipe[s]));
    }
    const VkDescriptorPoolSize sizes[] = { { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 100 }, { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 100 }, { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 400 } }; VkDescriptorPoolCreateInfo dp{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO }; dp.maxSets = 100; dp.poolSizeCount = 3; dp.pPoolSizes = sizes; VkDescriptorPool sets; OK(vkCreateDescriptorPool(dev, &dp, nullptr, &sets));
    Buffer numbers = buffer(2 * FG_PASSES * 256, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT), carry = buffer(size_t(W) * H * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT); VkDescriptorSet set[2][FG_PASSES];
    for (int c = 0; c < 2; ++c) for (int i = 0; i < plan.passes[c]; ++i) {
        const fg_pass &p = plan.pass[c][i]; const size_t at = size_t(c * FG_PASSES + i) * 256; std::memcpy(static_cast<char *>(numbers.at) + at, p.number, sizeof(p.number)); if (const char *t = std::getenv("FG_TRY")) if (p.shader == FG_BETWEEN) { int k; float v; int used; for (const char *q = t; std::sscanf(q, "%d=%f%n", &k, &v, &used) == 2; q += used + (q[used] == ',')) static_cast<float *>(static_cast<void *>(static_cast<char *>(numbers.at) + at))[k] = v; }
        VkDescriptorSetAllocateInfo a{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO }; a.descriptorPool = sets; a.descriptorSetCount = 1; a.pSetLayouts = &sl[p.shader]; OK(vkAllocateDescriptorSets(dev, &a, &set[c][i]));
        VkDescriptorBufferInfo bi{ numbers.b, at, 64 }; VkDescriptorImageInfo ima[FG_INPUTS + 1]; std::vector<VkWriteDescriptorSet> w; const auto put = [&](uint32_t b, VkDescriptorType t, const VkDescriptorImageInfo *im, const VkDescriptorBufferInfo *bu) { VkWriteDescriptorSet x{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET }; x.dstSet = set[c][i]; x.dstBinding = b; x.descriptorCount = 1; x.descriptorType = t; x.pImageInfo = im; x.pBufferInfo = bu; w.push_back(x); };
        if (p.inputs != inputs[p.shader]) { std::puts("the plan and the shader disagree"); return 1; }
        put(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr, &bi); for (int k = 0; k < p.inputs; ++k) { ima[k] = { smp, views[p.input[k]], VK_IMAGE_LAYOUT_GENERAL }; if (p.input[k] == p.output) { std::puts("a pass reads what it writes"); return 1; } put(uint32_t(1 + k), VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &ima[k], nullptr); }
        ima[FG_INPUTS] = { VK_NULL_HANDLE, views[p.output], VK_IMAGE_LAYOUT_GENERAL }; put(16, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &ima[FG_INPUTS], nullptr); vkUpdateDescriptorSets(dev, uint32_t(w.size()), w.data(), 0, nullptr);
    }
    const auto begin = [&] { VkCommandBufferBeginInfo b{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO }; OK(vkBeginCommandBuffer(cb, &b)); }; const auto wait = [&] { VkMemoryBarrier b{ VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT }; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &b, 0, nullptr, 0, nullptr); };
    const auto go = [&] { OK(vkEndCommandBuffer(cb)); VkSubmitInfo s{ VK_STRUCTURE_TYPE_SUBMIT_INFO }; s.commandBufferCount = 1; s.pCommandBuffers = &cb; OK(vkQueueSubmit(queue, 1, &s, VK_NULL_HANDLE)); OK(vkQueueWaitIdle(queue)); };
    begin(); for (VkImage im : images) { VkImageMemoryBarrier b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER }; b.newLayout = VK_IMAGE_LAYOUT_GENERAL; b.image = im; b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 }; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b); VkClearColorValue zero{}; vkCmdClearColorImage(cb, im, VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &b.subresourceRange); } go();
    VkBufferImageCopy whole{}; whole.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }; whole.imageExtent = { W, H, 1 };
    double near = 0, nearly = 0, nears = 0, se = 0, count = 0, seMove = 0, moved = 0, seMix = 0, seMixMove = 0; int made = 0;
    const int panel = std::getenv("FG_PANEL") ? std::atoi(std::getenv("FG_PANEL")) : 0; const uint32_t part = H < 1080 ? 2 : H / 540, top = 16 * part, end[2] = { (16 + 128) * part, (16 + 32) * part };
    if (panel == 1) for (int c = 0; c < 2; ++c) for (int i = 0; i < plan.passes[c]; ++i) if (plan.pass[c][i].shader == FG_BETWEEN) { float *const n = reinterpret_cast<float *>(static_cast<char *>(numbers.at) + size_t(c * FG_PASSES + i) * 256); n[13] = float(top); n[14] = float(end[0]); n[15] = float(end[1]); }
    for (size_t t = 0; t < pictures.size(); t += 2) {
        const int c = int(t / 2 & 1); std::memcpy(carry.at, pictures[t].data(), pictures[t].size());
        begin(); vkCmdCopyBufferToImage(cb, carry.b, images[size_t(FG_GAME + c)], VK_IMAGE_LAYOUT_GENERAL, 1, &whole); wait();
        for (int i = 0; i < (t ? plan.passes[c] : plan.first[c]); ++i) { const fg_pass &p = plan.pass[c][i]; vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipe[p.shader]); vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pl[p.shader], 0, 1, &set[c][i], 0, nullptr); vkCmdDispatch(cb, p.across, p.down, 1); if (p.alone) wait(); }
        go();
        const auto paint = [&](uint8_t *to) { for (uint32_t y = top; y < end[1]; ++y) for (uint32_t x = top; x < end[0]; ++x) { uint8_t *const d = to + (size_t(y) * W + x) * 4; const bool dot = (x / 8 * 7 + y / 8 * 5 + t) % 3 == 0; d[0] = d[1] = d[2] = dot ? 255 : 8; } };
        if (panel && !t) { std::memcpy(carry.at, pictures[t].data(), pictures[t].size()); paint(static_cast<uint8_t *>(carry.at)); begin(); vkCmdCopyBufferToImage(cb, carry.b, images[size_t(FG_GAME + c)], VK_IMAGE_LAYOUT_GENERAL, 1, &whole); go(); }
        if (!t) continue;
        begin(); vkCmdCopyImageToBuffer(cb, images[size_t(FG_OURS + c)], VK_IMAGE_LAYOUT_GENERAL, carry.b, 1, &whole); go(); const uint8_t *g = static_cast<const uint8_t *>(carry.at); const auto &a = pictures[t - 2], &r = pictures[t - 1], &b = pictures[t];
        if (++made == most / 2 && out) { FILE *f = std::fopen(out, "wb"); std::fprintf(f, "P6\n%u %u\n255\n", W, H); for (size_t i = 0; i < r.size(); i += 4) std::fwrite(g + i, 1, 3, f); std::fclose(f); }
        std::vector<uint8_t> mine(g, g + (panel ? r.size() : 0));
        if (panel) { std::memcpy(carry.at, pictures[t].data(), pictures[t].size()); paint(static_cast<uint8_t *>(carry.at)); begin(); vkCmdCopyBufferToImage(cb, carry.b, images[size_t(FG_GAME + c)], VK_IMAGE_LAYOUT_GENERAL, 1, &whole); go(); g = mine.data(); }
        if (made <= 4) continue;                       // (as in the Linux version's test: the first ones are left out of the score)
        if (panel) { const uint32_t reach = 60; near = 0; for (uint32_t y = 0; y < end[1] + reach; ++y) for (uint32_t x = 0; x < end[0] + reach; ++x) { if (x >= top && y >= top && x < end[0] && y < end[1]) continue; for (size_t k = 0; k < 3; ++k) { const double e = double(g[(size_t(y) * W + x) * 4 + k]) - r[(size_t(y) * W + x) * 4 + k]; near += e * e; ++nears; } } nearly += near; }
        for (size_t i = 0; i < r.size(); i += 4) { double e = 0, m = 0; bool move = true; int da = 0, db = 0; for (size_t k = i; k < i + 3; ++k) { const double x = double(g[k]) - r[k], y = (a[k] + b[k]) * .5 - r[k]; e += x * x; m += y * y; da = std::max(da, std::abs(a[k] - r[k])); db = std::max(db, std::abs(b[k] - r[k])); } move = da > 4 && db > 4; se += e; seMix += m; count += 3; if (move) { seMove += e; seMixMove += m; moved += 3; } }
    }
    const auto db = [](double s, double k) { return s > 0 ? 10 * std::log10(255. * 255. / (s / k)) : 99.; };
    std::printf("%d pictures, the last %d: %.2f dB, moving parts %.2f dB (the two pictures mixed: %.2f / %.2f)\n", made, std::max(0, made - 4), db(se, count), db(seMove, moved), db(seMix, count), db(seMixMove, moved)); if (panel) std::printf("beside the panel: %.2f dB\n", db(nearly, nears)); return 0;
}
