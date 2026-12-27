// See webgpu_vk.h. Only what the scene calls is here, and it may assume what the scene does: one encoder at a time, attachments that are
// also sampled lie ready for sampling outside a pass, large buffers are written once, before anything uses them.
#include "webgpu_vk.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <vector>

using namespace abyssal;

namespace {
struct Memory { VkDeviceMemory memory = VK_NULL_HANDLE; void *at = nullptr; };
struct Trash { VkBuffer buffer; Memory memory; };
struct Made { const char *name; int number; std::vector<std::pair<const char *, double>> constants; std::vector<std::pair<uint32_t, VkDescriptorType>> bindings; };
const std::vector<Made> &made() { static const std::vector<Made> all{
#include "shaders.inc"
    }; return all; }
std::string text(WGPUStringView v) { return v.data ? std::string(v.data, v.length == WGPU_STRLEN ? std::strlen(v.data) : v.length) : std::string(); }
VkFormat format(WGPUTextureFormat f) {
    switch (f) { case WGPUTextureFormat_RGBA16Float: return VK_FORMAT_R16G16B16A16_SFLOAT; case WGPUTextureFormat_Depth32Float: return VK_FORMAT_D32_SFLOAT; case WGPUTextureFormat_RG8Unorm: return VK_FORMAT_R8G8_UNORM; default: return VK_FORMAT_R8G8B8A8_UNORM; }
}
VkFormat format(WGPUVertexFormat f) {
    switch (f) { case WGPUVertexFormat_Float32x3: return VK_FORMAT_R32G32B32_SFLOAT; case WGPUVertexFormat_Snorm8x4: return VK_FORMAT_R8G8B8A8_SNORM; case WGPUVertexFormat_Unorm8x4: return VK_FORMAT_R8G8B8A8_UNORM; default: return VK_FORMAT_R32G32B32A32_SFLOAT; }
}
constexpr VkBufferUsageFlags kAnyBuffer = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
}

struct WGPUDeviceImpl {
    GpuSetup on; VkPhysicalDeviceMemoryProperties memory{}; std::string *error = nullptr; VkCommandPool commands = VK_NULL_HANDLE; VkDescriptorPool sets = VK_NULL_HANDLE;
    struct Flight { VkFence fence; VkCommandBuffer list[2]; std::vector<Trash> trash; }; std::vector<Flight> flights;
    VkCommandBuffer before = VK_NULL_HANDLE; std::vector<Trash> trash; VkDeviceSize waiting = 0;         // what goes ahead of the next submission
    // nothing of these is given back before the device closes
    std::vector<VkPipeline> pipelines; std::vector<VkPipelineLayout> layouts; std::vector<VkDescriptorSetLayout> setLayouts; std::vector<VkSampler> samplers; std::vector<VkShaderModule> modules;
    void fail(const char *what, int code) { char t[160]; std::snprintf(t, sizeof(t), "%s (%d)", what, code); if (error && error->empty()) *error = t; }
    bool ok(VkResult r, const char *what) { if (r != VK_SUCCESS) fail(what, r); return r == VK_SUCCESS; }
    uint32_t kind(uint32_t bits, VkMemoryPropertyFlags want) const { for (uint32_t i = 0; i < memory.memoryTypeCount; ++i) if (bits >> i & 1 && (memory.memoryTypes[i].propertyFlags & want) == want) return i; return ~0u; }
    bool room(const VkMemoryRequirements &r, std::initializer_list<VkMemoryPropertyFlags> wishes, Memory &out) {
        for (const VkMemoryPropertyFlags w : wishes) {
            const uint32_t k = kind(r.memoryTypeBits, w); if (k == ~0u) continue;
            VkMemoryAllocateInfo a{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; a.allocationSize = r.size; a.memoryTypeIndex = k;
            if (vkAllocateMemory(on.device, &a, nullptr, &out.memory) != VK_SUCCESS) continue;
            const VkMemoryPropertyFlags has = memory.memoryTypes[k].propertyFlags; if ((has & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) && (has & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) vkMapMemory(on.device, out.memory, 0, VK_WHOLE_SIZE, 0, &out.at);
            return true;
        }
        fail("out of graphics memory", int(r.size >> 20)); return false;
    }
    bool buffer(VkDeviceSize size, VkBufferUsageFlags use, bool forReading, VkBuffer &b, Memory &m) {
        VkBufferCreateInfo c{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO }; c.size = size; c.usage = use; if (!ok(vkCreateBuffer(on.device, &c, nullptr, &b), "a buffer")) return false;
        VkMemoryRequirements r; vkGetBufferMemoryRequirements(on.device, b, &r); constexpr VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        const bool got = forReading ? room(r, { host | VK_MEMORY_PROPERTY_HOST_CACHED_BIT, host }, m) : room(r, { host | VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT }, m);
        return got && ok(vkBindBufferMemory(on.device, b, m.memory, 0), "a buffer's memory");
    }
    void drop(std::vector<Trash> &all) { for (Trash &t : all) { vkDestroyBuffer(on.device, t.buffer, nullptr); vkFreeMemory(on.device, t.memory.memory, nullptr); } all.clear(); }
    VkCommandBuffer list() {
        VkCommandBufferAllocateInfo a{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO }; a.commandPool = commands; a.commandBufferCount = 1; VkCommandBuffer c = VK_NULL_HANDLE; ok(vkAllocateCommandBuffers(on.device, &a, &c), "a command buffer");
        VkCommandBufferBeginInfo b{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO }; b.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT; vkBeginCommandBuffer(c, &b); return c;
    }
    VkCommandBuffer ahead() { if (!before) before = list(); return before; }
    static void all(VkCommandBuffer c) { VkMemoryBarrier b{ VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT }; vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &b, 0, nullptr, 0, nullptr); }
    void submit(VkCommandBuffer main) {
        tidy(false); Flight f{}; uint32_t n = 0; VkCommandBuffer go[2];
        if (before) { all(before); vkEndCommandBuffer(before); f.list[0] = go[n++] = before; before = VK_NULL_HANDLE; }
        if (main) f.list[1] = go[n++] = main;
        if (!n) return;
        f.trash.swap(trash); waiting = 0; VkFenceCreateInfo fc{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO }; vkCreateFence(on.device, &fc, nullptr, &f.fence);
        VkSubmitInfo s{ VK_STRUCTURE_TYPE_SUBMIT_INFO }; s.commandBufferCount = n; s.pCommandBuffers = go; if (!ok(vkQueueSubmit(on.queue, 1, &s, f.fence), "a submission")) return;     // (then nothing of it is given back: it may still be looked at)
        flights.push_back(std::move(f));
    }
    void tidy(bool wait) {
        for (size_t i = 0; i < flights.size();) {
            Flight &f = flights[i]; if (wait) ok(vkWaitForFences(on.device, 1, &f.fence, VK_TRUE, 10ull * 1000 * 1000 * 1000), "the graphics chip does not answer"); else if (vkGetFenceStatus(on.device, f.fence) != VK_SUCCESS) { ++i; continue; }
            if (vkGetFenceStatus(on.device, f.fence) != VK_SUCCESS) { ++i; continue; }
            vkDestroyFence(on.device, f.fence, nullptr); for (VkCommandBuffer c : f.list) if (c) vkFreeCommandBuffers(on.device, commands, 1, &c);
            drop(f.trash); flights.erase(flights.begin() + long(i));
        }
    }
    void later(Trash t, VkDeviceSize size) { trash.push_back(t); if ((waiting += size) > (64u << 20)) { submit(VK_NULL_HANDLE); tidy(true); } }
};
struct WGPUBufferImpl { WGPUDevice d; VkBuffer b = VK_NULL_HANDLE; Memory m; uint64_t size = 0; };
struct WGPUTextureImpl {
    WGPUDevice d; VkImage i = VK_NULL_HANDLE; Memory m; VkFormat f; uint32_t w, h, z, mips; VkSampleCountFlagBits samples; VkImageAspectFlags aspect; bool sampled;
    VkImageLayout rest() const { return sampled ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : aspect == VK_IMAGE_ASPECT_DEPTH_BIT ? VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; }
    void to(VkCommandBuffer c, VkImageLayout from, VkImageLayout into, uint32_t mip, uint32_t count) const {
        VkImageMemoryBarrier b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER }; b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT; b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT; b.oldLayout = from; b.newLayout = into; b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = i; b.subresourceRange = { aspect, mip, count, 0, 1 }; vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    }
};
struct WGPUTextureViewImpl { WGPUTexture t; VkImageView v = VK_NULL_HANDLE; uint32_t mip, count; };
struct WGPUSamplerImpl { VkSampler s; };
struct WGPUShaderModuleImpl { std::string name; };
struct WGPUBindGroupLayoutImpl { VkDescriptorSetLayout l = VK_NULL_HANDLE; std::map<uint32_t, VkDescriptorType> types; };
struct WGPUPipelineLayoutImpl { VkPipelineLayout l; WGPUBindGroupLayoutImpl *set; };
struct WGPURenderPipelineImpl { VkPipeline p; WGPUPipelineLayoutImpl *l; };
struct WGPUComputePipelineImpl { VkPipeline p; WGPUPipelineLayoutImpl *l; };
struct WGPUBindGroupImpl { WGPUDevice d; VkDescriptorSet s = VK_NULL_HANDLE; };
struct WGPUCommandEncoderImpl { WGPUDevice d; VkCommandBuffer c; };
struct WGPUCommandBufferImpl { VkCommandBuffer c; };
struct WGPURenderPassEncoderImpl { WGPUDevice d; VkCommandBuffer c; WGPUTextureView views[3]; VkImageLayout during[3]; WGPURenderPipeline p; WGPUBindGroup g; bool bound; };
struct WGPUComputePassEncoderImpl { VkCommandBuffer c; WGPUComputePipeline p; };
struct WGPUQueueImpl { };                          // (the device itself, by another name)

namespace {
WGPUDevice owner(WGPUQueue q) { return reinterpret_cast<WGPUDevice>(q); }
WGPUBindGroupLayoutImpl *setLayout(WGPUDevice d, const std::map<uint32_t, VkDescriptorType> &types) {
    auto *l = new WGPUBindGroupLayoutImpl; l->types = types; std::vector<VkDescriptorSetLayoutBinding> b; for (const auto &t : types) b.push_back({ t.first, t.second, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT, nullptr });
    VkDescriptorSetLayoutCreateInfo c{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO }; c.bindingCount = uint32_t(b.size()); c.pBindings = b.data(); d->ok(vkCreateDescriptorSetLayout(d->on.device, &c, nullptr, &l->l), "a layout"); d->setLayouts.push_back(l->l); return l;
}
WGPUPipelineLayoutImpl *layout(WGPUDevice d, WGPUBindGroupLayoutImpl *set) {
    auto *l = new WGPUPipelineLayoutImpl{ VK_NULL_HANDLE, set }; VkPipelineLayoutCreateInfo c{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO }; c.setLayoutCount = 1; c.pSetLayouts = &set->l; d->ok(vkCreatePipelineLayout(d->on.device, &c, nullptr, &l->l), "a pipeline's layout"); d->layouts.push_back(l->l); return l;
}
const Made *find(const std::string &name, size_t count, const WGPUConstantEntry *constants) {
    for (const Made &m : made()) {
        if (name != m.name || m.constants.size() != count) continue;
        bool same = true; for (size_t i = 0; i < count; ++i) { bool there = false; for (const auto &c : m.constants) there |= text(constants[i].key) == c.first && constants[i].value == c.second; same &= there; }
        if (same) return &m;
    }
    return nullptr;
}
VkShaderModule load(WGPUDevice d, const Made &m) {
    std::ifstream f(d->on.shaders + m.name + std::to_string(m.number) + ".spv", std::ios::binary); const std::vector<char> code{ std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>() };
    if (code.size() < 20 || code.size() % 4) { d->fail(("the shader " + std::string(m.name) + " is missing").c_str(), int(code.size())); return VK_NULL_HANDLE; }
    std::vector<uint32_t> words(code.size() / 4); std::memcpy(words.data(), code.data(), code.size()); VkShaderModuleCreateInfo c{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO }; c.codeSize = code.size(); c.pCode = words.data(); VkShaderModule s = VK_NULL_HANDLE;
    d->ok(vkCreateShaderModule(d->on.device, &c, nullptr, &s), "a shader"); d->modules.push_back(s); return s;
}
WGPUPipelineLayoutImpl *automatic(WGPUDevice d, const Made &m) { return layout(d, setLayout(d, { m.bindings.begin(), m.bindings.end() })); }
std::recursive_mutex gQueue; PFN_vkQueueSubmit gSubmit; PFN_vkQueuePresentKHR gPresent; PFN_vkQueueWaitIdle gIdle; PFN_vkDeviceWaitIdle gDeviceIdle;
}

namespace abyssal {
std::recursive_mutex &queueLock() { return gQueue; }
void lockQueues() {
    if (gSubmit) return;
    gSubmit = vkQueueSubmit; gPresent = vkQueuePresentKHR; gIdle = vkQueueWaitIdle; gDeviceIdle = vkDeviceWaitIdle;
    vkQueueSubmit = [](VkQueue q, uint32_t n, const VkSubmitInfo *s, VkFence f) -> VkResult { std::lock_guard l(gQueue); return gSubmit(q, n, s, f); };
    if (gPresent) vkQueuePresentKHR = [](VkQueue q, const VkPresentInfoKHR *p) -> VkResult { std::lock_guard l(gQueue); return gPresent(q, p); };
    vkQueueWaitIdle = [](VkQueue q) -> VkResult { std::lock_guard l(gQueue); return gIdle(q); };
    vkDeviceWaitIdle = [](VkDevice d) -> VkResult { std::lock_guard l(gQueue); return gDeviceIdle(d); };
}
WGPUDevice gpuOpen(const GpuSetup &setup, std::string *error) {
    auto *d = new WGPUDeviceImpl; d->on = setup; d->error = error; vkGetPhysicalDeviceMemoryProperties(setup.physical, &d->memory);
    VkCommandPoolCreateInfo c{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO }; c.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT; c.queueFamilyIndex = setup.family; d->ok(vkCreateCommandPool(setup.device, &c, nullptr, &d->commands), "a command pool");
    const VkDescriptorPoolSize sizes[] = { { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 64 }, { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 16 }, { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 400 }, { VK_DESCRIPTOR_TYPE_SAMPLER, 200 } };
    VkDescriptorPoolCreateInfo p{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO }; p.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT; p.maxSets = 128; p.poolSizeCount = 4; p.pPoolSizes = sizes; d->ok(vkCreateDescriptorPool(setup.device, &p, nullptr, &d->sets), "a descriptor pool");
    return d;
}
void gpuWait(WGPUDevice d) { d->submit(VK_NULL_HANDLE); d->tidy(true); }
void gpuClose(WGPUDevice d) {
    if (!d) return;
    gpuWait(d); const VkDevice v = d->on.device;
    for (auto x : d->pipelines) vkDestroyPipeline(v, x, nullptr);
    for (auto x : d->layouts) vkDestroyPipelineLayout(v, x, nullptr);
    for (auto x : d->setLayouts) vkDestroyDescriptorSetLayout(v, x, nullptr);
    for (auto x : d->samplers) vkDestroySampler(v, x, nullptr);
    for (auto x : d->modules) vkDestroyShaderModule(v, x, nullptr);
    d->drop(d->trash); vkDestroyDescriptorPool(v, d->sets, nullptr); vkDestroyCommandPool(v, d->commands, nullptr); delete d;
}
VkImage gpuImage(WGPUTexture t) { return t->i; }
}

extern "C" {
WGPUQueue wgpuDeviceGetQueue(WGPUDevice d) { return reinterpret_cast<WGPUQueue>(d); }

WGPUBuffer wgpuDeviceCreateBuffer(WGPUDevice d, const WGPUBufferDescriptor *c) {
    auto *b = new WGPUBufferImpl{ d }; b->size = c->size; VkBufferUsageFlags use = kAnyBuffer;
    if (c->usage & WGPUBufferUsage_Uniform) use |= VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    if (c->usage & WGPUBufferUsage_Storage) use |= VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    if (c->usage & WGPUBufferUsage_Vertex) use |= VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    if (c->usage & WGPUBufferUsage_Index) use |= VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
    d->buffer(c->size, use, (c->usage & WGPUBufferUsage_MapRead) != 0, b->b, b->m); return b;
}
void wgpuBufferDestroy(WGPUBuffer b) { if (!b->b) return; vkDestroyBuffer(b->d->on.device, b->b, nullptr); vkFreeMemory(b->d->on.device, b->m.memory, nullptr); b->b = VK_NULL_HANDLE; }     // (the scene waits before it does this)
void wgpuBufferRelease(WGPUBuffer b) { wgpuBufferDestroy(b); delete b; }
void wgpuQueueWriteBuffer(WGPUQueue q, WGPUBuffer b, uint64_t at, const void *data, size_t size) {
    const WGPUDevice d = owner(q); if (!b->b || at + size > b->size) { d->fail("a write past the end", int(size)); return; }
    if (size <= 1024) { VkCommandBuffer c = d->ahead(); WGPUDeviceImpl::all(c); vkCmdUpdateBuffer(c, b->b, at, size, data); WGPUDeviceImpl::all(c); return; }
    if (b->m.at) { std::memcpy(static_cast<char *>(b->m.at) + at, data, size); return; }       // (large: written once, before it is used)
    for (size_t done = 0; done < size;) {
        const size_t n = std::min<size_t>(size - done, 16u << 20); Trash t{}; if (!d->buffer(n, kAnyBuffer, true, t.buffer, t.memory) || !t.memory.at) return;
        std::memcpy(t.memory.at, static_cast<const char *>(data) + done, n); const VkBufferCopy r{ 0, at + done, n }; vkCmdCopyBuffer(d->ahead(), t.buffer, b->b, 1, &r); d->later(t, n); done += n;
    }
}
WGPUTexture wgpuDeviceCreateTexture(WGPUDevice d, const WGPUTextureDescriptor *c) {
    auto *t = new WGPUTextureImpl{ d }; const bool depth = c->format == WGPUTextureFormat_Depth32Float, solid = c->dimension == WGPUTextureDimension_3D;
    t->f = format(c->format); t->w = c->size.width; t->h = c->size.height; t->z = solid ? c->size.depthOrArrayLayers : 1; t->mips = c->mipLevelCount; t->samples = VkSampleCountFlagBits(c->sampleCount); t->aspect = depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    t->sampled = (c->usage & (WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopySrc)) != 0;
    VkImageCreateInfo i{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO }; i.imageType = solid ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D; i.format = t->f; i.extent = { t->w, t->h, t->z }; i.mipLevels = t->mips; i.arrayLayers = 1; i.samples = t->samples;
    if (t->sampled) i.usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
    if (c->usage & WGPUTextureUsage_CopyDst) i.usage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (c->usage & WGPUTextureUsage_CopySrc) i.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if (c->usage & WGPUTextureUsage_RenderAttachment) i.usage |= depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    if (!d->ok(vkCreateImage(d->on.device, &i, nullptr, &t->i), "a picture")) return t;
    VkMemoryRequirements r; vkGetImageMemoryRequirements(d->on.device, t->i, &r); if (!d->room(r, { VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT }, t->m) || !d->ok(vkBindImageMemory(d->on.device, t->i, t->m.memory, 0), "a picture's memory")) return t;
    t->to(d->ahead(), VK_IMAGE_LAYOUT_UNDEFINED, t->rest(), 0, t->mips); return t;
}
void wgpuTextureDestroy(WGPUTexture t) { if (!t->i) return; vkDestroyImage(t->d->on.device, t->i, nullptr); vkFreeMemory(t->d->on.device, t->m.memory, nullptr); t->i = VK_NULL_HANDLE; }
void wgpuTextureRelease(WGPUTexture t) { wgpuTextureDestroy(t); delete t; }
WGPUTextureView wgpuTextureCreateView(WGPUTexture t, const WGPUTextureViewDescriptor *c) {
    auto *v = new WGPUTextureViewImpl{ t }; v->mip = c ? c->baseMipLevel : 0; v->count = c ? c->mipLevelCount : t->mips; VkImageViewCreateInfo i{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO }; i.image = t->i; i.viewType = t->z > 1 ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_2D; i.format = t->f; i.subresourceRange = { t->aspect, v->mip, v->count, 0, 1 };
    if (t->i) t->d->ok(vkCreateImageView(t->d->on.device, &i, nullptr, &v->v), "a view");
    return v;
}
void wgpuTextureViewRelease(WGPUTextureView v) { vkDestroyImageView(v->t->d->on.device, v->v, nullptr); delete v; }     // (before its picture)
void wgpuQueueWriteTexture(WGPUQueue q, const WGPUTexelCopyTextureInfo *to, const void *data, size_t size, const WGPUTexelCopyBufferLayout *from, const WGPUExtent3D *extent) {
    const WGPUDevice d = owner(q); const WGPUTexture t = to->texture; Trash b{}; if (!d->buffer(size, kAnyBuffer, true, b.buffer, b.memory) || !b.memory.at || !t->i) return;
    std::memcpy(b.memory.at, data, size); const uint32_t pixel = t->f == VK_FORMAT_R8G8_UNORM ? 2 : 4; VkBufferImageCopy r{}; r.bufferRowLength = from->bytesPerRow / pixel; r.bufferImageHeight = from->rowsPerImage; r.imageSubresource = { t->aspect, to->mipLevel, 0, 1 }; r.imageExtent = { extent->width, extent->height, extent->depthOrArrayLayers };
    VkCommandBuffer c = d->ahead(); t->to(c, t->rest(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, t->mips); vkCmdCopyBufferToImage(c, b.buffer, t->i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r); t->to(c, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, t->rest(), 0, t->mips); d->later(b, size);
}
WGPUSampler wgpuDeviceCreateSampler(WGPUDevice d, const WGPUSamplerDescriptor *c) {
    const auto wrap = [](WGPUAddressMode m) { return m == WGPUAddressMode_Repeat ? VK_SAMPLER_ADDRESS_MODE_REPEAT : m == WGPUAddressMode_MirrorRepeat ? VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; };
    VkSamplerCreateInfo i{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO }; i.magFilter = c->magFilter == WGPUFilterMode_Linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST; i.minFilter = c->minFilter == WGPUFilterMode_Linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST; i.mipmapMode = c->mipmapFilter == WGPUMipmapFilterMode_Linear ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
    i.addressModeU = wrap(c->addressModeU); i.addressModeV = wrap(c->addressModeV); i.addressModeW = wrap(c->addressModeW); i.maxLod = 32; if (c->maxAnisotropy > 1 && d->on.anisotropy) { i.anisotropyEnable = VK_TRUE; i.maxAnisotropy = c->maxAnisotropy; }
    if (c->compare == WGPUCompareFunction_LessEqual) { i.compareEnable = VK_TRUE; i.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL; }
    auto *s = new WGPUSamplerImpl{}; d->ok(vkCreateSampler(d->on.device, &i, nullptr, &s->s), "a sampler"); d->samplers.push_back(s->s); return s;
}
WGPUShaderModule wgpuDeviceCreateShaderModule(WGPUDevice, const WGPUShaderModuleDescriptor *c) { return new WGPUShaderModuleImpl{ text(c->label) }; }     // (known by its label)
void wgpuShaderModuleRelease(WGPUShaderModule m) { delete m; }

WGPUBindGroupLayout wgpuDeviceCreateBindGroupLayout(WGPUDevice d, const WGPUBindGroupLayoutDescriptor *c) {
    std::map<uint32_t, VkDescriptorType> t; for (size_t i = 0; i < c->entryCount; ++i) { const auto &e = c->entries[i]; t[e.binding] = e.buffer.type == WGPUBufferBindingType_Uniform ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : e.sampler.type == WGPUSamplerBindingType_Filtering || e.sampler.type == WGPUSamplerBindingType_Comparison ? VK_DESCRIPTOR_TYPE_SAMPLER : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE; }
    return setLayout(d, t);
}
void wgpuBindGroupLayoutRelease(WGPUBindGroupLayout) { }                    // (they belong to the device)
WGPUPipelineLayout wgpuDeviceCreatePipelineLayout(WGPUDevice d, const WGPUPipelineLayoutDescriptor *c) { return layout(d, c->bindGroupLayouts[0]); }
WGPUBindGroupLayout wgpuRenderPipelineGetBindGroupLayout(WGPURenderPipeline p, uint32_t) { return p->l->set; }
WGPUBindGroupLayout wgpuComputePipelineGetBindGroupLayout(WGPUComputePipeline p, uint32_t) { return p->l->set; }
WGPUBindGroup wgpuDeviceCreateBindGroup(WGPUDevice d, const WGPUBindGroupDescriptor *c) {
    auto *g = new WGPUBindGroupImpl{ d }; VkDescriptorSetAllocateInfo a{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO }; a.descriptorPool = d->sets; a.descriptorSetCount = 1; a.pSetLayouts = &c->layout->l; if (!d->ok(vkAllocateDescriptorSets(d->on.device, &a, &g->s), "a descriptor set")) return g;
    for (size_t i = 0; i < c->entryCount; ++i) {
        const WGPUBindGroupEntry &e = c->entries[i]; const auto type = c->layout->types.find(e.binding); if (type == c->layout->types.end()) continue;
        VkDescriptorBufferInfo b{}; VkDescriptorImageInfo m{}; if (e.buffer) b = { e.buffer->b, e.offset, VK_WHOLE_SIZE }; if (e.sampler) m.sampler = e.sampler->s; if (e.textureView) { m.imageView = e.textureView->v; m.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL; }
        VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET }; w.dstSet = g->s; w.dstBinding = e.binding; w.descriptorCount = 1; w.descriptorType = type->second; w.pBufferInfo = &b; w.pImageInfo = &m; vkUpdateDescriptorSets(d->on.device, 1, &w, 0, nullptr);
    }
    return g;
}
void wgpuBindGroupRelease(WGPUBindGroup g) { if (g->s) vkFreeDescriptorSets(g->d->on.device, g->d->sets, 1, &g->s); delete g; }

WGPUComputePipeline wgpuDeviceCreateComputePipeline(WGPUDevice d, const WGPUComputePipelineDescriptor *c) {
    const Made *m = find(c->compute.module->name, 0, nullptr); if (!m) { d->fail("an unknown shader", 0); return nullptr; }
    auto *p = new WGPUComputePipelineImpl{ VK_NULL_HANDLE, automatic(d, *m) }; const std::string entry = text(c->compute.entryPoint); VkComputePipelineCreateInfo i{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO }; i.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, load(d, *m), entry.c_str(), nullptr }; i.layout = p->l->l;
    if (i.stage.module) d->ok(vkCreateComputePipelines(d->on.device, VK_NULL_HANDLE, 1, &i, nullptr, &p->p), "a compute pipeline");
    d->pipelines.push_back(p->p); return p;
}
void wgpuComputePipelineRelease(WGPUComputePipeline p) { delete p; }
WGPURenderPipeline wgpuDeviceCreateRenderPipeline(WGPUDevice d, const WGPURenderPipelineDescriptor *c) {
    const Made *m = find(c->vertex.module->name, c->vertex.constantCount, c->vertex.constants); if (!m) { d->fail(("no shader " + c->vertex.module->name + " with these constants").c_str(), int(c->vertex.constantCount)); return nullptr; }
    auto *p = new WGPURenderPipelineImpl{ VK_NULL_HANDLE, c->layout ? c->layout : automatic(d, *m) }; const VkShaderModule code = load(d, *m); d->pipelines.push_back(VK_NULL_HANDLE); if (!code) return p;
    const std::string vs = text(c->vertex.entryPoint), fs = c->fragment ? text(c->fragment->entryPoint) : ""; VkPipelineShaderStageCreateInfo stages[2] = { { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, code, vs.c_str(), nullptr }, { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, code, fs.c_str(), nullptr } };
    std::vector<VkVertexInputBindingDescription> vb; std::vector<VkVertexInputAttributeDescription> va;
    for (size_t i = 0; i < c->vertex.bufferCount; ++i) { const auto &b = c->vertex.buffers[i]; vb.push_back({ uint32_t(i), uint32_t(b.arrayStride), b.stepMode == WGPUVertexStepMode_Instance ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX }); for (size_t k = 0; k < b.attributeCount; ++k) va.push_back({ b.attributes[k].shaderLocation, uint32_t(i), format(b.attributes[k].format), uint32_t(b.attributes[k].offset) }); }
    VkPipelineVertexInputStateCreateInfo vi{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO }; vi.vertexBindingDescriptionCount = uint32_t(vb.size()); vi.pVertexBindingDescriptions = vb.data(); vi.vertexAttributeDescriptionCount = uint32_t(va.size()); vi.pVertexAttributeDescriptions = va.data();
    VkPipelineInputAssemblyStateCreateInfo ia{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO }; ia.topology = c->primitive.topology == WGPUPrimitiveTopology_TriangleStrip ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{ VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO }; vp.viewportCount = vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO }; rs.lineWidth = 1; rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE; rs.cullMode = c->primitive.cullMode == WGPUCullMode_Back ? VK_CULL_MODE_BACK_BIT : c->primitive.cullMode == WGPUCullMode_Front ? VK_CULL_MODE_FRONT_BIT : VK_CULL_MODE_NONE;
    VkPipelineDepthStencilStateCreateInfo ds{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    if (const auto *z = c->depthStencil) { ds.depthTestEnable = VK_TRUE; ds.depthWriteEnable = z->depthWriteEnabled == WGPUOptionalBool_True; ds.depthCompareOp = z->depthCompare == WGPUCompareFunction_Less ? VK_COMPARE_OP_LESS : VK_COMPARE_OP_GREATER; if (z->depthBias || z->depthBiasSlopeScale != 0) { rs.depthBiasEnable = VK_TRUE; rs.depthBiasConstantFactor = float(z->depthBias); rs.depthBiasSlopeFactor = z->depthBiasSlopeScale; } }
    VkPipelineMultisampleStateCreateInfo ms{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO }; ms.rasterizationSamples = VkSampleCountFlagBits(c->multisample.count);
    VkPipelineColorBlendAttachmentState ba{}; ba.colorWriteMask = 0xf; VkFormat colour = VK_FORMAT_UNDEFINED;
    if (c->fragment) { const auto &t = c->fragment->targets[0]; colour = format(t.format); if (t.blend) { const auto factor = [](WGPUBlendFactor f) { return f == WGPUBlendFactor_OneMinusSrcAlpha ? VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA : VK_BLEND_FACTOR_ONE; }; ba.blendEnable = VK_TRUE; ba.srcColorBlendFactor = factor(t.blend->color.srcFactor); ba.dstColorBlendFactor = factor(t.blend->color.dstFactor); ba.srcAlphaBlendFactor = factor(t.blend->alpha.srcFactor); ba.dstAlphaBlendFactor = factor(t.blend->alpha.dstFactor); } }
    VkPipelineColorBlendStateCreateInfo cb{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO }; cb.attachmentCount = c->fragment ? 1 : 0; cb.pAttachments = &ba;
    const VkDynamicState dyn[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR }; VkPipelineDynamicStateCreateInfo dy{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO }; dy.dynamicStateCount = 2; dy.pDynamicStates = dyn;
    VkPipelineRenderingCreateInfo ri{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO }; ri.colorAttachmentCount = c->fragment ? 1 : 0; ri.pColorAttachmentFormats = &colour; if (c->depthStencil) ri.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT;
    VkGraphicsPipelineCreateInfo i{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri }; i.stageCount = c->fragment ? 2 : 1; i.pStages = stages; i.pVertexInputState = &vi; i.pInputAssemblyState = &ia; i.pViewportState = &vp; i.pRasterizationState = &rs; i.pMultisampleState = &ms; i.pDepthStencilState = &ds; i.pColorBlendState = &cb; i.pDynamicState = &dy; i.layout = p->l->l;
    d->ok(vkCreateGraphicsPipelines(d->on.device, VK_NULL_HANDLE, 1, &i, nullptr, &p->p), "a pipeline"); d->pipelines.back() = p->p; return p;
}
void wgpuRenderPipelineRelease(WGPURenderPipeline p) { delete p; }

WGPUCommandEncoder wgpuDeviceCreateCommandEncoder(WGPUDevice d, const WGPUCommandEncoderDescriptor *) { return new WGPUCommandEncoderImpl{ d, d->list() }; }
void wgpuCommandEncoderRelease(WGPUCommandEncoder e) { delete e; }
WGPUCommandBuffer wgpuCommandEncoderFinish(WGPUCommandEncoder e, const WGPUCommandBufferDescriptor *) { WGPUDeviceImpl::all(e->c); e->d->ok(vkEndCommandBuffer(e->c), "the commands"); return new WGPUCommandBufferImpl{ e->c }; }
void wgpuCommandBufferRelease(WGPUCommandBuffer c) { delete c; }
void wgpuQueueSubmit(WGPUQueue q, size_t n, const WGPUCommandBuffer *c) { for (size_t i = 0; i < n; ++i) owner(q)->submit(c[i]->c); }
void wgpuCommandEncoderCopyBufferToBuffer(WGPUCommandEncoder e, WGPUBuffer a, uint64_t from, WGPUBuffer b, uint64_t to, uint64_t size) { WGPUDeviceImpl::all(e->c); const VkBufferCopy r{ from, to, size }; vkCmdCopyBuffer(e->c, a->b, b->b, 1, &r); }
void wgpuCommandEncoderCopyTextureToBuffer(WGPUCommandEncoder e, const WGPUTexelCopyTextureInfo *a, const WGPUTexelCopyBufferInfo *b, const WGPUExtent3D *x) {
    const WGPUTexture t = a->texture; t->to(e->c, t->rest(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, 0, 1); VkBufferImageCopy r{}; r.bufferRowLength = b->layout.bytesPerRow / 4; r.bufferImageHeight = b->layout.rowsPerImage; r.imageSubresource = { t->aspect, 0, 0, 1 }; r.imageExtent = { x->width, x->height, 1 };
    vkCmdCopyImageToBuffer(e->c, t->i, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, b->buffer->b, 1, &r); t->to(e->c, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, t->rest(), 0, 1);
}

WGPUComputePassEncoder wgpuCommandEncoderBeginComputePass(WGPUCommandEncoder e, const WGPUComputePassDescriptor *) { return new WGPUComputePassEncoderImpl{ e->c, nullptr }; }
void wgpuComputePassEncoderSetPipeline(WGPUComputePassEncoder e, WGPUComputePipeline p) { e->p = p; vkCmdBindPipeline(e->c, VK_PIPELINE_BIND_POINT_COMPUTE, p->p); }
void wgpuComputePassEncoderSetBindGroup(WGPUComputePassEncoder e, uint32_t, WGPUBindGroup g, size_t, const uint32_t *) { vkCmdBindDescriptorSets(e->c, VK_PIPELINE_BIND_POINT_COMPUTE, e->p->l->l, 0, 1, &g->s, 0, nullptr); }
void wgpuComputePassEncoderDispatchWorkgroups(WGPUComputePassEncoder e, uint32_t x, uint32_t y, uint32_t z) { vkCmdDispatch(e->c, x, y, z); }
void wgpuComputePassEncoderEnd(WGPUComputePassEncoder e) { WGPUDeviceImpl::all(e->c); }
void wgpuComputePassEncoderRelease(WGPUComputePassEncoder e) { delete e; }

WGPURenderPassEncoder wgpuCommandEncoderBeginRenderPass(WGPUCommandEncoder e, const WGPURenderPassDescriptor *c) {
    auto *r = new WGPURenderPassEncoderImpl{}; r->d = e->d; r->c = e->c; VkRenderingAttachmentInfo colour{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO }, depth{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO }; WGPUTextureView size = nullptr;
    const auto use = [&](int slot, WGPUTextureView v, VkImageLayout during) { r->views[slot] = v; r->during[slot] = during; v->t->to(e->c, v->t->rest(), during, v->mip, v->count); size = v; };
    if (c->colorAttachmentCount) {
        const auto &a = c->colorAttachments[0]; use(0, a.view, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL); colour.imageView = a.view->v; colour.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; colour.loadOp = a.loadOp == WGPULoadOp_Clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD; colour.storeOp = a.storeOp == WGPUStoreOp_Discard ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
        colour.clearValue.color = { { float(a.clearValue.r), float(a.clearValue.g), float(a.clearValue.b), float(a.clearValue.a) } };
        if (a.resolveTarget) { use(1, a.resolveTarget, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL); colour.resolveImageView = a.resolveTarget->v; colour.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; colour.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT; }
    }
    if (const auto *z = c->depthStencilAttachment) { use(2, z->view, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL); depth.imageView = z->view->v; depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL; depth.loadOp = z->depthLoadOp == WGPULoadOp_Clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD; depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE; depth.clearValue.depthStencil = { z->depthClearValue, 0 }; }
    const uint32_t w = std::max(1u, size->t->w >> size->mip), h = std::max(1u, size->t->h >> size->mip); VkRenderingInfo i{ VK_STRUCTURE_TYPE_RENDERING_INFO }; i.renderArea = { { 0, 0 }, { w, h } }; i.layerCount = 1; i.colorAttachmentCount = c->colorAttachmentCount ? 1 : 0; i.pColorAttachments = &colour; if (c->depthStencilAttachment) i.pDepthAttachment = &depth;
    vkCmdBeginRendering(e->c, &i); const VkViewport v{ 0, float(h), float(w), -float(h), 0, 1 }; vkCmdSetViewport(e->c, 0, 1, &v); vkCmdSetScissor(e->c, 0, 1, &i.renderArea); return r;     // (WebGPU's y goes up)
}
void wgpuRenderPassEncoderSetPipeline(WGPURenderPassEncoder r, WGPURenderPipeline p) { r->p = p; vkCmdBindPipeline(r->c, VK_PIPELINE_BIND_POINT_GRAPHICS, p->p); if (r->g && !r->bound) wgpuRenderPassEncoderSetBindGroup(r, 0, r->g, 0, nullptr); }
void wgpuRenderPassEncoderSetBindGroup(WGPURenderPassEncoder r, uint32_t, WGPUBindGroup g, size_t, const uint32_t *) { r->g = g; r->bound = r->p != nullptr; if (r->bound) vkCmdBindDescriptorSets(r->c, VK_PIPELINE_BIND_POINT_GRAPHICS, r->p->l->l, 0, 1, &g->s, 0, nullptr); }     // (it may come before the pipeline)
void wgpuRenderPassEncoderSetVertexBuffer(WGPURenderPassEncoder r, uint32_t slot, WGPUBuffer b, uint64_t at, uint64_t) { const VkDeviceSize o = at; vkCmdBindVertexBuffers(r->c, slot, 1, &b->b, &o); }
void wgpuRenderPassEncoderSetIndexBuffer(WGPURenderPassEncoder r, WGPUBuffer b, WGPUIndexFormat f, uint64_t at, uint64_t) { vkCmdBindIndexBuffer(r->c, b->b, at, f == WGPUIndexFormat_Uint16 ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32); }
void wgpuRenderPassEncoderDraw(WGPURenderPassEncoder r, uint32_t v, uint32_t i, uint32_t v0, uint32_t i0) { vkCmdDraw(r->c, v, i, v0, i0); }
void wgpuRenderPassEncoderDrawIndexed(WGPURenderPassEncoder r, uint32_t n, uint32_t i, uint32_t n0, int32_t v0, uint32_t i0) { vkCmdDrawIndexed(r->c, n, i, n0, v0, i0); }
void wgpuRenderPassEncoderEnd(WGPURenderPassEncoder r) { vkCmdEndRendering(r->c); for (int i = 0; i < 3; ++i) if (r->views[i]) r->views[i]->t->to(r->c, r->during[i], r->views[i]->t->rest(), r->views[i]->mip, r->views[i]->count); }
void wgpuRenderPassEncoderRelease(WGPURenderPassEncoder r) { delete r; }
const void *wgpuBufferGetConstMappedRange(WGPUBuffer b, size_t at, size_t) { return b->m.at ? static_cast<const char *>(b->m.at) + at : nullptr; }
void wgpuBufferUnmap(WGPUBuffer) { }
}
