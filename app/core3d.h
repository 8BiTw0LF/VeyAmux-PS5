// VeyAmux for PS5 - the graphics chip for cores that draw with it (Nintendo 64, Dreamcast, PSP), through Vulkan as libretro
// defines it (external/libretro/libretro_vulkan.h).
//
// The core gets a Vulkan device of its own, apart from the one VeyAmux draws the screen with: the PS5 driver shares the one
// graphics queue between devices. Its finished picture is read into memory (core3d.comp) and goes on like any other core's, so scene cuts,
// frame generation, the picture of an old TV and the picture's size work the same. All of it runs on the core's thread.
#pragma once
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include <vulkan/vulkan.h>
#include "../external/libretro/libretro.h"
#include "../external/libretro/libretro_vulkan.h"

namespace vey {

class Core3d {
public:
    using Picture = std::function<void(const uint8_t *rgba, unsigned w, unsigned h, size_t pitch)>;
    ~Core3d() { close(); }
    // makes the device, by the core's own wish where it has one (negotiation may be null)
    bool open(PFN_vkGetInstanceProcAddr vulkan, const retro_hw_render_context_negotiation_interface_vulkan *negotiation, std::string &error);
    void close();                                      // after the core's context_destroy
    bool isOpen() const { return device_ != VK_NULL_HANDLE; }
    const retro_hw_render_interface *interface() const { return reinterpret_cast<const retro_hw_render_interface *>(&interface_); }
    bool finish(unsigned w, unsigned h, const Picture &give);   // the core has drawn: false when the graphics chip gave up

private:
    static constexpr uint32_t kSync = 2;
#define VEY_VK(X) X(DestroyInstance) X(EnumeratePhysicalDevices) X(GetPhysicalDeviceProperties) X(GetPhysicalDeviceFeatures) X(GetPhysicalDeviceMemoryProperties) \
    X(GetPhysicalDeviceQueueFamilyProperties) X(CreateDevice) X(GetDeviceProcAddr)
#define VEY_VKD(X) X(DestroyDevice) X(GetDeviceQueue) X(DeviceWaitIdle) X(QueueSubmit) X(CreateCommandPool) X(DestroyCommandPool) X(AllocateCommandBuffers) X(BeginCommandBuffer) X(EndCommandBuffer) \
    X(CreateFence) X(DestroyFence) X(WaitForFences) X(ResetFences) X(CreateBuffer) X(DestroyBuffer) X(GetBufferMemoryRequirements) X(BindBufferMemory) X(CreateShaderModule) X(DestroyShaderModule) X(CreateSampler) X(DestroySampler) \
    X(CreateDescriptorSetLayout) X(DestroyDescriptorSetLayout) X(CreateDescriptorPool) X(DestroyDescriptorPool) X(AllocateDescriptorSets) X(UpdateDescriptorSets) X(CreatePipelineLayout) X(DestroyPipelineLayout) X(CreateComputePipelines) X(DestroyPipeline) \
    X(AllocateMemory) X(FreeMemory) X(MapMemory) X(InvalidateMappedMemoryRanges) X(CmdPipelineBarrier) X(CmdBindPipeline) X(CmdBindDescriptorSets) X(CmdPushConstants) X(CmdDispatch)
#define X(n) PFN_vk##n n = nullptr;
    struct { VEY_VK(X) VEY_VKD(X) } vk_;
#undef X
    bool makeDevice(std::string &error);
    bool room(unsigned w, unsigned h);                 // the buffer the picture is read from
    bool makeReader();
    void dropBuffer();
    uint32_t memoryType(uint32_t bits, VkMemoryPropertyFlags must, VkMemoryPropertyFlags better) const;

    PFN_vkGetInstanceProcAddr proc_ = nullptr;
    VkInstance instance_ = VK_NULL_HANDLE; VkPhysicalDevice gpu_ = VK_NULL_HANDLE; VkDevice device_ = VK_NULL_HANDLE; VkQueue queue_ = VK_NULL_HANDLE;
    uint32_t family_ = 0;
    retro_vulkan_destroy_device_t coreDestroys_ = nullptr;
    VkPhysicalDeviceMemoryProperties memory_{};
    VkCommandPool pool_ = VK_NULL_HANDLE; VkCommandBuffer cmd_ = VK_NULL_HANDLE; VkFence fence_ = VK_NULL_HANDLE;
    VkBuffer buffer_ = VK_NULL_HANDLE; VkDeviceMemory bufferMemory_ = VK_NULL_HANDLE; VkDeviceSize bufferSize_ = 0; const uint8_t *mapped_ = nullptr; bool coherent_ = true;
    VkSampler sampler_ = VK_NULL_HANDLE; VkDescriptorSetLayout setLayout_ = VK_NULL_HANDLE; VkDescriptorPool sets_ = VK_NULL_HANDLE; VkDescriptorSet set_ = VK_NULL_HANDLE; VkPipelineLayout layout_ = VK_NULL_HANDLE; VkPipeline reader_ = VK_NULL_HANDLE;
    std::mutex queueM_;
    retro_hw_render_interface_vulkan interface_{};
    // what the core said about its next picture
    retro_vulkan_image shown_{}; bool has_ = false; uint32_t from_ = VK_QUEUE_FAMILY_IGNORED;
    std::vector<VkSemaphore> waits_; std::vector<VkCommandBuffer> commands_; VkSemaphore signal_ = VK_NULL_HANDLE;
    uint32_t index_ = 0;
};

}  // namespace vey
