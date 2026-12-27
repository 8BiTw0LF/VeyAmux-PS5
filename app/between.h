// VeyAmux's own frame generation for everything VeyAmux itself shows: retro games, films, streams and the test. The same passes as in a
// PS5 game (framegen/veyamux/plan.h), run by the title's own Vulkan.
#pragma once
#include <string>

#include "../framegen/veyamux/plan.h"
#include "gpu.h"

namespace vey {

class Between {
public:
    // slots: pictures of the program that can be on their way at once. false: not a size it is made for, or the chip refused (error)
    bool open(vks::VulkanDevice *device, const std::string &shaders, uint32_t width, uint32_t height, uint32_t slots, std::string &error);
    void close();
    bool ready() const { return device_ != nullptr; }
    // One picture between two: at t (0 the earlier, 1 the later). All three have the size it was opened with; the two are ready for sampling,
    // `out` is in the general layout. number: the later one's, counted up by one for every picture there is, so that work on the earlier one is
    // not done again, nor taken for that of another. The same two again with another t costs little.
    void record(VkCommandBuffer cmd, uint32_t slot, int64_t number, VkImageView before, VkImageView after, float t, VkImageView out);
    ~Between() { close(); }
private:
    enum { kSets = 2 * FG_PASSES };
    void run(VkCommandBuffer cmd, uint32_t slot, int side, int from, int to);
    vks::VulkanDevice *device_ = nullptr;
    fg_plan plan_{};
    Picture image_[FG_IMAGES]; VkImageView now_[FG_WORK] = {}; bool fresh_ = true;
    VkSampler sampler_ = VK_NULL_HANDLE; VkDescriptorPool pool_ = VK_NULL_HANDLE; VkDescriptorSetLayout layout_[FG_SHADERS] = {}; VkPipelineLayout pipeLayout_[FG_SHADERS] = {}; VkPipeline pipe_[FG_SHADERS] = {};
    std::vector<VkDescriptorSet> sets_; vks::Buffer numbers_; uint32_t slots_ = 0;
    int side_ = 0; int64_t number_ = -1;               // the later one of the two it worked on last
};

}  // namespace vey
