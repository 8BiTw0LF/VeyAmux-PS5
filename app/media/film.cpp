#include "film.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>

extern "C" {
#include <libavutil/frame.h>
#include <libavutil/pixdesc.h>
}
#include "../retro.h"

namespace vey {

void Film::close() { if (!device_) return; vkDeviceWaitIdle(device_->logicalDevice); free(); let(device_->logicalDevice, kept_); let(device_->logicalDevice, old_); device_ = nullptr; }
void Film::let(VkDevice d, std::vector<Kept> &k) { for (Kept &x : k) { if (x.at) vkUnmapMemory(d, x.memory); vkDestroyBuffer(d, x.buffer, nullptr); vkFreeMemory(d, x.memory, nullptr); } k.clear(); }
bool Film::make(size_t bytes, int count, uint8_t **at) {
    std::lock_guard l(keptM_); if (!device_) return false;
    if (kept_.size() < size_t(count) || kept_[0].bytes < bytes) {
        old_.insert(old_.end(), kept_.begin(), kept_.end()); kept_.clear(); const VkDevice d = device_->logicalDevice;
        for (int i = 0; i < count; ++i) {
            Kept k; k.bytes = bytes; VkBufferCreateInfo b{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO }; b.size = bytes; b.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT; VkMemoryRequirements r{}; bool ok = vkCreateBuffer(d, &b, nullptr, &k.buffer) == VK_SUCCESS; if (ok) vkGetBufferMemoryRequirements(d, k.buffer, &r);
            VkMemoryAllocateInfo a{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; a.allocationSize = (r.size + 0x3fff) & ~VkDeviceSize(0x3fff); VkBool32 found = VK_FALSE; if (ok) a.memoryTypeIndex = device_->getMemoryType(r.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &found); void *p = nullptr;
            ok = ok && found && vkAllocateMemory(d, &a, nullptr, &k.memory) == VK_SUCCESS && vkBindBufferMemory(d, k.buffer, k.memory, 0) == VK_SUCCESS && vkMapMemory(d, k.memory, 0, VK_WHOLE_SIZE, 0, &p) == VK_SUCCESS; k.at = static_cast<uint8_t *>(p); kept_.push_back(k);
            if (!ok) { logLine("film: no room for %d pictures of %zu MB", count, bytes >> 20); let(d, kept_); return false; }
        }
    }
    for (int i = 0; i < count; ++i) at[i] = kept_[size_t(i)].at;
    return true;
}
void Film::begin() { if (std::lock_guard l(keptM_); device_ && !old_.empty()) { vkDeviceWaitIdle(device_->logicalDevice); let(device_->logicalDevice, old_); } for (int64_t &n : number_) n = -1; for (int64_t &n : clean_) n = -1; failed_ = false; generating_ = false; ++count_; }

void Film::free() {
    const VkDevice d = device_->logicalDevice; gpu_.open(device_, VK_NULL_HANDLE); between_.close(); tried_ = false;
    for (Picture *p : { &plane_[0], &plane_[1], &plane_[2], &raw_[0], &raw_[1], &raw_[2], &real_[0], &real_[1], &real_[2], &made_ }) gpu_.destroy(*p);
    vkDestroyPipeline(d, pipe_, nullptr); vkDestroyPipelineLayout(d, pipeLayout_, nullptr); vkDestroyDescriptorSetLayout(d, layout_, nullptr); vkDestroyDescriptorPool(d, pool_, nullptr); vkDestroySampler(d, sampler_, nullptr); vkDestroyQueryPool(d, timer_, nullptr);
    pipe_ = VK_NULL_HANDLE; pipeLayout_ = VK_NULL_HANDLE; layout_ = VK_NULL_HANDLE; pool_ = VK_NULL_HANDLE; sampler_ = VK_NULL_HANDLE; timer_ = VK_NULL_HANDLE; sets_.clear();
    for (vks::Buffer &b : staging_) b.destroy();
    staging_.clear(); pair_ = -1; numbers_.destroy(); numbers_ = {}; format_ = -1; ms_ = 0;
    for (int64_t &n : number_) n = -1;
    for (int64_t &n : clean_) n = -1;
}

bool Film::prepare(const AVFrame *f) {
    const bool deep = hdr && (f->color_trc == AVCOL_TRC_SMPTE2084 || f->color_trc == AVCOL_TRC_ARIB_STD_B67);
    if (deep == deep_ && f->format == format_ && f->width == width_ && f->height == height_) return !failed_;
    const VkDevice d = device_->logicalDevice; vkDeviceWaitIdle(d); free(); failed_ = true; deep_ = deep; format_ = f->format; width_ = f->width; height_ = f->height;
    const AVPixFmtDescriptor *k = av_pix_fmt_desc_get(AVPixelFormat(f->format)); const char *const name = k ? k->name : "?";
    if (!k || !(k->flags & AV_PIX_FMT_FLAG_PLANAR) || (k->flags & (AV_PIX_FMT_FLAG_RGB | AV_PIX_FMT_FLAG_BE | AV_PIX_FMT_FLAG_HWACCEL)) || k->nb_components < 3 || (k->comp[1].step != (k->comp[0].depth > 8 ? 2 : 1) && k->comp[1].plane != k->comp[2].plane) || f->width < 16 || f->height < 16 || f->width > 8192 || f->height > 8192) { logLine("film: pictures of the kind %s, %d x %d, cannot be shown", name, f->width, f->height); return false; }
    // what is small is enlarged on the way (frame generation needs some room), what is larger than the screen made to fit
    double by = f->height < 720 && f->width < 1280 ? std::min(3., 720. / f->height) : 1; by = std::min({ by, 3840. / f->width, 2160. / f->height });
    const uint32_t w = uint32_t(f->width * by + .5) & ~1u, h = uint32_t(f->height * by + .5) & ~1u; const VkFormat one = k->comp[0].depth > 8 ? VK_FORMAT_R16_UNORM : VK_FORMAT_R8_UNORM, two = k->comp[0].depth > 8 ? VK_FORMAT_R16G16_UNORM : VK_FORMAT_R8G8_UNORM; planes_ = k->comp[1].plane == k->comp[2].plane ? 2 : 3; const uint32_t cw = uint32_t(AV_CEIL_RSHIFT(f->width, k->log2_chroma_w)), ch = uint32_t(AV_CEIL_RSHIFT(f->height, k->log2_chroma_h));
    const VkImageUsageFlags in = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, out = in | VK_IMAGE_USAGE_STORAGE_BIT; bool ok = true; const VkFormat colour = deep ? VK_FORMAT_A2B10G10R10_UNORM_PACK32 : VK_FORMAT_R8G8B8A8_UNORM;
    for (int i = 0; i < 3; ++i) ok = ok && (i >= planes_ || gpu_.make(plane_[i], i ? cw : uint32_t(f->width), i ? ch : uint32_t(f->height), i && planes_ == 2 ? two : one, in)) && gpu_.make(raw_[i], w, h, colour, out) && gpu_.make(real_[i], w, h, colour, out);
    ok = ok && gpu_.make(made_, w, h, colour, out);
    VkSamplerCreateInfo si{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO }; si.magFilter = si.minFilter = VK_FILTER_LINEAR; si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; ok = ok && vkCreateSampler(d, &si, nullptr, &sampler_) == VK_SUCCESS;
    std::vector<VkDescriptorSetLayoutBinding> b{ { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr }, { 16, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr } }; for (uint32_t i = 1; i <= 3; ++i) b.push_back({ i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr });
    VkDescriptorSetLayoutCreateInfo l{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO }; l.bindingCount = uint32_t(b.size()); l.pBindings = b.data(); ok = ok && vkCreateDescriptorSetLayout(d, &l, nullptr, &layout_) == VK_SUCCESS;
    VkPipelineLayoutCreateInfo pl{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO }; pl.setLayoutCount = 1; pl.pSetLayouts = &layout_; ok = ok && vkCreatePipelineLayout(d, &pl, nullptr, &pipeLayout_) == VK_SUCCESS;
    std::ifstream file(shaders_ + "film.comp.spv", std::ios::binary); const std::vector<char> code{ std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() }; ok = ok && code.size() > 20 && code.size() % 4 == 0;
    if (ok) {
        std::vector<uint32_t> words(code.size() / 4); std::memcpy(words.data(), code.data(), code.size()); VkShaderModuleCreateInfo mi{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO }; mi.codeSize = code.size(); mi.pCode = words.data(); VkShaderModule m = VK_NULL_HANDLE; ok = vkCreateShaderModule(d, &mi, nullptr, &m) == VK_SUCCESS;
        VkComputePipelineCreateInfo c{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO }; c.stage = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, m, "main", nullptr }; c.layout = pipeLayout_; ok = ok && vkCreateComputePipelines(d, VK_NULL_HANDLE, 1, &c, nullptr, &pipe_) == VK_SUCCESS; vkDestroyShaderModule(d, m, nullptr);
    }
    const uint32_t n = slots_ * kSets; const VkDescriptorPoolSize sizes[] = { { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, n }, { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, n }, { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, n * 3 } };
    VkDescriptorPoolCreateInfo dp{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO }; dp.maxSets = n; dp.poolSizeCount = 3; dp.pPoolSizes = sizes; ok = ok && vkCreateDescriptorPool(d, &dp, nullptr, &pool_) == VK_SUCCESS; sets_.assign(n, VK_NULL_HANDLE);
    for (VkDescriptorSet &s : sets_) { VkDescriptorSetAllocateInfo a{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO }; a.descriptorPool = pool_; a.descriptorSetCount = 1; a.pSetLayouts = &layout_; ok = ok && vkAllocateDescriptorSets(d, &a, &s) == VK_SUCCESS; }
    const VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT; ok = ok && device_->createBuffer(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, host, &numbers_, VkDeviceSize(n) * kNumbers) == VK_SUCCESS && numbers_.map() == VK_SUCCESS;
    staging_.assign(n, {}); timed_.assign(slots_, 0); const VkQueryPoolCreateInfo q{ VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, nullptr, 0, VK_QUERY_TYPE_TIMESTAMP, 2 * slots_, 0 }; if (vkCreateQueryPool(d, &q, nullptr, &timer_) != VK_SUCCESS) timer_ = VK_NULL_HANDLE;
    if (!ok) { logLine("film: no room for its pictures (%d x %d)", f->width, f->height); return false; }
    failed_ = false; logLine("film: %s, shown at %u x %u%s", name, w, h, deep ? " in HDR" : ""); return true;
}

bool Film::convert(VkCommandBuffer cmd, uint32_t slot, uint32_t set, const AVFrame *f, Picture &to) {
    const uint32_t n = slot * kSets + set; const AVPixFmtDescriptor *k = av_pix_fmt_desc_get(AVPixelFormat(f->format)); const int bits = k->comp[0].depth, bytes = bits > 8 ? 2 : 1; size_t from[3] = {}; uint32_t row[3] = {}; VkBuffer source = VK_NULL_HANDLE;
    const auto wide1 = [&](int i) { return size_t(bytes) * (i && planes_ == 2 ? 2 : 1); };      // one sample of this plane
    for (int i = 0; i < planes_; ++i) if (!f->data[i]) return false;
    if (planes_ == 2) {                                // from the console's decoder: it lies in the graphics chip's memory already
        std::lock_guard l(keptM_);
        for (const std::vector<Kept> *list : { &kept_, &old_ }) for (const Kept &x : *list) if (!source && f->data[0] >= x.at && f->data[1] < x.at + x.bytes) { source = x.buffer; for (int i = 0; i < 2; ++i) { from[i] = size_t(f->data[i] - x.at); row[i] = uint32_t(size_t(f->linesize[i]) / wide1(i)); } }
        if (source) { VkBufferMemoryBarrier b{ VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER }; b.srcAccessMask = VK_ACCESS_HOST_WRITE_BIT | VK_ACCESS_MEMORY_WRITE_BIT; b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT; b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; b.buffer = source; b.size = VK_WHOLE_SIZE; vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_HOST_BIT | VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 1, &b, 0, nullptr); }
    }
    if (!source) {
        size_t size = 0; for (int i = 0; i < planes_; ++i) { from[i] = size; size += (size_t(plane_[i].width) * wide1(i) * plane_[i].height + 255) & ~size_t(255); }
        vks::Buffer &s = staging_[n];
        if (s.size < size) { s.destroy(); s = {}; if (device_->createBuffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &s, size) != VK_SUCCESS || s.map() != VK_SUCCESS) return false; }
        for (int i = 0; i < planes_; ++i) {
            const size_t line = size_t(plane_[i].width) * wide1(i); uint8_t *at = static_cast<uint8_t *>(s.mapped) + from[i];
            if (f->linesize[i] == int(line)) std::memcpy(at, f->data[i], line * plane_[i].height); else for (uint32_t y = 0; y < plane_[i].height; ++y) std::memcpy(at + y * line, f->data[i] + int64_t(y) * f->linesize[i], line);
        }
        source = s.buffer;
    }
    for (int i = 0; i < planes_; ++i) {
        Gpu::to(cmd, plane_[i], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, true); VkBufferImageCopy r{}; r.bufferOffset = from[i]; r.bufferRowLength = row[i]; r.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }; r.imageExtent = { plane_[i].width, plane_[i].height, 1 };
        vkCmdCopyBufferToImage(cmd, source, plane_[i].image, plane_[i].layout, 1, &r); Gpu::to(cmd, plane_[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    // from the file's numbers to 0..1 and -.5...5, and the colours' shares of red, green and blue
    const double most = (bytes == 2 ? 65535. : 255.) / double(1 << k->comp[0].shift), step = double(1 << (bits - 8)); const bool full = f->color_range == AVCOL_RANGE_JPEG;
    const bool wide = f->colorspace == AVCOL_SPC_BT2020_NCL || f->colorspace == AVCOL_SPC_BT2020_CL, old = f->colorspace == AVCOL_SPC_BT470BG || f->colorspace == AVCOL_SPC_SMPTE170M || (f->colorspace == AVCOL_SPC_UNSPECIFIED && f->height < 720);
    const double kr = wide ? .2627 : old ? .299 : .2126, kb = wide ? .0593 : old ? .114 : .0722, kg = 1 - kr - kb, whole = double((1 << bits) - 1);
    Numbers v{}; v.size[0] = float(to.width); v.size[1] = float(to.height); v.size[2] = float(f->width); v.size[3] = float(f->height);
    v.luma[0] = float((full ? 0 : 16 * step) / most); v.luma[1] = float(most / (full ? whole : 219 * step)); v.chroma[0] = float(128 * step / most); v.chroma[1] = float(most / (full ? whole : 224 * step));
    v.red[1] = float(2 * (1 - kr)); v.green[0] = float(-2 * (1 - kb) * kb / kg); v.green[1] = float(-2 * (1 - kr) * kr / kg); v.blue[0] = float(2 * (1 - kb));
    v.kind[0] = f->color_trc == AVCOL_TRC_SMPTE2084 ? 1 : f->color_trc == AVCOL_TRC_ARIB_STD_B67 ? 2 : 0; v.luma[2] = deep_; v.kind[1] = bits > 8; v.kind[2] = k->log2_chroma_w; v.kind[3] = planes_ == 2;
    std::memcpy(static_cast<char *>(numbers_.mapped) + size_t(n) * kNumbers, &v, sizeof(v)); Gpu::to(cmd, to, VK_IMAGE_LAYOUT_GENERAL, true);
    const VkDescriptorBufferInfo nb{ numbers_.buffer, VkDeviceSize(n) * kNumbers, sizeof(v) }; VkDescriptorImageInfo im[4]; VkWriteDescriptorSet w[5];
    for (uint32_t i = 0; i < 5; ++i) {
        w[i] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET }; w[i].dstSet = sets_[n]; w[i].dstBinding = i < 4 ? i : 16; w[i].descriptorCount = 1; w[i].descriptorType = i == 0 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : i < 4 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        if (i == 0) w[i].pBufferInfo = &nb; else { im[i - 1] = i < 4 ? VkDescriptorImageInfo{ sampler_, plane_[std::min(int(i) - 1, planes_ - 1)].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL } : VkDescriptorImageInfo{ VK_NULL_HANDLE, to.view, VK_IMAGE_LAYOUT_GENERAL }; w[i].pImageInfo = &im[i - 1]; }
    }
    vkUpdateDescriptorSets(device_->logicalDevice, 5, w, 0, nullptr); vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe_); vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeLayout_, 0, 1, &sets_[n], 0, nullptr); vkCmdDispatch(cmd, (to.width + 7) / 8, (to.height + 7) / 8, 1);
    Gpu::to(cmd, to, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL); return true;
}

Picture *Film::draw(VkCommandBuffer cmd, uint32_t slot, const Player::Moment &m, bool smooth, double refresh, bool twice) {
    if (!device_ || !m.from || !prepare(m.from)) return nullptr;
    if (timer_ && timed_[slot]) { uint64_t t[2] = {}; timed_[slot] = 0; if (vkGetQueryPoolResults(device_->logicalDevice, timer_, slot * 2, 2, sizeof(t), t, sizeof(uint64_t), VK_QUERY_RESULT_64_BIT) == VK_SUCCESS && t[1] > t[0]) { const float ms = float(double(t[1] - t[0]) * double(device_->properties.limits.timestampPeriod) / 1e6); ms_ = ms_ <= 0 ? ms : ms_ * .9f + ms * .1f; } }
    // (a picture is on the screen for several refreshes: what is here already is used again)
    const bool fits = m.to && m.to->format == m.from->format && m.to->width == m.from->width && m.to->height == m.from->height; const size_t a = size_t(m.number % 3), b = size_t((m.number + 1) % 3), c = size_t((m.number + 2) % 3);      // raw_: as the film has them; real_: calmed (anti-flicker), when frame generation has seen them
    if (number_[a] != m.number) { if (!convert(cmd, slot, 0, m.from, raw_[a])) return nullptr; number_[a] = m.number; clean_[a] = -1; }
    Picture &from = clean_[a] == m.number ? real_[a] : raw_[a];
    const double every = 1 / std::max(refresh, 24.); generating_ = smooth && fits && m.step > every * 1.4; double part = m.part;
    if (twice && generating_) { part = .5; if (m.part < .5 - every / m.step * .1) return &from; }                            // one picture between two, each for as long as the other
    if (!generating_ || part < every / m.step * .2) return &from;
    if (!tried_) { tried_ = true; std::string error; const bool made = between_.open(device_, shaders_ + "fg-", from.width, from.height, slots_, error, true, slow_ ? "" : network_, from.format); if (!error.empty()) logLine("film: %s", error.c_str()); added_ = 0; if (made) logLine("film: frame generation at %u x %u%s", from.width, from.height, between_.network() ? ", with MihawkGen" : ""); }
    // more than half of the time a picture has, again and again: the network is left out, then
    if (between_.network() && ms_ > 550 * m.step) { if (++busy_ > 60) { logLine("film: %.1f ms for each added picture is too much: without MihawkGen", double(ms_)); slow_ = true; busy_ = 0; ms_ = 0; vkDeviceWaitIdle(device_->logicalDevice); between_.close(); tried_ = false; generating_ = false; return &from; } } else busy_ = 0;
    if (!between_.ready()) { generating_ = false; return &from; }
    if (number_[b] != m.number + 1) { if (!convert(cmd, slot, 1, m.to, raw_[b])) return &from; number_[b] = m.number + 1; clean_[b] = -1; }
    const int64_t pair = m.number + (count_ << 32); const bool work = pair != pair_; if (!work && (twice || (ms_ > 1000 * every * .8 && (++turn_ & 1)))) return &made_;     // too much for every refresh: every other one then
    const bool time = timer_ && work; if (time) { vkCmdResetQueryPool(cmd, timer_, slot * 2, 2); vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, timer_, slot * 2); }
    Gpu::to(cmd, made_, VK_IMAGE_LAYOUT_GENERAL, true); const bool third = number_[c] == m.number - 1; const Between::Calm calm{ raw_[a].view, raw_[third ? c : a].view, third, &real_[b] }; between_.record(cmd, slot, pair, from.view, raw_[b].view, float(part), made_.view, &calm); clean_[b] = m.number + 1; pair_ = pair; if (++added_ == 200) logLine("film: %.1f ms for each added picture, of %.1f", double(ms_), 1000 * m.step);
    if (time) { vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, timer_, slot * 2 + 1); timed_[slot] = 1; }
    Gpu::to(cmd, made_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL); return &made_;
}

}  // namespace vey
