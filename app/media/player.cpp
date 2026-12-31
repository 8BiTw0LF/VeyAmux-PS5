#include "player.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <functional>
#include <memory>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/opt.h>
#include <libavutil/pixdesc.h>
#include <libswresample/swresample.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}
#include "../retro.h"

namespace vey {

namespace {
constexpr int kRate = 48000; constexpr size_t kPictures = 5, kBytes = size_t(192) << 20;
constexpr double kAhead = 4, kSoundAhead = 3;          // seconds that are read ahead
std::string why(int e) { char t[AV_ERROR_MAX_STRING_SIZE]; av_strerror(e, t, sizeof(t)); return t; }
std::string tag(const AVStream *s, const char *key) { const AVDictionaryEntry *e = av_dict_get(s->metadata, key, nullptr, 0); return e ? e->value : ""; }
std::string nameOf(const AVStream *s, bool sound) {
    std::string n = tag(s, "language"); if (n == "und") n.clear();
    for (char &c : n) c = char(std::toupper(uint8_t(c)));
    const std::string title = tag(s, "title"); if (!title.empty()) n += (n.empty() ? "" : " · ") + title;
    if (sound) { char layout[64] = ""; av_channel_layout_describe(&s->codecpar->ch_layout, layout, sizeof(layout)); std::string codec = avcodec_get_name(s->codecpar->codec_id); for (char &c : codec) c = char(std::toupper(uint8_t(c))); n += (n.empty() ? "" : " · ") + codec + " " + layout; }
    return n.empty() ? "#" + std::to_string(s->index) : n;
}
// FFmpeg gives every kind of text subtitle as a line of ASS: eight fields, then the words with their marks
std::string plain(const char *ass) {
    const char *p = ass; for (int i = 0; i < 8 && p; ++i) { p = std::strchr(p, ','); if (p) ++p; }
    std::string out; bool drawing = false;
    for (p = p ? p : ass; *p; ++p) {
        if (*p == '{') { const char *end = std::strchr(p, '}'); if (end) { for (const char *q = p; q < end; ++q) if (q[0] == '\\' && q[1] == 'p' && q[2] >= '0' && q[2] <= '9') drawing = q[2] != '0'; p = end; continue; } }
        if (*p == '\\' && (p[1] == 'N' || p[1] == 'n')) { out += '\n'; ++p; continue; }
        if (*p == '\\' && p[1] == 'h') { out += ' '; ++p; continue; }
        if (!drawing && *p != '\r') out += *p;
    }
    while (!out.empty() && (out.back() == '\n' || out.back() == ' ')) out.pop_back();
    return out;
}
struct Subtitles {                                     // one stream of text
    AVCodecContext *c = nullptr;
    explicit Subtitles(const AVStream *s) { const AVCodec *k = avcodec_find_decoder(s->codecpar->codec_id); if (!k) return; c = avcodec_alloc_context3(k); if (avcodec_parameters_to_context(c, s->codecpar) < 0 || (c->pkt_timebase = s->time_base, avcodec_open2(c, k, nullptr)) < 0) avcodec_free_context(&c); }
    ~Subtitles() { avcodec_free_context(&c); }
    Subtitles(const Subtitles &) = delete; Subtitles &operator=(const Subtitles &) = delete;
    bool line(AVPacket *p, const AVStream *s, double begin, double &from, double &to, std::string &text) {
        if (!c || p->pts == AV_NOPTS_VALUE) return false;
        AVSubtitle sub{}; int got = 0; if (avcodec_decode_subtitle2(c, &sub, &got, p) < 0 || !got) return false;
        const double base = av_q2d(s->time_base); from = double(p->pts) * base - begin + sub.start_display_time / 1000.;
        to = p->duration > 0 ? double(p->pts + p->duration) * base - begin : sub.end_display_time && sub.end_display_time != UINT32_MAX ? double(p->pts) * base - begin + sub.end_display_time / 1000. : from + 5;
        for (unsigned i = 0; i < sub.num_rects; ++i) if (const char *a = sub.rects[i]->ass) { const std::string t = plain(a); if (!t.empty()) text += (text.empty() ? "" : "\n") + t; }
        avsubtitle_free(&sub); return !text.empty();
    }
};
struct Bytes { const uint8_t *data; int64_t size, at; };
int64_t move(int64_t &at, int64_t size, int64_t to, int how) { if (how & AVSEEK_SIZE) return size < 0 ? AVERROR(ENOSYS) : size; how &= ~AVSEEK_FORCE; to += how == SEEK_CUR ? at : how == SEEK_END ? size : 0; if (to < 0 || (size >= 0 && to > size)) return AVERROR(EINVAL); return at = to; }
}  // namespace

void Player::fail(const std::string &w) { { std::lock_guard l(m_); error_ = w; } if (!stop_) logLine("film: %s", w.c_str()); state_ = State::Failed; cv_.notify_all(); }
std::string Player::error() { std::lock_guard l(m_); return error_; }
Player::Info Player::info() { std::lock_guard l(m_); return info_; }
std::vector<std::string> Player::sounds() { std::lock_guard l(m_); return soundNames_; }
std::vector<std::string> Player::subtitles() { std::lock_guard l(m_); std::vector<std::string> n; for (const Words &w : words_) n.push_back(w.name); return n; }
void Player::setSound(int i) { { std::lock_guard l(m_); if (i < 0 || i >= int(soundStreams_.size()) || i == sound_) return; wantedSound_ = i; if (seekTo_ < 0) seekTo_ = clock_.load(); } cv_.notify_all(); }
void Player::seek(double to) { { std::lock_guard l(m_); const double end = duration_; seekTo_ = std::max(0., end > 0 ? std::min(to, std::max(0., end - 1)) : to); } cv_.notify_all(); }

void Player::open(const std::string &url, const std::vector<std::string> &headers, double start) {
    const bool local = url.find("://") == std::string::npos; close(); Reel r; r.start = start; if (!local) r.picture = std::make_shared<WebFile>(url, headers); begin(r, local ? url : "");
}
void Player::open(const Reel &reel) { close(); begin(reel, ""); }
void Player::begin(const Reel &reel, const std::string &path) {
    av_log_set_level(AV_LOG_FATAL); reel_ = reel;
    stop_ = false; paused_ = false; waiting_ = true; seekTo_ = -1; clock_ = reel.start; duration_ = reel.duration; error_.clear(); info_ = {}; bytes_ = 0; read_ = 0; numbered_ = 0; serial_ = counted_ = 0; heardOn_ = false; from_ = 0; videoEnd_ = allRead_ = false;
    heardAt_ = 0; heard_.clear(); heardOf_ = 2; heardWide_ = false; head_.clear(); stretch_.clear(); speed_ = 1; rolling_ = false; silent_ = true; soundStreams_.clear(); soundNames_.clear(); words_.clear(); sound_ = 0; wantedSound_ = -1; subtitle_ = -1; state_ = State::Opening;
    ++epoch_; dry_ = 0; moved_ = 0; paced_ = false; sounding_ = false; pump_ = std::thread([this] { pump(); }); reader_ = std::thread([this, reel, path] { read(reel, path); });
}
void Player::close() {
    { std::lock_guard l(m_); stop_ = true; } for (const auto &x : { reel_.picture, reel_.sound }) if (x) x->stop(); cv_.notify_all();
    if (reader_.joinable()) reader_.join();
    if (pump_.joinable()) { pump_.join(); if (dry_ || moved_) logLine("film: the sound ran dry %d times, the pictures were moved by a refresh %d times", dry_.load(), moved_); }
    if (decoder_.joinable()) {
        while (decoding_ && !(chip_ && chip_->stuck())) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        if (decoding_) { chip_->leave(); decoder_.detach(); decoding_ = false; } else decoder_.join();
    }
    for (const auto &x : { reel_.picture, reel_.sound }) if (x) x->close();
    reel_ = {}; std::lock_guard l(m_); clear(); for (Shown &s : shown_) av_frame_free(&s.frame); shown_.clear();
    chip_.reset(); avcodec_free_context(&video_); avcodec_free_context(&speaker_); swr_free(&mixer_); state_ = State::Closed;
}
void Player::clear() {
    for (Piece &p : pieces_) av_packet_free(&p.packet);
    pieces_.clear(); bytes_ = 0; heard_.clear(); heardAt_ = 0; stretch_.clear(); rolling_ = false; videoEnd_ = allRead_ = false; ++serial_; ++epoch_;
}

bool Player::sounding(AVFormatContext *f, int stream) {
    avcodec_free_context(&speaker_); swr_free(&mixer_); mixFormat_ = -1; if (stream < 0) return false;
    const AVStream *s = f->streams[stream]; const AVCodec *k = avcodec_find_decoder(s->codecpar->codec_id); if (!k) return false;
    speaker_ = avcodec_alloc_context3(k); if (avcodec_parameters_to_context(speaker_, s->codecpar) < 0) return false;
    speaker_->pkt_timebase = s->time_base; const int e = avcodec_open2(speaker_, k, nullptr); if (e < 0) logLine("film: no sound: %s", why(e).c_str());
    return e >= 0;
}
void Player::hear(AVFrame *f, double base) {
    if (mixFormat_ != f->format || mixRate_ != f->sample_rate || mixLayout_ != f->ch_layout.nb_channels) {
        swr_free(&mixer_); AVChannelLayout from{}; if (f->ch_layout.order == AV_CHANNEL_ORDER_UNSPEC) av_channel_layout_default(&from, f->ch_layout.nb_channels); else av_channel_layout_copy(&from, &f->ch_layout);
        if (mixFormat_ < 0) { std::lock_guard l(m_); heardOf_ = from.nb_channels > 2 ? 8 : 2; heardWide_ = heardOf_ == 8; }       // (the same for the whole track)
        // the two behind in a set of 5.1 stand at the sides of one of 7.1
        const AVChannelLayout behind = AV_CHANNEL_LAYOUT_5POINT1_BACK, four = AV_CHANNEL_LAYOUT_5POINT0_BACK, stereo = AV_CHANNEL_LAYOUT_STEREO, all = AV_CHANNEL_LAYOUT_7POINT1; if (av_channel_layout_compare(&from, &behind) == 0) from = AV_CHANNEL_LAYOUT_5POINT1; else if (av_channel_layout_compare(&from, &four) == 0) from = AV_CHANNEL_LAYOUT_5POINT0;
        int e = swr_alloc_set_opts2(&mixer_, heardOf_ == 8 ? &all : &stereo, AV_SAMPLE_FMT_S16, kRate, &from, AVSampleFormat(f->format), f->sample_rate, 0, nullptr); av_channel_layout_uninit(&from);
        if (e < 0 || swr_init(mixer_) < 0) { swr_free(&mixer_); return; }
        mixFormat_ = f->format; mixRate_ = f->sample_rate; mixLayout_ = f->ch_layout.nb_channels;
    }
    const size_t of = size_t(heardOf_); std::vector<int16_t> out(size_t(swr_get_out_samples(mixer_, f->nb_samples)) * of); uint8_t *to = reinterpret_cast<uint8_t *>(out.data());
    const int n = swr_convert(mixer_, &to, int(out.size() / of), const_cast<const uint8_t **>(f->extended_data), f->nb_samples); if (n <= 0) return;
    const double at = f->best_effort_timestamp == AV_NOPTS_VALUE ? -1 : double(f->best_effort_timestamp) * base - begin_ + shift_;
    std::lock_guard l(m_);
    if (heardAt_ > size_t(kRate) * of) { heard_.erase(heard_.begin(), heard_.begin() + std::ptrdiff_t(heardAt_)); heardAt_ = 0; }
    double end = heardTime_ + double(heardCount()) / kRate; size_t skip = 0;
    if (heard_.size() == heardAt_) { if (at < 0) return; heardTime_ = end = at; }
    else if (at >= 0 && at - end > .04 && at - end < 10) { heard_.resize(heard_.size() + size_t((at - end) * kRate) * of, 0); end = at; }      // a hole in it
    if (end < from_) { skip = std::min(size_t(n), size_t((from_ - end) * kRate)); if (heard_.size() == heardAt_) heardTime_ += double(skip) / kRate; else skip = 0; }
    heard_.insert(heard_.end(), out.begin() + std::ptrdiff_t(skip * of), out.begin() + std::ptrdiff_t(size_t(n) * of));
}

namespace {
struct Feed {                                          // a stream (or a file here) and what FFmpeg makes of it
    AVIOContext *io = nullptr; AVFormatContext *f = nullptr;
    ~Feed() { close(); }
    void close() { avformat_close_input(&f); if (io) { av_freep(&io->buffer); avio_context_free(&io); } }
    bool open(Stream *s, const std::string &path, double at, std::atomic<bool> *stop, std::string &error) {
        close();
        if (s) {
            if (!s->begin(at, error)) return false;
            const auto get = [](void *p, uint8_t *to, int n) { const int r = static_cast<Stream *>(p)->read(to, n); return r > 0 ? r : r == 0 ? AVERROR_EOF : AVERROR(EIO); };
            const auto to = [](void *p, int64_t where, int how) -> int64_t { Stream &n = *static_cast<Stream *>(p); int64_t now = n.position(); const int64_t r = move(now, n.size(), where, how); return r < 0 || (how & AVSEEK_SIZE) ? r : n.seek(now) ? now : AVERROR(EIO); };
            io = avio_alloc_context(static_cast<uint8_t *>(av_malloc(1 << 18)), 1 << 18, 0, s, get, nullptr, s->canSeek() ? +to : nullptr); io->seekable = s->canSeek() ? AVIO_SEEKABLE_NORMAL : 0;
        }
        f = avformat_alloc_context(); f->pb = io; f->interrupt_callback = { [](void *p) { return int(static_cast<std::atomic<bool> *>(p)->load()); }, stop };
        int e = avformat_open_input(&f, s ? nullptr : path.c_str(), nullptr, nullptr); if (e >= 0) e = avformat_find_stream_info(f, nullptr);
        if (e < 0) error = why(e);
        return e >= 0;
    }
};
}  // namespace

void Player::read(Reel reel, std::string path) {
    std::string trouble; Feed film, other; const double start = reel.start; const bool timed = reel.picture && reel.picture->timed(), two = reel.sound != nullptr;
    if (!film.open(reel.picture.get(), path, start, &stop_, trouble) || (two && !other.open(reel.sound.get(), "", start, &stop_, trouble))) { fail(trouble); return; }
    AVFormatContext *f = film.f, *g = two ? other.f : f; int e = 0;                                 // g: where the sound lies
    const int v = av_find_best_stream(f, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0); int a = av_find_best_stream(g, AVMEDIA_TYPE_AUDIO, -1, two ? -1 : v, nullptr, 0);
    const AVCodec *k = v < 0 ? nullptr : avcodec_find_decoder(f->streams[v]->codecpar->codec_id);
    if (!k) { fail(v < 0 ? "there is no picture in it" : std::string("no decoder for ") + avcodec_get_name(f->streams[v]->codecpar->codec_id)); return; }
    AVStream *vs = f->streams[v]; begin_ = f->start_time == AV_NOPTS_VALUE ? 0 : std::max(0., timed ? 0. : double(f->start_time) / AV_TIME_BASE);      // (below 0: only the sound's run-up)

    // a film in parts begins where its list says; a broadcast's sound that lies apart has times that count from somewhere else when nothing says from where
    const auto starts = [](const AVFormatContext *x) { return x->start_time == AV_NOPTS_VALUE ? 0 : double(x->start_time) / AV_TIME_BASE; }; if (timed && reel.picture->lies() >= 0) begin_ = starts(f) - reel.picture->lies();
    const auto place = [&] {
        shift_ = 0; if (!two || a < 0) return;
        const double own = starts(g), round = double(1ll << 33) / 90000, stamp = reel.sound->stamp(), lies = reel.sound->lies(); if (timed && lies < 0) return;
        shift_ = (stamp >= 0 ? stamp : own) - own; double off = own + shift_ - begin_ - std::max(0., lies); const double turns = std::round(off / round); shift_ -= turns * round; off -= turns * round;
        if (std::fabs(off) > (timed ? 1 : 30)) { shift_ -= off; off = 0; }
        if (!timed) logLine("film: the sound lies apart, %.3f s from the picture", off);
    };
    place();
    videoBase_ = av_q2d(vs->time_base); if (reel.duration <= 0) duration_ = f->duration == AV_NOPTS_VALUE ? 0 : double(f->duration) / AV_TIME_BASE;
    // (VP9 has no word for its curve: ten bits with the wide colours are HDR10, unless the file says something else)
    if (AVCodecParameters *p = vs->codecpar; p->color_trc == AVCOL_TRC_UNSPECIFIED && (p->color_space == AVCOL_SPC_BT2020_NCL || p->color_primaries == AVCOL_PRI_BT2020)) if (const AVPixFmtDescriptor *d = av_pix_fmt_desc_get(AVPixelFormat(p->format)); d && d->comp[0].depth > 8) p->color_trc = AVCOL_TRC_SMPTE2084;
    video_ = avcodec_alloc_context3(k); avcodec_parameters_to_context(video_, vs->codecpar); video_->pkt_timebase = vs->time_base; video_->thread_count = std::thread::hardware_concurrency() < 4 ? 8 : std::min(int(std::thread::hardware_concurrency()) - 2, 10); video_->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
    if (room && !ChipDecoder::given()) { std::string no; auto chip = std::make_shared<ChipDecoder>(); if (chip->open(vs->codecpar, *room, no)) { std::lock_guard l(m_); chip_ = chip; } else logLine("film: not on the chip: %s", no.c_str()); }
    if (!chip_ && (e = avcodec_open2(video_, k, nullptr)) < 0) { fail(why(e)); return; }
    std::vector<std::unique_ptr<Subtitles>> text(f->nb_streams); std::vector<int> textAt(f->nb_streams, -1);
    { std::lock_guard l(m_);
      const AVCodecParameters *p = vs->codecpar; const AVRational r = av_guess_frame_rate(f, vs, nullptr), sar = av_guess_sample_aspect_ratio(f, vs, nullptr);
      info_ = { p->width, p->height, r.den ? av_q2d(r) : 0, double(p->width) / std::max(1, p->height) * (sar.num > 0 && sar.den > 0 ? av_q2d(sar) : 1), avcodec_get_name(p->codec_id), "", p->color_trc == AVCOL_TRC_SMPTE2084 || p->color_trc == AVCOL_TRC_ARIB_STD_B67, chip_ != nullptr };
      for (unsigned i = 0; i < f->nb_streams; ++i) {
          AVStream *s = f->streams[i]; s->discard = int(i) == v || (s->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) ? AVDISCARD_DEFAULT : AVDISCARD_ALL;
          if (s->codecpar->codec_type == AVMEDIA_TYPE_AUDIO && avcodec_find_decoder(s->codecpar->codec_id)) { if (int(i) == a) sound_ = int(soundStreams_.size()); soundStreams_.push_back(int(i)); soundNames_.push_back(nameOf(s, true)); }
          const AVCodecDescriptor *d = avcodec_descriptor_get(s->codecpar->codec_id);
          if (s->codecpar->codec_type == AVMEDIA_TYPE_SUBTITLE && d && (d->props & AV_CODEC_PROP_TEXT_SUB)) { text[i] = std::make_unique<Subtitles>(s); if (text[i]->c) { f->streams[i]->discard = AVDISCARD_DEFAULT; textAt[i] = int(words_.size()); words_.push_back({ nameOf(s, false), int(i), {} }); if (s->disposition & AV_DISPOSITION_FORCED) subtitle_ = textAt[i]; } }
      }
      if (two && a >= 0) { soundStreams_.push_back(a); soundNames_.push_back(nameOf(g->streams[a], true)); }
      if (sound_ < int(soundNames_.size())) info_.sound = soundNames_[size_t(sound_)]; }
    silent_ = !sounding(g, a); logLine("film: %s %dx%d%s, %.3f pictures a second, sound: %s", info_.video.c_str(), info_.width, info_.height, info_.hdr ? " HDR" : "", info_.rate, silent_ ? "none" : info_.sound.c_str());
    if (start > 0) { if (timed) { from_ = start; read_ = start; } else seekTo_ = start; }
    decoding_ = true; decoder_ = std::thread([this] { decode(); }); state_ = State::Playing;

    AVPacket *p = av_packet_alloc(); AVFrame *heard = av_frame_alloc(); bool end = false, soundEnd = !two || a < 0; double soundAt = start;
    while (!stop_) {
        double to = -1; bool listen = false;           // listen: the sound's own stream is next
        { std::unique_lock l(m_);
          // enough is read when there are seconds of both; a film whose sound lies far from its picture may take more
          cv_.wait(l, [&] {
              if (stop_ || seekTo_ >= 0) return true;
              const double sound = double(heardCount()) / kRate; const bool pictures = pieces_.size() > 8 && read_ - clock_ > kAhead;
              if (two) { const bool see = !end && bytes_ < kBytes && !pictures, hearing = !soundEnd && !silent_ && sound <= kSoundAhead; listen = hearing && (!see || soundAt <= read_); return see || hearing; }
              return !end && bytes_ < kBytes && !(pictures && (silent_ || sound > kSoundAhead));
          });
          if (stop_) break;
          if (seekTo_ >= 0) { to = seekTo_; clear(); from_ = to; end = false; soundEnd = !two || a < 0; soundAt = to; } }
        if (to >= 0) {
            if (const int w = wantedSound_.exchange(-1); w >= 0) { a = soundStreams_[size_t(w)]; sound_ = w; silent_ = !sounding(g, a); }
            const auto go = [&](Feed &x, Stream *s) {
                if (s && s->timed()) return x.open(s, "", to, &stop_, trouble) ? 0 : AVERROR(EIO);
                const double back = std::strcmp(x.f->iformat->name, "mpegts") == 0 ? 4 : 0;      // (a broadcast has no list of its key pictures: far enough back that one comes before)
                return back > 0 && to <= back ? av_seek_frame(x.f, -1, 0, AVSEEK_FLAG_BYTE) : av_seek_frame(x.f, -1, int64_t((std::max(0., to - back) + begin_) * AV_TIME_BASE), AVSEEK_FLAG_BACKWARD);
            };
            e = go(film, reel.picture.get()); if (two && go(other, reel.sound.get()) < 0) soundEnd = true;
            f = film.f; g = two ? other.f : f; if (!f || (two && !g)) { if (!stop_ && seekTo_ == to) fail(trouble); if (stop_) break; if (seekTo_ == to) break; continue; }
            place();
            if (e < 0) logLine("film: no way to %.0f s: %s", to, why(e).c_str());
            if (speaker_) avcodec_flush_buffers(speaker_);
            { std::lock_guard l(m_); clock_ = to; read_ = to; if (e < 0) from_ = 0; if (seekTo_ == to) seekTo_ = -1; state_ = State::Playing; } cv_.notify_all(); continue;     // (another one may have come meanwhile)
        }
        e = av_read_frame(listen ? g : f, p);
        if (e < 0) {
            if (e != AVERROR_EOF && !stop_ && seekTo_ < 0) logLine("film: reading ended: %s", why(e).c_str());
            const AVIOContext *io = (listen ? g : f)->pb; if ((e == AVERROR(EIO) || (io && io->error == AVERROR(EIO))) && reel.picture && !stop_ && seekTo_ < 0) { fail("it stopped coming"); break; }      // (not its end)
            std::lock_guard l(m_); if (listen) soundEnd = true; else end = true;
            if (seekTo_ < 0) { if (!listen) pieces_.push_back({ nullptr, serial_ }); allRead_ = end && soundEnd; } cv_.notify_all(); continue;
        }
        if (listen) {
            if (p->stream_index == a && speaker_) { const double base = av_q2d(g->streams[a]->time_base); if (p->pts != AV_NOPTS_VALUE) soundAt = double(p->pts) * base - begin_ + shift_; if (avcodec_send_packet(speaker_, p) >= 0) while (avcodec_receive_frame(speaker_, heard) >= 0) hear(heard, base); }
            av_packet_unref(p); continue;
        }
        const int s = p->stream_index; const AVStream *stream = f->streams[s];
        if (s == v) {
            std::lock_guard l(m_); const int64_t t = p->dts != AV_NOPTS_VALUE ? p->dts : p->pts; if (t != AV_NOPTS_VALUE) read_ = double(t) * videoBase_ - begin_;
            bytes_ += size_t(p->size); AVPacket *keep = av_packet_alloc(); av_packet_move_ref(keep, p); pieces_.push_back({ keep, serial_ }); cv_.notify_all(); continue;
        }
        if (!two && s == a && speaker_) { if (avcodec_send_packet(speaker_, p) >= 0) while (avcodec_receive_frame(speaker_, heard) >= 0) hear(heard, av_q2d(stream->time_base)); }
        else if (textAt[size_t(s)] >= 0) {
            Line n{}; if (text[size_t(s)]->line(p, stream, begin_, n.from, n.to, n.text)) { std::lock_guard l(m_); auto &w = words_[size_t(textAt[size_t(s)])].lines; const auto i = std::lower_bound(w.begin(), w.end(), n.from, [](const Line &x, double t) { return x.from < t; }); if (i == w.end() || i->from != n.from || i->text != n.text) w.insert(i, n); }
        }
        av_packet_unref(p);
    }
    av_packet_free(&p); av_frame_free(&heard);
}

void Player::software(const std::string &w) {
    logLine("film: FFmpeg goes on: %s", w.c_str()); const int e = avcodec_open2(video_, video_->codec, nullptr); if (e < 0) { fail(why(e)); return; }
    std::lock_guard l(m_); chip_.reset(); info_.chip = false; if (seekTo_ < 0) seekTo_ = clock_.load(); cv_.notify_all();       // (from the key picture before it)
}

namespace {
// Colours the graphics chip is not given as they are (RGB, palettes, grey, packed YUV) are made into plain YUV first. Only old and rare kinds have them
struct Plain {
    SwsContext *c = nullptr; ~Plain() { sws_freeContext(c); }
    static bool is(int format) { const AVPixFmtDescriptor *k = av_pix_fmt_desc_get(AVPixelFormat(format)); return !k || (k->flags & AV_PIX_FMT_FLAG_HWACCEL) || ((k->flags & AV_PIX_FMT_FLAG_PLANAR) && !(k->flags & (AV_PIX_FMT_FLAG_RGB | AV_PIX_FMT_FLAG_BE | AV_PIX_FMT_FLAG_FLOAT)) && k->nb_components >= 3); }
    void make(AVFrame *f) {
        if (is(f->format)) return;
        const AVPixFmtDescriptor *k = av_pix_fmt_desc_get(AVPixelFormat(f->format)); const bool deep = k->comp[0].depth > 8; AVFrame *to = av_frame_alloc(); to->format = deep ? AV_PIX_FMT_YUV444P10LE : AV_PIX_FMT_YUV444P; to->width = f->width; to->height = f->height;
        c = sws_getCachedContext(c, f->width, f->height, AVPixelFormat(f->format), f->width, f->height, AVPixelFormat(to->format), SWS_BILINEAR | SWS_ACCURATE_RND, nullptr, nullptr, nullptr);
        if (c) { const int *own = sws_getCoefficients(f->height < 720 ? SWS_CS_ITU601 : SWS_CS_ITU709); sws_setColorspaceDetails(c, own, f->color_range == AVCOL_RANGE_JPEG, own, 0, 0, 1 << 16, 1 << 16); }
        if (c && av_frame_get_buffer(to, 0) >= 0 && sws_scale(c, f->data, f->linesize, 0, f->height, to->data, to->linesize) > 0) { av_frame_copy_props(to, f); to->color_range = AVCOL_RANGE_MPEG; to->colorspace = AVCOL_SPC_UNSPECIFIED; av_frame_unref(f); av_frame_move_ref(f, to); }
        av_frame_free(&to);
    }
};
}  // namespace
void Player::decode() {
    Plain plain; double steady = -1;
    AVFrame *f = av_frame_alloc(); int serial = 0; bool ended = false, skip = false; int bad = 0; const std::shared_ptr<ChipDecoder> chip = chip_;       // skip: what comes belongs to the chip still
    while (!stop_) {
        Piece piece{};
        { std::unique_lock l(m_); cv_.wait(l, [&] { return stop_ || !pieces_.empty() || serial != serial_; }); if (stop_) break;
          if (serial != serial_) { serial = serial_; l.unlock(); ended = skip = false; steady = -1; if (!chip_) avcodec_flush_buffers(video_); else if (!chip->again()) { if (chip->left()) return; software("the chip did not start again"); skip = true; } continue; }
          piece = pieces_.front(); pieces_.pop_front(); if (piece.packet) bytes_ -= size_t(piece.packet->size); }
        cv_.notify_all();
        if (skip) { av_packet_free(&piece.packet); continue; }
        const int e = chip_ ? chip->send(piece.packet) : avcodec_send_packet(video_, piece.packet); if (chip && chip->left()) return;
        if (chip_ && e < 0) { av_packet_free(&piece.packet); software("the chip cannot decode this"); skip = true; continue; }
        ended = !piece.packet; av_packet_free(&piece.packet);
        if (e < 0 && e != AVERROR_EOF && ++bad <= 5) logLine("film: a picture could not be read: %s", why(e).c_str());
        while ((chip_ ? chip->receive(f) : avcodec_receive_frame(video_, f)) >= 0) {
            double at = f->best_effort_timestamp == AV_NOPTS_VALUE ? -1 : double(f->best_effort_timestamp) * videoBase_ - begin_; if (!chip_) plain.make(f);
            std::unique_lock l(m_); cv_.wait(l, [&] { return stop_ || serial != serial_ || shown_.size() < kPictures; });
            if (stop_ || serial != serial_) { av_frame_unref(f); break; }
            // (many files round their times to whole milliseconds: at a steady rate they are put right again)
            if (info_.rate > 0 && at >= 0) { if (const double next = steady + 1 / info_.rate; steady >= 0 && std::fabs(at - next) < .0012) at = next + (at - next) * .02; steady = at; }
            const double step = info_.rate > 0 ? 1 / info_.rate : .04, when = at >= 0 ? at : shown_.empty() ? from_ : shown_.back().at + step;
            if (when + step * .5 < from_) { av_frame_unref(f); continue; }              // (on the way to where it was asked to go)
            AVFrame *keep = av_frame_alloc(); av_frame_move_ref(keep, f); if (counted_ != serial) { counted_ = serial; ++numbered_; }     // (nothing lies between this one and the one before the seek)
            shown_.push_back({ keep, when, ++numbered_, serial });
        }
        if (chip && chip->left()) return;
        if (ended) { std::lock_guard l(m_); if (serial == serial_) videoEnd_ = true; }
    }
    av_frame_free(&f); decoding_ = false;
}

double Player::pace(double t, double dt, double refresh) {
    const double each = speed_ / refresh, step = info_.rate > 0 ? 1 / info_.rate : 0, times = std::round(step / each); const bool even = times >= 1 && std::fabs(step / each - times) < .04 && !shown_.empty(); const double unit = even ? step / times : each;
    if (!paced_ || std::fabs(t - seen_) > 4 * unit) { paced_ = true; seen_ = t; }
    else { seen_ += std::max(1., std::round(dt * refresh)) * unit; if (std::fabs(t - seen_) > 1.1 * unit) { seen_ += std::copysign(unit, t - seen_); ++moved_; } }
    if (even) { const double first = shown_.front().at; seen_ = first + (std::floor((seen_ - first) / unit) + .5) * unit; }      // (in the middle of a refresh's time: no rounding tips it over)
    return seen_;
}
bool Player::moment(double dt, Moment &out, double refresh) {
    std::unique_lock l(m_); const State s = state_; if (s != State::Playing && s != State::Ended) return false;
    // after a seek the old picture stays until the first new one is there
    for (size_t i = shown_.size(); i-- > 1;) if (shown_[i].serial != serial_) { av_frame_free(&shown_[i].frame); shown_.erase(shown_.begin() + std::ptrdiff_t(i)); }
    const bool stale = !shown_.empty() && shown_.front().serial != serial_; const size_t old = stale ? 1 : 0, ready = shown_.size() - old; const double sound = double(heardCount()) / kRate;
    if (seekTo_ >= 0 || !rolling_) {
        const bool go = seekTo_ < 0 && ((ready >= std::min<size_t>(3, kPictures - 1 - old) && (silent_ || sound > .15 || allRead_)) || (videoEnd_ && allRead_));
        waiting_ = !go; if (go && !rolling_) { rolling_ = true; if (ready) clock_ = std::max(shown_[old].at, from_); }
        if (go && stale && ready) { av_frame_free(&shown_.front().frame); shown_.pop_front(); }
        paced_ = false; if (!go) { l.unlock(); cv_.notify_all(); l.lock(); if (shown_.empty()) return false; out = { shown_.front().frame, nullptr, shown_.front().number, 0, 0 }; return true; }
    }
    double see = refresh > 0 && paced_ ? seen_ : clock_.load();
    if (!paused_ && s == State::Playing) {
        double t = clock_ + dt * speed_; const double heard = heardTime_ - (2 * 256. + ready_ * speed_) / kRate;
        if (!silent_ && heard_.size() > heardAt_ && heardOn_) { const double off = heard - t; t += std::fabs(off) > .2 ? off : std::fabs(off) > .015 ? off * .03 : off * .002; }
        const double last = shown_.empty() ? t : shown_.back().at;
        if (shown_.size() < 2 && !videoEnd_ && t > last + .1) { t = last; rolling_ = false; waiting_ = true; }     // the network is too slow: wait for more
        clock_ = t; see = refresh > 0 ? pace(t, dt, refresh) : t;
        if (videoEnd_ && shown_.size() < 2 && t > last + .1 && (silent_ || heard_.size() == heardAt_)) state_ = State::Ended;
    }
    while (shown_.size() > 1 && shown_[1].at <= see) { av_frame_free(&shown_.front().frame); shown_.pop_front(); }
    if (shown_.empty()) return false;
    out = { shown_[0].frame, nullptr, shown_[0].number, 0, 0 };
    if (shown_.size() > 1 && shown_[1].number == shown_[0].number + 1) { const double step = shown_[1].at - shown_[0].at; if (step > .004 && step < .11) { out.to = shown_[1].frame; out.step = step; out.part = std::clamp((see - shown_[0].at) / step, 0., 1.); } }
    l.unlock(); cv_.notify_all(); return true;
}

int Player::mix(int16_t *to, int count, int channels, bool head) {
    std::unique_lock l(m_); heardOn_ = state_ == State::Playing && rolling_ && !paused_ && !silent_; sounding_ = heardOn_ && !waiting_; if (!heardOn_) return 0;
    const size_t of = size_t(heardOf_); size_t have = heardCount(); const double off = heardTime_ - clock_;
    if (off < -.2 && have) { const size_t skip = std::min(have, size_t(-off * kRate)); heardAt_ += skip * of; heardTime_ += double(skip) / kRate; have -= skip; }    // it is behind (after a pause in the network)
    else if (off > .2) return 0;                       // it is not its time yet
    int made;
    if (const double speed = speed_; std::fabs(speed - 1) > .01) {
        stretched_.resize(size_t(count) * of); size_t n = 0; const size_t used = stretch_.pull(heard_.data() + heardAt_, have, of, speed, stretched_.data(), size_t(count), n);
        speakers(stretched_.data(), int(n), heardOf_, to, channels, head ? &head_ : nullptr); heardAt_ += used * of; heardTime_ += double(used) / kRate; made = int(n);
    } else { made = int(std::min(have, size_t(count))); speakers(heard_.data() + heardAt_, made, heardOf_, to, channels, head ? &head_ : nullptr); heardAt_ += size_t(made) * of; heardTime_ += double(made) / kRate; }
    ready_ += made; block_[put_ % kBlocks].epoch = epoch_; l.unlock(); cv_.notify_all(); return made;
}
void Player::pump() {
    while (!stop_) {
        const unsigned at = put_; int made = 0; Block &b = block_[at % kBlocks];
        if (at - got_.load(std::memory_order_acquire) < unsigned(kReady)) { b.channels = channels_; std::memset(b.s, 0, sizeof(b.s)); made = b.count = mix(b.s, kBlock, b.channels, forHead_); if (made) put_.store(at + 1, std::memory_order_release); }
        if (!made) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}
void Player::audio(int16_t *to, int count, int channels, bool head) {      // no lock in here: this one must never wait
    channels_ = channels; forHead_ = head; int n = 0;
    while (n < count) {
        const unsigned at = got_; if (at == put_.load(std::memory_order_acquire)) break;
        const Block &b = block_[at % kBlocks]; const int left = b.count - blockAt_;
        if (b.epoch == epoch_ && b.channels == channels && left > 0) {
            const int k = std::min(left, count - n);
            for (int i = 0; i < k; ++i) { const float up = rise_ < 96 ? float(rise_++) / 96 : 1; for (int c = 0; c < channels; ++c) { const int16_t v = b.s[(blockAt_ + i) * channels + c]; int16_t &x = to[(n + i) * channels + c]; x = int16_t(std::clamp(int(x) + int(float(v) * up), -32768, 32767)); last_[c] = v; } }
            n += k; blockAt_ += k; ready_ -= k; if (blockAt_ < b.count) break; blockAt_ = 0; got_.store(at + 1, std::memory_order_release);
        } else { ready_ -= std::max(0, left); blockAt_ = 0; got_.store(at + 1, std::memory_order_release); }
    }
    // it stops here: it dies away and comes back softly, as a sudden edge is heard as a crack
    if (n < count) { if (heardLast_) { if (sounding_ && epoch_ == heardEpoch_) ++dry_; for (int i = n; i < count; ++i) for (int c = 0; c < channels; ++c) { int16_t &x = to[i * channels + c]; x = int16_t(std::clamp(int(x) + int(float(last_[c]) * std::exp(-float(i - n) / 24)), -32768, 32767)); } } rise_ = 0; }
    heardLast_ = n == count; if (n) heardEpoch_ = epoch_;
}

// ---- subtitles

void Player::addSubtitle(const std::string &name, const std::string &file) {
    Bytes b{ reinterpret_cast<const uint8_t *>(file.data()), int64_t(file.size()), 0 }; AVFormatContext *f = avformat_alloc_context();
    AVIOContext *io = avio_alloc_context(static_cast<uint8_t *>(av_malloc(1 << 14)), 1 << 14, 0, &b, [](void *p, uint8_t *to, int n) { Bytes &x = *static_cast<Bytes *>(p); const int k = int(std::min<int64_t>(n, x.size - x.at)); if (k <= 0) return AVERROR_EOF; std::memcpy(to, x.data + x.at, size_t(k)); x.at += k; return k; }, nullptr, [](void *p, int64_t to, int how) { Bytes &x = *static_cast<Bytes *>(p); return move(x.at, x.size, to, how); });
    f->pb = io; Words w{ name.empty() ? "SRT" : name, -1, {} };
    if (avformat_open_input(&f, nullptr, nullptr, nullptr) >= 0) {
        if (f->nb_streams) { Subtitles s(f->streams[0]); AVPacket *p = av_packet_alloc(); while (av_read_frame(f, p) >= 0) { Line n{}; if (p->stream_index == 0 && s.line(p, f->streams[0], 0, n.from, n.to, n.text)) w.lines.push_back(n); av_packet_unref(p); } av_packet_free(&p); }
        avformat_close_input(&f);
    }
    av_freep(&io->buffer); avio_context_free(&io); if (w.lines.empty()) return;
    std::stable_sort(w.lines.begin(), w.lines.end(), [](const Line &x, const Line &y) { return x.from < y.from; });
    std::lock_guard l(m_); if (state_ != State::Closed) words_.push_back(std::move(w));
}
std::string Player::line() {
    std::lock_guard l(m_); const int i = subtitle_; if (i < 0 || i >= int(words_.size())) return {};
    std::string out; const double t = clock_; const auto &w = words_[size_t(i)].lines; auto at = std::upper_bound(w.begin(), w.end(), t, [](double x, const Line &y) { return x < y.from; });
    for (int back = 0; at != w.begin() && back < 12; ++back) { --at; if (t < at->to) out = at->text + (out.empty() ? "" : "\n" + out); }
    return out;
}

}  // namespace vey
