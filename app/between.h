// VeyAmux's own frame generation for everything VeyAmux itself shows: retro games, films, streams and the test. The same passes as in a
// PS5 game (framegen/veyamux/plan.h), run by the title's own Vulkan.
#pragma once
#include <string>

#include "../framegen/include/framegen.h"
#include "../framegen/veyamux/plan.h"
#include "gpu.h"

namespace vey {

class Between {
public:
    // slots: pictures of the program that can be on their way at once. false: not a size it is made for, or the chip refused (error)
    // fine: the motion is looked for as finely as in VeyAmux for Linux, not only at a quarter of the size. network: MihawkGen's (its file), whose
    // picture is mixed in where its motion fits better, as Linux does since 2.5.1: no ghost of both pictures where only one shows what is there
    bool open(vks::VulkanDevice *device, const std::string &shaders, uint32_t width, uint32_t height, uint32_t slots, std::string &error, bool fine = false, const std::string &network = "", VkFormat colour = VK_FORMAT_R8G8B8A8_UNORM);        // colour: of the pictures in and out
    bool network() const { return net_ != nullptr; }
    void close();
    bool ready() const { return device_ != nullptr; }
    // One picture between two: at t (0 the earlier, 1 the later). All three have the size it was opened with; the two are ready for sampling,
    // `out` is in the general layout. number: the later one's, counted up by one for every picture there is, so that work on the earlier one is
    // not done again, nor taken for that of another. The same two again with another t costs little.
    // calm: anti-flicker for the later one first (only when opened `fine`): the earlier one and the one before it as they were, whether that is there,
    // and where the calmed picture goes (it is ready for sampling then, and should be `before` the next time)
    struct Calm { VkImageView earlier, first; bool history; Picture *out; };
    void record(VkCommandBuffer cmd, uint32_t slot, int64_t number, VkImageView before, VkImageView after, float t, VkImageView out, const Calm *calm = nullptr);
    ~Between() { close(); }
private:
    enum { kSets = 2 * FG_PASSES + 3, kMixed = FG_SHADERS, kDoubt, kGuard, kCalm, kShaders };      // (kMixed to kGuard only with the network, kCalm only when fine)
    void run(VkCommandBuffer cmd, uint32_t slot, int side, int from, int to);
    vks::VulkanDevice *device_ = nullptr;
    fg_plan plan_{};
    Picture image_[FG_IMAGES]; VkImageView now_[FG_WORK] = {}; bool fresh_ = true;
    VkSampler sampler_ = VK_NULL_HANDLE; VkDescriptorPool pool_ = VK_NULL_HANDLE; VkDescriptorSetLayout layout_[kShaders] = {}; VkPipelineLayout pipeLayout_[kShaders] = {}; VkPipeline pipe_[kShaders] = {};
    Picture aligned_[2]; int turn_ = 0; int64_t calmed_ = -1; void calm(VkCommandBuffer cmd, uint32_t slot, int64_t number, int field, VkImageView after, const Calm &c);
    Picture mixed_, doubt_;                            // with the network: the picture before the last word (framegen/veyamux/guard.hlsl)
    fg_context *net_ = nullptr; VkImageView field_[2] = {}; int kind(const fg_pass &p) const { return net_ && p.shader == FG_BETWEEN ? int(kMixed) : p.shader; }
    std::vector<VkDescriptorSet> sets_; vks::Buffer numbers_; uint32_t slots_ = 0;
    int side_ = 0; int64_t number_ = -1;               // the later one of the two it worked on last
};

}  // namespace vey
