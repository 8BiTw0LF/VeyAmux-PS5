// The old screens (framegen/crt, from VeyAmux for Linux) in VeyAmux itself: a game's picture as one of them would show it, at the screen's size.
// Never together with frame generation: a picture between two would have its lines moved along with what is on them.
#pragma once
#include <string>
#include "crt_looks.h"
#include "gpu.h"

namespace vey {

class Crt {
public:
    void open(vks::VulkanDevice *device, const std::string &shaders, uint32_t slots) { device_ = device; shaders_ = shaders; slots_ = slots; }      // shaders: "<folder>/crt-"
    void close();
    Picture *draw(VkCommandBuffer cmd, uint32_t slot, int look, Picture &from, uint32_t width, uint32_t height);          // `from` and what comes back are ready for sampling; null: it cannot
    bool enlarge(VkCommandBuffer cmd, uint32_t slot, Picture &from, Picture &to);        // Snapdragon Game Super Resolution 1 (framegen/veyamux/enlarge.hlsl), as large as `to`; not in the same slot as draw. false: it cannot
private:
    bool prepare(); void run(VkCommandBuffer cmd, uint32_t slot, uint32_t pass, int shader, const Picture &from, Picture &to);
    vks::VulkanDevice *device_ = nullptr; std::string shaders_; uint32_t slots_ = 0; bool tried_ = false, ready_ = false; Gpu gpu_; Picture grid_, out_;
    VkSampler sampler_ = VK_NULL_HANDLE; VkDescriptorSetLayout layout_ = VK_NULL_HANDLE; VkPipelineLayout pipeLayout_ = VK_NULL_HANDLE; VkPipeline pipe_[CrtLooks + 1] = {}; VkDescriptorPool pool_ = VK_NULL_HANDLE; std::vector<VkDescriptorSet> sets_; vks::Buffer numbers_;
};

}  // namespace vey
