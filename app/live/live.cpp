#include "live.h"

#include <algorithm>
#include <cmath>
#include <cstring>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
}
#include "../retro.h"

namespace vey {

namespace {
constexpr int kRate = 48000;
double ms(std::chrono::steady_clock::duration d) { return std::chrono::duration<double, std::milli>(d).count(); }
void blend(std::atomic<double> &a, double v) { const double o = a; a = o <= 0 ? v : o + .1 * (v - o); }
AVCodecID idOf(Live::Codec c) { return c == Live::Codec::H264 ? AV_CODEC_ID_H264 : c == Live::Codec::Hevc ? AV_CODEC_ID_HEVC : AV_CODEC_ID_AV1; }
}  // namespace

// ---- opening and closing

void Live::open() { close(); std::lock_guard l(m_); error_ = nullptr; lost_ = 0; decodeMs_ = waitMs_ = 0; came_.clear(); wantKey_ = true; state_ = State::Opening; }
void Live::end(const Text *why) { std::lock_guard l(m_); if (state_ == State::Closed || state_ == State::Ended) return; error_ = why; state_ = State::Ended; }
void Live::clear() {
    pieces_.clear(); for (Shown &s : ready_) av_frame_free(&s.frame);
    ready_.clear(); av_frame_free(&before_.frame); av_frame_free(&now_.frame);
}
void Live::close() {
    { std::lock_guard l(m_); stop_ = true; } cv_.notify_all();
    if (decoder_.joinable()) {
        while (decoding_ && !(chip_ && chip_->stuck())) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        if (decoding_) { chip_->leave(); decoder_.detach(); decoding_ = false; } else decoder_.join();
    }
    { std::lock_guard l(m_); clear(); chip_.reset(); avcodec_free_context(&video_); state_ = State::Closed; stop_ = false; }
    std::lock_guard s(soundM_); avcodec_free_context(&opus_); av_frame_free(&opusFrame_); heard_.clear(); heardAt_ = 0; rolling_ = false; channels_ = 2;
}

// ---- pictures

bool Live::software() {
    onChip_ = false; const AVCodec *c = avcodec_find_decoder(idOf(codec_)); avcodec_free_context(&video_); if (!c) return false;
    video_ = avcodec_alloc_context3(c); video_->flags |= AV_CODEC_FLAG_LOW_DELAY; video_->thread_type = FF_THREAD_SLICE; video_->thread_count = 6; video_->width = width_; video_->height = height_;
    return avcodec_open2(video_, c, nullptr) >= 0;
}
bool Live::pictures(Codec codec, int width, int height, bool deep) {
    if (decoding_ && codec == codec_) { std::lock_guard l(m_); logLine("live: now %d x %d", width, height); width_ = width; height_ = height; resized_ = true; return true; }
    if (state_ != State::Opening || decoder_.joinable()) return false;
    resized_ = false;
    codec_ = codec; width_ = width; height_ = height; deep_ = deep; std::shared_ptr<ChipDecoder> chip;
    if (room && codec != Codec::Av1) {
        AVCodecParameters *p = avcodec_parameters_alloc(); p->codec_type = AVMEDIA_TYPE_VIDEO; p->codec_id = idOf(codec); p->width = width; p->height = height; p->format = deep ? AV_PIX_FMT_YUV420P10LE : AV_PIX_FMT_YUV420P;
        p->color_range = AVCOL_RANGE_MPEG; p->color_space = deep ? AVCOL_SPC_BT2020_NCL : AVCOL_SPC_BT709; p->color_trc = deep ? AVCOL_TRC_SMPTE2084 : AVCOL_TRC_BT709; p->color_primaries = deep ? AVCOL_PRI_BT2020 : AVCOL_PRI_BT709;
        chip = std::make_shared<ChipDecoder>(); std::string why; if (!chip->open(p, *room, why, true)) { logLine("live: decoded by the processor (%s)", why.c_str()); chip.reset(); }
        avcodec_parameters_free(&p);
    }
    onChip_ = chip != nullptr; if (!chip && !software()) { logLine("live: no decoder for this"); return false; }
    std::lock_guard l(m_); chip_ = chip; wantKey_ = true; decoding_ = true; decoder_ = std::thread([this, chip] { decode(chip); }); return true;
}
bool Live::picture(const uint8_t *data, size_t size, bool key) {
    std::lock_guard l(m_); if (stop_ || !decoding_ || !size) return true;
    if (key) { pieces_.clear(); wantKey_ = false; }    // (nothing before it is needed any more)
    else if (wantKey_) return false;
    else if (pieces_.size() >= kWaiting) { lost_ += int(pieces_.size()) + 1; pieces_.clear(); wantKey_ = true; return false; }
    std::vector<uint8_t> room1; if (!spare_.empty()) { room1.swap(spare_.back()); spare_.pop_back(); }
    room1.resize(size + AV_INPUT_BUFFER_PADDING_SIZE); std::memcpy(room1.data(), data, size); std::memset(room1.data() + size, 0, AV_INPUT_BUFFER_PADDING_SIZE);
    const auto now = Clock::now(); came_.push_back(now); while (now - came_.front() > std::chrono::seconds(1)) came_.pop_front();
    pieces_.push_back({ std::move(room1), key, now }); cv_.notify_all(); return !wantKey_;
}
void Live::decode(std::shared_ptr<ChipDecoder> chip) {
    AVPacket *p = av_packet_alloc(); AVFrame *f = av_frame_alloc(); int64_t count = 0;
    while (!stop_) {
        Piece piece; { std::unique_lock l(m_); cv_.wait(l, [&] { return stop_ || !pieces_.empty(); }); if (stop_) break; piece = std::move(pieces_.front()); pieces_.pop_front(); }
        if (chip && resized_.exchange(false)) { { std::lock_guard l(m_); chip_.reset(); } chip.reset(); logLine("live: FFmpeg goes on: the chip was opened for another size"); if (!software()) { end(&tr::liveNoDecoder); break; } }
        const auto began = Clock::now(); av_packet_unref(p); p->data = piece.data.data(); p->size = int(piece.data.size() - AV_INPUT_BUFFER_PADDING_SIZE); p->pts = p->dts = count++; if (piece.key) p->flags |= AV_PKT_FLAG_KEY;
        const int e = chip ? chip->send(p) : avcodec_send_packet(video_, p); if (chip && chip->left()) return;
        if (chip && e < 0) { logLine("live: FFmpeg goes on: the chip cannot decode this"); { std::lock_guard l(m_); chip_.reset(); } chip.reset(); if (!software()) { end(&tr::liveNoDecoder); break; } wantKey_ = true; continue; }
        if (e < 0 || (chip && chip->lost())) { ++lost_; wantKey_ = true; }
        while ((chip ? chip->receive(f) : avcodec_receive_frame(video_, f)) >= 0) {
            blend(decodeMs_, ms(Clock::now() - began)); AVFrame *keep = av_frame_alloc(); av_frame_move_ref(keep, f); std::lock_guard l(m_); if (state_ == State::Opening) { state_ = State::Playing; logLine("live: first picture, %d x %d", keep->width, keep->height); }
            ready_.push_back({ keep, piece.at, Clock::now(), 0 }); while (ready_.size() > 3) { av_frame_free(&ready_.front().frame); ready_.pop_front(); }
        }
        std::lock_guard l(m_); if (spare_.size() < kWaiting) spare_.push_back(std::move(piece.data));
    }
    p->data = nullptr; p->size = 0; av_packet_free(&p); av_frame_free(&f); decoding_ = false;
}

// A new picture is shown together with the way to it: the moment it is there, the pictures between it and the one before begin, and it comes itself
// as the last of them. So it is at most the part of a picture late that it takes to show them (as in the retro games, app/pacing.h).
bool Live::moment(double refresh, bool smooth, Player::Moment &out) {
    std::lock_guard l(m_); const double every = 1 / std::max(refresh, 24.);
    const auto take = [&] {
        // one more than this waits: the way to this one is left out, and it is made up for without losing any. When there is no way to leave out, and
        // it goes on, the older are let go
        const bool direct = !smooth || step_ < every * 1.4, more = ready_.size() > 1; late_ = more ? late_ + 1 : 0;
        for (const size_t most = direct && late_ > 6 ? 1 : 2; ready_.size() > most; late_ = 0) { av_frame_free(&ready_.front().frame); ready_.pop_front(); }
        const Shown s = ready_.front(); ready_.pop_front(); const double apart = ms(s.at - now_.at) / 1000;
        av_frame_free(&before_.frame); before_ = now_; now_ = s; now_.number = ++number_;
        // the time between them, as it has been lately; a still picture (nothing came for long) has no way to it
        if (apart > .1 || !before_.frame || before_.frame->width != now_.frame->width || before_.frame->height != now_.frame->height) part_ = 1; else { step_ += .2 * (std::max(apart, .004) - step_); part_ = 0; }
        // (they all come just too late for a refresh: the way to one is left out, and from then on they are shown a refresh earlier)
        waited_ = ms(Clock::now() - s.there) / 1000 > every * 1.02 ? waited_ + 1 : 0; const bool sooner = waited_ > 8; if (sooner) waited_ = 0;
        if (direct || more || sooner) part_ = 1;
        blend(waitMs_, ms(Clock::now() - s.at));
    };
    if (part_ < 1) { part_ += every / step_; if (part_ > .97 || !ready_.empty()) part_ = 1; }        // (the next one is here already: this one is shown now)
    else if (!ready_.empty()) { take(); if (part_ < 1) { part_ = every / step_; if (part_ > .97) part_ = 1; } }
    if (!now_.frame) return false;
    out = {}; out.step = step_; if (part_ >= 1 || !before_.frame) { out.from = now_.frame; out.number = now_.number; return true; }
    out.from = before_.frame; out.to = now_.frame; out.number = now_.number - 1; out.part = part_; return true;
}
Live::Info Live::info() const {
    std::lock_guard l(m_); Info i; i.codec = codec_ == Codec::H264 ? "H.264" : codec_ == Codec::Hevc ? "HEVC" : "AV1"; i.width = width_; i.height = height_; i.deep = deep_; i.chip = onChip_; i.lost = lost_; i.decodeMs = decodeMs_; i.waitMs = waitMs_;
    const auto now = Clock::now(); i.fps = double(std::count_if(came_.begin(), came_.end(), [&](const auto &t) { return now - t < std::chrono::seconds(1); })); return i;
}

// ---- sound

bool Live::sound(int channels, int streams, int coupled, const uint8_t *mapping) {
    if (channels != 2 && channels != 6 && channels != 8) return false;
    std::lock_guard l(soundM_); avcodec_free_context(&opus_); av_frame_free(&opusFrame_); const AVCodec *c = avcodec_find_decoder(AV_CODEC_ID_OPUS); if (!c) return false;
    opus_ = avcodec_alloc_context3(c); opus_->sample_rate = kRate; av_channel_layout_uninit(&opus_->ch_layout); opus_->ch_layout.order = AV_CHANNEL_ORDER_UNSPEC; opus_->ch_layout.nb_channels = channels;
    // what stands at the beginning of an Opus file: family 255, so that the channels come in the order of the mapping
    std::vector<uint8_t> h{ 'O', 'p', 'u', 's', 'H', 'e', 'a', 'd', 1, uint8_t(channels), 0, 0, 0x80, 0xbb, 0, 0, 0, 0, 255, uint8_t(streams), uint8_t(coupled) }; h.insert(h.end(), mapping, mapping + channels);
    opus_->extradata = static_cast<uint8_t *>(av_mallocz(h.size() + AV_INPUT_BUFFER_PADDING_SIZE)); std::memcpy(opus_->extradata, h.data(), h.size()); opus_->extradata_size = int(h.size());
    if (avcodec_open2(opus_, c, nullptr) < 0) { avcodec_free_context(&opus_); logLine("live: no decoder for the sound"); return false; }
    opusFrame_ = av_frame_alloc(); channels_ = channels > 2 ? 8 : 2; heard_.clear(); heardAt_ = 0; rolling_ = false; return true;
}
void Live::heard(const uint8_t *data, int size) {
    std::lock_guard l(soundM_); if (!opus_) return;
    const size_t of = size_t(channels_); const auto room1 = [&](size_t n) { if (heardAt_ > size_t(kRate) * of / 4) { heard_.erase(heard_.begin(), heard_.begin() + std::ptrdiff_t(heardAt_)); heardAt_ = 0; } const size_t at = heard_.size(); heard_.resize(at + n * of, 0); return heard_.data() + at; };
    if (!data || size <= 0) { room1(size_t(packet_)); return; }
    AVPacket *p = av_packet_alloc(); if (av_new_packet(p, size) < 0) { av_packet_free(&p); return; }
    std::memcpy(p->data, data, size_t(size)); const int e = avcodec_send_packet(opus_, p); av_packet_free(&p); if (e < 0) { room1(size_t(packet_)); return; }
    while (avcodec_receive_frame(opus_, opusFrame_) >= 0) {
        const int n = opusFrame_->nb_samples, have = opusFrame_->ch_layout.nb_channels; if (n <= 0) continue;
        packet_ = n; int16_t *to = room1(size_t(n));
        for (int c = 0; c < have && c < int(of); ++c) {   // (the two behind in a set of 5.1 stand at the sides of one of 7.1)
            const float *from = reinterpret_cast<const float *>(opusFrame_->extended_data[c]); const size_t place = size_t(have == 6 && c >= 4 ? c + 2 : c);
            if (opusFrame_->format == AV_SAMPLE_FMT_FLTP) for (int i = 0; i < n; ++i) to[size_t(i) * of + place] = int16_t(std::lrintf(std::clamp(from[i], -1.f, 1.f) * 32767));
        }
    }
    // never more than 90 ms behind: then on from 30
    if (const size_t waits = (heard_.size() - heardAt_) / of; waits > size_t(kRate) * 9 / 100) heardAt_ += (waits - size_t(kRate) * 3 / 100) * of;
}
void Live::audio(int16_t *to, int count, int channels, bool head) {
    std::unique_lock l(soundM_, std::try_to_lock); for (int i = 0; i < 40 && !l; ++i) { std::this_thread::sleep_for(std::chrono::microseconds(50)); (void)l.try_lock(); }      // (a round left out would be heard as a crack)
    if (!l || !opus_) return;
    const size_t of = size_t(channels_), have = (heard_.size() - heardAt_) / of; if (!rolling_ && have < size_t(kRate) / 50) return;       // it begins with 20 ms in hand, and again when it ran dry
    const size_t n = std::min(have, size_t(count)); rolling_ = n == size_t(count); speakers(heard_.data() + heardAt_, int(n), int(of), to, channels, head ? &head_ : nullptr); heardAt_ += n * of;
}

}  // namespace vey
