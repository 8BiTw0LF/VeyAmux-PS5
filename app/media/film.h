// A film on the graphics chip: its pictures as they come from the player, and the ones VeyAmux's own frame generation puts between them, so that
// a film has twice as many of them.
#pragma once
#include "../between.h"
#include "../gpu.h"
#include "player.h"
#include <mutex>

namespace vey {

class Film : public ChipRoom {
public:
    void open(vks::VulkanDevice *device, const std::string &shaders, uint32_t slots, const std::string &network) { device_ = device; shaders_ = shaders; slots_ = slots; network_ = network; }      // shaders: "<folder>/"; network: MihawkGen's file
    void close();
    void begin();                                      // another film: nothing before belongs to it
    bool make(size_t bytes, int count, uint8_t **at) override;                       // memory for the console's decoder (from its own thread)
    ~Film() override = default;
    // the picture for this refresh (null: none yet). smooth: with pictures in between; twice: never more than one between two (films: more looks unreal)
    Picture *draw(VkCommandBuffer cmd, uint32_t slot, const Player::Moment &m, bool smooth, double refresh, bool twice = false);
    float cost() const { return ms_; }                 // the graphics chip's time for a new pair of pictures, in ms
    float aspect() const { return height_ ? float(width_) / float(height_) : 16.f / 9; }
    bool generating() const { return generating_; }
    bool hdr = false;                                  // the screen is an HDR one: HDR pictures stay as they are
    bool deep() const { return deep_; }                // the picture is an HDR one (BT.2020, PQ, 10 bits)

private:
    struct Numbers { float size[4], luma[4], chroma[4], red[4], green[4], blue[4]; int32_t kind[4]; };
    static constexpr uint32_t kSets = 2, kNumbers = 256;                             // two pictures at most are new at one refresh
    struct Kept { VkBuffer buffer = VK_NULL_HANDLE; VkDeviceMemory memory = VK_NULL_HANDLE; uint8_t *at = nullptr; size_t bytes = 0; };
    std::mutex keptM_; std::vector<Kept> kept_, old_;  // (old_: smaller ones a film before used; freed when nothing reads them)
    static void let(VkDevice d, std::vector<Kept> &k);
    bool prepare(const AVFrame *f);
    bool convert(VkCommandBuffer cmd, uint32_t slot, uint32_t set, const AVFrame *f, Picture &to);
    void free();
    vks::VulkanDevice *device_ = nullptr; Gpu gpu_; std::string shaders_, network_; uint32_t slots_ = 0;
    Picture plane_[3], raw_[3], real_[3], made_; int64_t number_[3] = { -1, -1, -1 }, clean_[3] = { -1, -1, -1 }, count_ = 0, pair_ = -1; Between between_;
    int format_ = -1, planes_ = 3, width_ = 0, height_ = 0; bool deep_ = false, failed_ = false, tried_ = false, generating_ = false, slow_ = false; uint32_t turn_ = 0, busy_ = 0, added_ = 0;
    VkDescriptorSetLayout layout_ = VK_NULL_HANDLE; VkPipelineLayout pipeLayout_ = VK_NULL_HANDLE; VkPipeline pipe_ = VK_NULL_HANDLE; VkDescriptorPool pool_ = VK_NULL_HANDLE; VkSampler sampler_ = VK_NULL_HANDLE; VkQueryPool timer_ = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> sets_; std::vector<vks::Buffer> staging_; std::vector<uint8_t> timed_; vks::Buffer numbers_; float ms_ = 0;
};

}  // namespace vey
