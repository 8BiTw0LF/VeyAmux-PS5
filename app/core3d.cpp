#include "core3d.h"

#include <algorithm>
#include <cstring>

#include "core3d.spv.h"
#include "retro.h"

namespace vey {

namespace {
// PPSSPP asks a screen what it can before it draws, though its pictures go to VeyAmux and never to a screen. The screen is
// VeyAmux's own, so the core gets these answers instead of one.
PFN_vkGetInstanceProcAddr real = nullptr;
VKAPI_ATTR VkResult VKAPI_CALL screenSupport(VkPhysicalDevice, uint32_t, VkSurfaceKHR, VkBool32 *yes) { *yes = VK_TRUE; return VK_SUCCESS; }
VKAPI_ATTR VkResult VKAPI_CALL screenCan(VkPhysicalDevice, VkSurfaceKHR, VkSurfaceCapabilitiesKHR *c) {
    *c = {}; c->minImageCount = 2; c->maxImageCount = 3; c->currentExtent = { 1920, 1080 }; c->minImageExtent = { 1, 1 }; c->maxImageExtent = { 4096, 4096 }; c->maxImageArrayLayers = 1;
    c->supportedTransforms = c->currentTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR; c->supportedCompositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    c->supportedUsageFlags = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    return VK_SUCCESS; }
template <class T> VkResult one(uint32_t *n, T *out, T value) { if (!out) { *n = 1; return VK_SUCCESS; } if (!*n) return VK_INCOMPLETE; *n = 1; *out = value; return VK_SUCCESS; }
VKAPI_ATTR VkResult VKAPI_CALL screenFormats(VkPhysicalDevice, VkSurfaceKHR, uint32_t *n, VkSurfaceFormatKHR *f) { return one(n, f, { VK_FORMAT_R8G8B8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR }); }
VKAPI_ATTR VkResult VKAPI_CALL screenModes(VkPhysicalDevice, VkSurfaceKHR, uint32_t *n, VkPresentModeKHR *m) { return one(n, m, VK_PRESENT_MODE_FIFO_KHR); }
VKAPI_ATTR void VKAPI_CALL screenGone(VkInstance, VkSurfaceKHR, const VkAllocationCallbacks *) {}
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL forCores(VkInstance instance, const char *name) {
    static const struct { const char *name; PFN_vkVoidFunction f; } ours[] = {
        { "vkGetInstanceProcAddr", reinterpret_cast<PFN_vkVoidFunction>(forCores) }, { "vkGetPhysicalDeviceSurfaceSupportKHR", reinterpret_cast<PFN_vkVoidFunction>(screenSupport) },
        { "vkGetPhysicalDeviceSurfaceCapabilitiesKHR", reinterpret_cast<PFN_vkVoidFunction>(screenCan) }, { "vkGetPhysicalDeviceSurfaceFormatsKHR", reinterpret_cast<PFN_vkVoidFunction>(screenFormats) },
        { "vkGetPhysicalDeviceSurfacePresentModesKHR", reinterpret_cast<PFN_vkVoidFunction>(screenModes) }, { "vkDestroySurfaceKHR", reinterpret_cast<PFN_vkVoidFunction>(screenGone) } };
    if (name) for (const auto &o : ours) if (!std::strcmp(o.name, name)) return o.f;
    return real(instance, name);
}
}  // namespace

bool Core3d::open(PFN_vkGetInstanceProcAddr vulkan, const retro_hw_render_context_negotiation_interface_vulkan *negotiation, std::string &error) {
    close();
    proc_ = real = vulkan;
    const auto createInstance = reinterpret_cast<PFN_vkCreateInstance>(proc_(VK_NULL_HANDLE, "vkCreateInstance"));
    if (!createInstance) { error = "no Vulkan for the core"; return false; }
    VkApplicationInfo app{ VK_STRUCTURE_TYPE_APPLICATION_INFO }; app.pApplicationName = "VeyAmux"; app.apiVersion = VK_API_VERSION_1_3;
    if (negotiation && negotiation->get_application_info) if (const VkApplicationInfo *a = negotiation->get_application_info()) { app = *a; app.apiVersion = std::max(app.apiVersion, uint32_t(VK_API_VERSION_1_1)); }
    VkInstanceCreateInfo ici{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO }; ici.pApplicationInfo = &app;
    if (createInstance(&ici, nullptr, &instance_) != VK_SUCCESS) { instance_ = VK_NULL_HANDLE; error = "no Vulkan for the core"; return false; }
    bool ok = true;
#define X(n) vk_.n = reinterpret_cast<PFN_vk##n>(proc_(instance_, "vk" #n)); ok = ok && vk_.n;
    VEY_VK(X)
#undef X
    uint32_t n = 1;
    if (!ok || vk_.EnumeratePhysicalDevices(instance_, &n, &gpu_) < 0 || n < 1) { error = "no Vulkan device for the core"; close(); return false; }
    vk_.GetPhysicalDeviceMemoryProperties(gpu_, &memory_);

    if (negotiation && negotiation->interface_type == RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_VULKAN && negotiation->create_device) {
        retro_vulkan_context c{}; const VkPhysicalDeviceFeatures none{};
        const VkSurfaceKHR screen = VkSurfaceKHR(uintptr_t(1));   // (a name only, for the answers above: some cores refuse to begin without)
        if (!negotiation->create_device(&c, instance_, gpu_, screen, forCores, nullptr, 0, nullptr, 0, &none) || !c.device) { error = "the core could not use the graphics chip"; close(); return false; }
        gpu_ = c.gpu; device_ = c.device; queue_ = c.queue; family_ = c.queue_family_index;
        coreDestroys_ = negotiation->destroy_device;
    } else if (!makeDevice(error)) { close(); return false; }

    ok = true;
#define X(n) vk_.n = reinterpret_cast<PFN_vk##n>(vk_.GetDeviceProcAddr(device_, "vk" #n)); ok = ok && vk_.n;
    VEY_VKD(X)
#undef X
    if (!ok) { error = "the graphics driver lacks a function"; close(); return false; }
    if (!queue_) vk_.GetDeviceQueue(device_, family_, 0, &queue_);
    VkCommandPoolCreateInfo pi{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO }; pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; pi.queueFamilyIndex = family_;
    ok = vk_.CreateCommandPool(device_, &pi, nullptr, &pool_) == VK_SUCCESS;
    VkCommandBufferAllocateInfo ai{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO }; ai.commandPool = pool_; ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; ai.commandBufferCount = 1;
    ok = ok && vk_.AllocateCommandBuffers(device_, &ai, &cmd_) == VK_SUCCESS;
    const VkFenceCreateInfo fi{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    ok = ok && vk_.CreateFence(device_, &fi, nullptr, &fence_) == VK_SUCCESS;
    ok = ok && makeReader();
    if (!ok) { error = "no memory for the core's pictures"; close(); return false; }

    interface_ = {};
    interface_.interface_type = RETRO_HW_RENDER_INTERFACE_VULKAN; interface_.interface_version = RETRO_HW_RENDER_INTERFACE_VULKAN_VERSION;
    interface_.handle = this; interface_.instance = instance_; interface_.gpu = gpu_; interface_.device = device_;
    interface_.get_device_proc_addr = vk_.GetDeviceProcAddr; interface_.get_instance_proc_addr = forCores;
    interface_.queue = queue_; interface_.queue_index = family_;
    interface_.set_image = [](void *h, const retro_vulkan_image *i, uint32_t n, const VkSemaphore *s, uint32_t family) {
        auto &c = *static_cast<Core3d *>(h);
        c.has_ = i != nullptr; if (i) c.shown_ = *i;
        c.waits_.assign(s, s + (s ? n : 0)); c.from_ = family; };
    interface_.get_sync_index = [](void *h) { return static_cast<Core3d *>(h)->index_; };
    interface_.get_sync_index_mask = [](void *) { return (1u << kSync) - 1; };
    interface_.set_command_buffers = [](void *h, uint32_t n, const VkCommandBuffer *b) { static_cast<Core3d *>(h)->commands_.assign(b, b + (b ? n : 0)); };
    interface_.wait_sync_index = [](void *) {};        // (finish() has waited for everything before it)
    interface_.lock_queue = [](void *h) { static_cast<Core3d *>(h)->queueM_.lock(); };
    interface_.unlock_queue = [](void *h) { static_cast<Core3d *>(h)->queueM_.unlock(); };
    interface_.set_signal_semaphore = [](void *h, VkSemaphore s) { static_cast<Core3d *>(h)->signal_ = s; };
    VkPhysicalDeviceProperties p{}; vk_.GetPhysicalDeviceProperties(gpu_, &p);
    logLine("the core draws with %s", p.deviceName);
    return true;
}

// for a core that leaves the device to VeyAmux: one graphics queue, and what the chip can of the plain features
bool Core3d::makeDevice(std::string &error) {
    uint32_t n = 0; vk_.GetPhysicalDeviceQueueFamilyProperties(gpu_, &n, nullptr);
    std::vector<VkQueueFamilyProperties> f(n); vk_.GetPhysicalDeviceQueueFamilyProperties(gpu_, &n, f.data());
    family_ = n;
    for (uint32_t i = 0; i < n; ++i) if ((f[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && (f[i].queueFlags & VK_QUEUE_COMPUTE_BIT)) { family_ = i; break; }
    if (family_ == n) { error = "no graphics queue for the core"; return false; }
    const float one = 1;
    VkDeviceQueueCreateInfo q{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO }; q.queueFamilyIndex = family_; q.queueCount = 1; q.pQueuePriorities = &one;
    VkPhysicalDeviceFeatures can{}; vk_.GetPhysicalDeviceFeatures(gpu_, &can); can.robustBufferAccess = VK_FALSE;
    VkDeviceCreateInfo d{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO }; d.queueCreateInfoCount = 1; d.pQueueCreateInfos = &q; d.pEnabledFeatures = &can;
    if (vk_.CreateDevice(gpu_, &d, nullptr, &device_) != VK_SUCCESS) { device_ = VK_NULL_HANDLE; error = "no Vulkan device for the core"; return false; }
    return true;
}

void Core3d::close() {
    if (device_ && vk_.DeviceWaitIdle) {
        vk_.DeviceWaitIdle(device_);
        dropBuffer();
        if (reader_) vk_.DestroyPipeline(device_, reader_, nullptr);
        if (layout_) vk_.DestroyPipelineLayout(device_, layout_, nullptr);
        if (sets_) vk_.DestroyDescriptorPool(device_, sets_, nullptr);
        if (setLayout_) vk_.DestroyDescriptorSetLayout(device_, setLayout_, nullptr);
        if (sampler_) vk_.DestroySampler(device_, sampler_, nullptr);
        if (fence_) vk_.DestroyFence(device_, fence_, nullptr);
        if (pool_) vk_.DestroyCommandPool(device_, pool_, nullptr);
        if (coreDestroys_) coreDestroys_();
        vk_.DestroyDevice(device_, nullptr);
    }
    if (instance_ && vk_.DestroyInstance) vk_.DestroyInstance(instance_, nullptr);
    reader_ = VK_NULL_HANDLE; layout_ = VK_NULL_HANDLE; sets_ = VK_NULL_HANDLE; set_ = VK_NULL_HANDLE; setLayout_ = VK_NULL_HANDLE; sampler_ = VK_NULL_HANDLE;
    fence_ = VK_NULL_HANDLE; pool_ = VK_NULL_HANDLE; cmd_ = VK_NULL_HANDLE; device_ = VK_NULL_HANDLE; queue_ = VK_NULL_HANDLE; gpu_ = VK_NULL_HANDLE; instance_ = VK_NULL_HANDLE;
    coreDestroys_ = nullptr; vk_ = {}; interface_ = {}; has_ = false; waits_.clear(); commands_.clear(); signal_ = VK_NULL_HANDLE; index_ = 0;
}

uint32_t Core3d::memoryType(uint32_t bits, VkMemoryPropertyFlags must, VkMemoryPropertyFlags better) const {
    for (const VkMemoryPropertyFlags want : { must | better, must })
        for (uint32_t i = 0; i < memory_.memoryTypeCount; ++i) if ((bits >> i & 1) && (memory_.memoryTypes[i].propertyFlags & want) == want) return i;
    return UINT32_MAX;
}
void Core3d::dropBuffer() {
    if (buffer_) vk_.DestroyBuffer(device_, buffer_, nullptr);
    if (bufferMemory_) vk_.FreeMemory(device_, bufferMemory_, nullptr);
    buffer_ = VK_NULL_HANDLE; bufferMemory_ = VK_NULL_HANDLE; bufferSize_ = 0; mapped_ = nullptr;
}
bool Core3d::room(unsigned w, unsigned h) {
    const VkDeviceSize need = VkDeviceSize(w) * h * 4;
    if (buffer_ && bufferSize_ >= need) return true;
    dropBuffer();
    VkBufferCreateInfo b{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO }; b.size = need; b.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    if (vk_.CreateBuffer(device_, &b, nullptr, &buffer_) != VK_SUCCESS) { buffer_ = VK_NULL_HANDLE; return false; }
    VkMemoryRequirements r; vk_.GetBufferMemoryRequirements(device_, buffer_, &r);
    // (cached: the processor reads all of it, which is many times slower otherwise)
    VkMemoryAllocateInfo a{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; a.allocationSize = r.size; a.memoryTypeIndex = memoryType(r.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT, VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
    void *p = nullptr;
    if (a.memoryTypeIndex == UINT32_MAX || vk_.AllocateMemory(device_, &a, nullptr, &bufferMemory_) != VK_SUCCESS || vk_.BindBufferMemory(device_, buffer_, bufferMemory_, 0) != VK_SUCCESS ||
        vk_.MapMemory(device_, bufferMemory_, 0, VK_WHOLE_SIZE, 0, &p) != VK_SUCCESS) { dropBuffer(); return false; }
    coherent_ = memory_.memoryTypes[a.memoryTypeIndex].propertyFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    mapped_ = static_cast<const uint8_t *>(p); bufferSize_ = need;
    return true;
}
bool Core3d::makeReader() {
    VkSamplerCreateInfo si{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO }; si.magFilter = si.minFilter = VK_FILTER_LINEAR; si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vk_.CreateSampler(device_, &si, nullptr, &sampler_) != VK_SUCCESS) return false;
    const VkDescriptorSetLayoutBinding b[2] = { { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr }, { 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr } };
    VkDescriptorSetLayoutCreateInfo li{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO }; li.bindingCount = 2; li.pBindings = b;
    if (vk_.CreateDescriptorSetLayout(device_, &li, nullptr, &setLayout_) != VK_SUCCESS) return false;
    const VkDescriptorPoolSize sizes[2] = { { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1 }, { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1 } };
    VkDescriptorPoolCreateInfo pi{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO }; pi.maxSets = 1; pi.poolSizeCount = 2; pi.pPoolSizes = sizes;
    if (vk_.CreateDescriptorPool(device_, &pi, nullptr, &sets_) != VK_SUCCESS) return false;
    VkDescriptorSetAllocateInfo ai{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO }; ai.descriptorPool = sets_; ai.descriptorSetCount = 1; ai.pSetLayouts = &setLayout_;
    if (vk_.AllocateDescriptorSets(device_, &ai, &set_) != VK_SUCCESS) return false;
    const VkPushConstantRange push{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 12 };
    VkPipelineLayoutCreateInfo pl{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO }; pl.setLayoutCount = 1; pl.pSetLayouts = &setLayout_; pl.pushConstantRangeCount = 1; pl.pPushConstantRanges = &push;
    if (vk_.CreatePipelineLayout(device_, &pl, nullptr, &layout_) != VK_SUCCESS) return false;
    VkShaderModuleCreateInfo mi{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO }; mi.codeSize = sizeof(kCore3dShader); mi.pCode = kCore3dShader;
    VkShaderModule m = VK_NULL_HANDLE;
    if (vk_.CreateShaderModule(device_, &mi, nullptr, &m) != VK_SUCCESS) return false;
    VkComputePipelineCreateInfo ci{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO }; ci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO; ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT; ci.stage.module = m; ci.stage.pName = "main"; ci.layout = layout_;
    const bool ok = vk_.CreateComputePipelines(device_, VK_NULL_HANDLE, 1, &ci, nullptr, &reader_) == VK_SUCCESS;
    vk_.DestroyShaderModule(device_, m, nullptr);
    return ok;
}

bool Core3d::finish(unsigned w, unsigned h, const Picture &give) {
    if (!device_) return false;
    if (w > 2560 || h > 1440) {                        // (more than the screen shows and memory should carry: the shader makes it smaller)
        const double k = std::min(2560.0 / w, 1440.0 / h);
        w = std::max(1u, unsigned(w * k)); h = std::max(1u, unsigned(h * k));
    }
    const bool draw = has_ && w && h && shown_.image_view && room(w, h);
    VkCommandBufferBeginInfo bi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO }; bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (vk_.BeginCommandBuffer(cmd_, &bi) != VK_SUCCESS) return false;
    if (draw) {
        // (nothing uses the set now: the picture before was waited for)
        const VkDescriptorImageInfo ii{ sampler_, shown_.image_view, shown_.image_layout }; const VkDescriptorBufferInfo di{ buffer_, 0, VK_WHOLE_SIZE };
        VkWriteDescriptorSet d[2]{};
        for (uint32_t i = 0; i < 2; ++i) { d[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; d[i].dstSet = set_; d[i].dstBinding = i; d[i].descriptorCount = 1; }
        d[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; d[0].pImageInfo = &ii; d[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; d[1].pBufferInfo = &di;
        vk_.UpdateDescriptorSets(device_, 2, d, 0, nullptr);
        // everything the core drew is done before it is read; its picture keeps its layout, and changes queue family if it must
        const bool moved = from_ != VK_QUEUE_FAMILY_IGNORED && from_ != family_;
        const auto hand = [&](uint32_t a, uint32_t b, VkPipelineStageFlags before, VkPipelineStageFlags after) {
            VkMemoryBarrier all{ VK_STRUCTURE_TYPE_MEMORY_BARRIER }; all.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT; all.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            VkImageMemoryBarrier m{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER }; m.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT; m.dstAccessMask = VK_ACCESS_SHADER_READ_BIT; m.oldLayout = m.newLayout = shown_.image_layout; m.srcQueueFamilyIndex = a; m.dstQueueFamilyIndex = b;
            m.image = shown_.create_info.image; m.subresourceRange = shown_.create_info.subresourceRange;
            vk_.CmdPipelineBarrier(cmd_, before, after, 0, 1, &all, 0, nullptr, moved ? 1 : 0, &m); };
        hand(from_, family_, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        const VkFormat f = shown_.create_info.format;
        const uint32_t push[3] = { w, h, f == VK_FORMAT_R8G8B8A8_SRGB || f == VK_FORMAT_B8G8R8A8_SRGB || f == VK_FORMAT_A8B8G8R8_SRGB_PACK32 };
        vk_.CmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_COMPUTE, reader_);
        vk_.CmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_COMPUTE, layout_, 0, 1, &set_, 0, nullptr);
        vk_.CmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), push);
        vk_.CmdDispatch(cmd_, (w + 7) / 8, (h + 7) / 8, 1);
        if (moved) hand(family_, from_, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
        VkBufferMemoryBarrier m{ VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER }; m.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT; m.dstAccessMask = VK_ACCESS_HOST_READ_BIT; m.srcQueueFamilyIndex = m.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; m.buffer = buffer_; m.size = VK_WHOLE_SIZE;
        vk_.CmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 0, nullptr, 1, &m, 0, nullptr);
    }
    if (vk_.EndCommandBuffer(cmd_) != VK_SUCCESS) return false;
    commands_.push_back(cmd_);                         // (what the core left to be sent goes first)
    const std::vector<VkPipelineStageFlags> stages(waits_.size(), VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
    VkSubmitInfo s{ VK_STRUCTURE_TYPE_SUBMIT_INFO }; s.waitSemaphoreCount = uint32_t(waits_.size()); s.pWaitSemaphores = waits_.data(); s.pWaitDstStageMask = stages.data();
    s.commandBufferCount = uint32_t(commands_.size()); s.pCommandBuffers = commands_.data(); s.signalSemaphoreCount = signal_ ? 1 : 0; s.pSignalSemaphores = &signal_;
    VkResult result;
    { std::lock_guard l(queueM_); result = vk_.QueueSubmit(queue_, 1, &s, fence_); }
    waits_.clear(); commands_.clear(); signal_ = VK_NULL_HANDLE;   // (each is for one picture; the image stays until the next)
    if (result == VK_SUCCESS) result = vk_.WaitForFences(device_, 1, &fence_, VK_TRUE, 5'000'000'000ull);
    if (result != VK_SUCCESS) { logLine("the graphics chip did not finish the core's picture (%d)", int(result)); return false; }
    vk_.ResetFences(device_, 1, &fence_);
    index_ = (index_ + 1) % kSync;
    if (!draw) return true;
    if (!coherent_) { VkMappedMemoryRange r{ VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE }; r.memory = bufferMemory_; r.size = VK_WHOLE_SIZE; vk_.InvalidateMappedMemoryRanges(device_, 1, &r); }
    give(mapped_, w, h, size_t(w) * 4);
    return true;
}

}  // namespace vey
