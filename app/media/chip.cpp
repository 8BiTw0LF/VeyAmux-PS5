#include "chip.h"

#include <algorithm>
#include <chrono>
#include <cstring>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavcodec/bsf.h>
}
#include "../retro.h"

namespace vey {

// ---- the film's own bytes

namespace stream {
namespace {
struct Bits {                                          // reads a NAL unit's fields, past the bytes that only keep it from looking like a start code
    const uint8_t *p; size_t n, at = 0; int bit = 0, zeros = 0;
    unsigned one() {
        if (at < n && !bit && zeros >= 2 && p[at] == 3) { ++at; zeros = 0; }
        if (at >= n) return 0;
        const unsigned v = p[at] >> (7 - bit) & 1; if (++bit == 8) { zeros = p[at] ? 0 : zeros + 1; bit = 0; ++at; }
        return v;
    }
    unsigned take(int k) { unsigned v = 0; while (k-- > 0) v = v << 1 | one(); return v; }
    unsigned golomb() { int z = 0; while (z < 31 && at < n && !one()) ++z; return (1u << z) - 1 + take(z); }
};
struct Unit { size_t from, body, to; uint32_t key; };  // from: its start code, body: after it; key: which parameter set (0: none)
std::vector<Unit> units(const uint8_t *a, size_t size) {
    std::vector<Unit> u;
    for (size_t i = 0; i + 3 <= size;) {
        const void *z = std::memchr(a + i, 0, size - i); if (!z) break;
        i = size_t(static_cast<const uint8_t *>(z) - a); if (i + 3 > size) break;
        if (a[i + 1] || a[i + 2] != 1) { ++i; continue; }
        const size_t from = i && !a[i - 1] ? i - 1 : i; if (!u.empty()) u.back().to = std::max(u.back().body, from);
        u.push_back({ from, i + 3, size, 0 }); i += 3;
    }
    return u;
}
uint32_t setKey(int kind, const uint8_t *p, size_t n) {      // p: after the two bytes of the header
    Bits b{ p, n }; unsigned id;
    if (kind == 32) id = b.take(4); else if (kind == 34) id = b.golomb();
    else {
        b.take(4); const unsigned layers = b.take(3); b.take(1); for (int i = 0; i < 3; ++i) b.take(32);
        bool profile[8] = {}, level[8] = {}; for (unsigned i = 0; i < layers; ++i) { profile[i] = b.take(1); level[i] = b.take(1); }
        if (layers) for (unsigned i = layers; i < 8; ++i) b.take(2);
        for (unsigned i = 0; i < layers; ++i) { if (profile[i]) { b.take(32); b.take(32); b.take(24); } if (level[i]) b.take(8); }
        id = b.golomb();
    }
    return 1u << 31 | unsigned(kind) << 20 | (id & 0xffff);
}
}  // namespace

int hevcKind(const uint8_t *a, size_t size) { for (const Unit &u : units(a, size)) if (u.body < size) if (const int k = a[u.body] >> 1 & 63; k < 32) return k; return -1; }
void hevcClean(const uint8_t *a, size_t size, std::vector<uint8_t> &out) {
    out.clear(); std::vector<Unit> u = units(a, size); if (u.empty()) { out.assign(a, a + size); return; }
    for (Unit &x : u) if (x.body + 2 < x.to) if (const int k = a[x.body] >> 1 & 63; k >= 32 && k <= 34) x.key = setKey(k, a + x.body + 2, x.to - x.body - 2) | unsigned((a[x.body] & 1) << 5 | a[x.body + 1] >> 3) << 26;
    for (size_t i = 0; i < u.size(); ++i) {
        if (u[i].body >= u[i].to || (a[u[i].body] >> 1 & 63) >= 48) continue;
        if (u[i].key && std::any_of(u.begin() + std::ptrdiff_t(i) + 1, u.end(), [&](const Unit &x) { return x.key == u[i].key; })) continue;
        out.insert(out.end(), a + u[i].from, a + u[i].to);
    }
}
bool begins(bool hevc, bool key, const uint8_t *a, size_t size, const std::vector<uint8_t> &sets, std::vector<uint8_t> &out) {
    bool own = false; size_t at = 0; const std::vector<Unit> u = units(a, size);
    for (const Unit &x : u) if (x.body < size) { const int k = hevc ? a[x.body] >> 1 & 63 : a[x.body] & 31; own = own || k == (hevc ? 33 : 7); key = key || (hevc ? k >= 16 && k <= 23 : k == 5); if (&x == &u[0] && k == (hevc ? 35 : 9)) at = x.to; }     // (its beginning is marked first, if at all)
    if (!own && (!key || sets.empty())) return false;
    out.assign(a, a + size); if (!own) out.insert(out.begin() + std::ptrdiff_t(at), sets.begin(), sets.end());
    return true;
}
bool vp9Shown(const uint8_t *f, size_t size) {
    Bits b{ f, size }; b.zeros = -1 << 30; if (b.take(2) != 2) return true;
    const unsigned profile = b.one() | b.one() << 1; if (profile == 3) b.one();
    if (b.one()) return true;                          // (one that is there already is shown)
    b.one(); return b.one();
}
}  // namespace stream

namespace { std::atomic<bool> gone{ false }; int64_t now() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count() + 1; } }
bool ChipDecoder::given() { return gone; }

struct ChipDecoder::Slots { std::atomic<bool> held[kSlots] = {}; bool marked[kSlots] = {}; uint8_t *at[kSlots] = {}; size_t bytes = 0; int next = 0; };

#if defined(PS5_HOST_REFERENCE) && !defined(VEY_CHIP)

struct ChipDecoder::Console {};
ChipDecoder::ChipDecoder() = default; ChipDecoder::~ChipDecoder() = default;
bool ChipDecoder::open(const AVCodecParameters *, ChipRoom &, std::string &error, bool) { error = "this is no console"; return false; }
void ChipDecoder::close() {} int ChipDecoder::send(const AVPacket *) { return AVERROR(EINVAL); } int ChipDecoder::receive(AVFrame *) { return AVERROR(EAGAIN); }
bool ChipDecoder::again() { return false; } bool ChipDecoder::stuck() const { return false; } void ChipDecoder::leave() {}

#else

// ---- the decoder's library, as ProsperoLight and EVO Player use it
#include "chip_ps5.h"

namespace {
size_t round16k(size_t n) { return (n + 0x3fff) & ~size_t(0x3fff); }
// out of the processor's cache: the chip reads and writes the memory itself
void past(const void *from, size_t bytes) {
    const uintptr_t end = reinterpret_cast<uintptr_t>(from) + bytes; for (uintptr_t line = reinterpret_cast<uintptr_t>(from) & ~uintptr_t(63); line < end; line += 64) __builtin_ia32_clflush(reinterpret_cast<const void *>(line));
    __builtin_ia32_mfence();
}
struct Direct {
    void *at = nullptr; int64_t start = -1; size_t size = 0;
    int make(size_t bytes) { size = round16k(bytes); int e = sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), size, 0x4000, 12, &start); if (e) { start = -1; return e; } return sceKernelMapDirectMemory(&at, size, 0x33, 0, start, 0x4000); }
    void free() { if (at) sceKernelMunmap(at, size); if (start >= 0) sceKernelReleaseDirectMemory(start, size); at = nullptr; start = -1; size = 0; }
};
}

struct ChipDecoder::Console {
    void *queue = nullptr, *decoder = nullptr, *cpu = nullptr; size_t cpuSize = 0;  Direct compute, gpu, both, input; DecoderConfig config{}; DecoderMemory memory{};
};

ChipDecoder::ChipDecoder() = default;
ChipDecoder::~ChipDecoder() { close(); }
template <class F> int ChipDecoder::call(F f) { since_ = now(); const int e = f(); since_ = 0; return e; }
bool ChipDecoder::stuck() const { const int64_t s = since_; return s && now() - s > 3000; }
void ChipDecoder::leave() { left_ = true; gone = true; logLine("film: the video decoder stopped answering; it is not used again until VeyAmux is started anew"); }

bool ChipDecoder::filter() {
    av_bsf_free(&filter_); if (!filterName_) return true;
    const AVBitStreamFilter *f = av_bsf_get_by_name(filterName_); if (!f || av_bsf_alloc(f, &filter_) < 0 || avcodec_parameters_copy(filter_->par_in, p_) < 0 || av_bsf_init(filter_) < 0) return false;
    if (!vp9_ && filter_->par_out->extradata) sets_.assign(filter_->par_out->extradata, filter_->par_out->extradata + filter_->par_out->extradata_size);
    return true;
}

bool ChipDecoder::open(const AVCodecParameters *p, ChipRoom &room, std::string &error, bool live) {
    close(); live_ = live; if (gone) { error = "given up earlier"; return false; }
    const bool h264 = p->codec_id == AV_CODEC_ID_H264; hevc_ = p->codec_id == AV_CODEC_ID_HEVC; vp9_ = p->codec_id == AV_CODEC_ID_VP9;
    deep_ = p->format == AV_PIX_FMT_YUV420P10LE; const bool plain = p->format == AV_PIX_FMT_YUV420P || p->format == AV_PIX_FMT_YUVJ420P;
    if (!(h264 || hevc_ || vp9_) || !(plain || (deep_ && !h264))) { error = "a kind it does not know"; return false; }
    if (p->field_order != AV_FIELD_UNKNOWN && p->field_order != AV_FIELD_PROGRESSIVE) { error = "made of half pictures"; return false; }
    // room for the coded picture, which can be padded to 64
    const auto pad = [](int v) { return (v + 63) & ~63; }; const int w = pad(p->width), h = std::min(pad(p->height), p->height > 2176 ? 1 << 16 : p->height > 1088 ? 2176 : 1088); if (p->width < 128 || p->height < 128 || w > 3840 || h > 2176 || p->width > w || p->height > h) { error = "a size it does not take"; return false; }
    const bool large = w > 1920 || h > 1088; c_ = std::make_unique<Console>(); Console &c = *c_; const char *step = "module";
    const auto fail = [&](int e) { char t[96]; std::snprintf(t, sizeof(t), "%s: %08x", step, unsigned(e)); error = t; close(); return false; };
    if (const int e = sceSysmoduleLoadModule(207); e != 0 && e != int(0x80020063)) return fail(e);
    ComputeMemory cm{}; cm.size = sizeof(cm); step = "compute memory"; if (const int e = sceVideodec2QueryComputeMemoryInfo(&cm)) return fail(e);
    if (const int e = c.compute.make(cm.bytes)) return fail(e);
    cm.at = c.compute.at; cm.bytes = c.compute.size; ComputeConfig cc{}; cc.size = sizeof(cc); step = "compute queue"; if (const int e = sceVideodec2AllocateComputeQueue(&cc, &cm, &c.queue); e || !c.queue) return fail(e);
    DecoderConfig &d = c.config; d = {}; d.size = sizeof(d); d.resource = 1; d.codec = h264 ? 1 : hevc_ ? 974921 : 2382845; d.profile = h264 ? 100 : hevc_ ? (deep_ ? 2 : 1) : deep_ ? 2 : 0;
    d.level = h264 ? (large ? 52 : 51) : hevc_ ? (large ? 153 : 123) : large ? 51 : 41; d.width = w; d.height = h; d.pictures = -1; d.depth = 4; d.queue = uint64_t(c.queue); d.affinity = 0x3f; d.priority = 700; d.progressive = 1;
    DecoderMemory &m = c.memory; int e = 0;
    // four pictures at a time when there is memory for it, else one. VP9 only one: at four, pictures come out that were made from the wrong ones (PStube
    // measured it in 4K; here it was seen in ordinary videos)
    for (const uint32_t depth : { 4u, 1u }) {
        if ((live || vp9_) && depth > 1) continue;     // (live: each at a time is a picture later)
        d.depth = depth; m = {}; m.size = sizeof(m); step = "decoder memory"; if ((e = sceVideodec2QueryDecoderMemoryInfo(&d, &m))) continue;
        c.cpuSize = round16k(m.cpuBytes); step = "processor memory"; if ((e = sceKernelMapNamedFlexibleMemory(&m.cpu, c.cpuSize, 3, 0, "VeyAmuxFilm"))) { m.cpu = nullptr; continue; }
        c.cpu = m.cpu; break;
    }
    if (e) return fail(e);
    step = "picture memory"; if ((e = c.gpu.make(m.gpuBytes))) return fail(e);
    m.gpu = c.gpu.at; m.gpuBytes = c.gpu.size; if (m.bothBytes) { if ((e = c.both.make(m.bothBytes))) return fail(e); m.both = c.both.at; m.bothBytes = c.both.size; }
    if ((e = c.input.make(kInput * kInputs))) return fail(e);
    slots_ = std::make_shared<Slots>(); slots_->bytes = round16k(m.frameBytes); if (!m.frameBytes || !room.make(slots_->bytes, kSlots, slots_->at)) return fail(-1);
    if (m.frameAlign) for (const uint8_t *a : slots_->at) if (reinterpret_cast<uintptr_t>(a) % m.frameAlign) { step = "picture alignment"; return fail(-1); }
    for (const uint8_t *a : slots_->at) past(a, slots_->bytes);      // (what the processor still holds of it would be written over a picture later)
    step = "decoder"; { DecoderMemory copy = m; if ((e = call([&] { return sceVideodec2CreateDecoder(&d, &copy, &c.decoder); })) || !c.decoder) return fail(e); }
    step = "reset"; if ((e = call([&] { return sceVideodec2Reset(c.decoder); }))) return fail(e);
    p_ = avcodec_parameters_alloc(); in_ = av_packet_alloc(); out_ = av_packet_alloc(); avcodec_parameters_copy(p_, p);
    // (.mp4 and .mkv keep the lengths of the parts instead of start codes, and the parameter sets apart: the decoder wants them as broadcast)
    const bool packed = p->extradata_size >= 4 && p->extradata[0] == 1; filterName_ = vp9_ ? "vp9_superframe_split" : !packed ? nullptr : h264 ? "h264_mp4toannexb" : "hevc_mp4toannexb";
    sets_.clear(); if (!packed && !vp9_ && p->extradata) sets_.assign(p->extradata, p->extradata + p->extradata_size);
    step = "filter"; if (!filter()) return fail(-1);
    logLine("film: decoded by the console's chip: %s%s, room for %d x %d, %u at a time, %zu MB", avcodec_get_name(p->codec_id), deep_ ? " 10 bit" : "", w, h, d.depth, (c.compute.size + c.gpu.size + c.both.size + c.input.size + c.cpuSize + slots_->bytes * kSlots) >> 20);
    lead_ = start_ = true; needKey_ = ended_ = told_ = false; failed_ = false; waited_ = bad_ = badKeys_ = given_ = inputs_ = 0; return true;
}

void ChipDecoder::close() {
    if (hidden_) logLine("film: %d pictures that are never shown were left out", hidden_);
    hidden_ = 0;
    for (AVFrame *f : ready_) av_frame_free(&f);
    ready_.clear(); times_.clear(); av_bsf_free(&filter_); avcodec_parameters_free(&p_); av_packet_free(&in_); av_packet_free(&out_); filterName_ = nullptr;
    if (left_) { (void)c_.release(); return; }         // (a thread is still in there: its memory is left alone)
    if (!c_) return;
    Console &c = *c_; if (c.decoder) sceVideodec2DeleteDecoder(c.decoder);
    c.input.free(); c.both.free(); c.gpu.free(); if (c.cpu) { sceKernelReleaseFlexibleMemory(c.cpu, c.cpuSize); sceKernelMunmap(c.cpu, c.cpuSize); }
    if (c.queue) sceVideodec2ReleaseComputeQueue(c.queue);
    c.compute.free(); c_.reset(); slots_.reset();
}

bool ChipDecoder::again() {
    for (AVFrame *f : ready_) av_frame_free(&f);
    ready_.clear(); times_.clear(); lead_ = start_ = true; needKey_ = ended_ = false; bad_ = waited_ = 0; if (!c_ || left_) return false;
    // a new decoder in the same memory: some 4K films do not start again after a reset alone; and a new filter, which gives the parameter sets again
    // (VP9 without the shortcut for whole pictures from here on, as PStube, when that fits in the same memory)
    Console &c = *c_; DecoderMemory m = c.memory;
    if (vp9_ && c.config.progressive) { DecoderConfig d = c.config; d.progressive = 0; DecoderMemory n{}; n.size = sizeof(n); if (!sceVideodec2QueryDecoderMemoryInfo(&d, &n) && n.cpuBytes <= c.cpuSize && n.gpuBytes <= m.gpuBytes && n.bothBytes <= m.bothBytes && n.frameBytes <= slots_->bytes) c.config = d; }
    if (c.decoder) call([&] { return sceVideodec2DeleteDecoder(c.decoder); });
    c.decoder = nullptr; int e = call([&] { return sceVideodec2CreateDecoder(&c.config, &m, &c.decoder); }); if (!e && c.decoder) e = call([&] { return sceVideodec2Reset(c.decoder); });
    if (e || !c.decoder) { logLine("film: the video decoder did not start again: %08x", unsigned(e)); return false; }
    return filter();
}

// VP9 has pictures that are never shown and only others are made from. Such a one takes its turn like the rest: it
// is said to be there, but its memory still holds what was shown long ago (known from PStube, GPL-3.0). So some marks are put there first, and when all
// of them are there afterwards, there is no picture.
namespace {
constexpr int kMarks = 64; constexpr uint64_t kMark = 0x9a3cc5718e27d46bull;
size_t markAt(int k, size_t size) { return (size / kMarks * size_t(k) + size_t(k) * 1216 % (size / kMarks)) & ~size_t(63); }
}
void ChipDecoder::mark(int i) {
    const size_t size = size_t(c_->config.width) * size_t(c_->config.height) * 3 / 2; slots_->marked[i] = true;
    for (int k = 0; k < kMarks; ++k) { uint64_t v[8]; for (uint64_t &x : v) x = kMark + uint64_t(k); uint8_t *at = slots_->at[i] + markAt(k, size); std::memcpy(at, v, sizeof(v)); past(at, sizeof(v)); }
}
bool ChipDecoder::written(int i) const {
    if (!slots_->marked[i]) return true;
    const size_t size = size_t(c_->config.width) * size_t(c_->config.height) * 3 / 2; for (int k = 0; k < kMarks; ++k) past(slots_->at[i] + markAt(k, size), 64);
    for (int k = 0; k < kMarks; ++k) { uint64_t v[8]; std::memcpy(v, slots_->at[i] + markAt(k, size), sizeof(v)); for (const uint64_t x : v) if (x != kMark + uint64_t(k)) return true; }
    return false;
}

// a picture came out: it goes in a frame of FFmpeg's that lets go of the slot by itself. They come in the order they are shown, without their times
int ChipDecoder::take(const void *output) {
    const DecoderOutput &o = *static_cast<const DecoderOutput *>(output); if (!o.valid || !o.pictures) return 0;
    bad_ = 0; if (vp9_) { int k = 0; while (k < kSlots && slots_->at[k] != o.buffer) ++k; if (times_.empty() || (k < kSlots && !written(k))) { ++hidden_; return 0; } }
    int64_t t = AV_NOPTS_VALUE; if (!times_.empty()) { t = *times_.begin(); times_.erase(times_.begin()); }
    int i = 0; while (i < kSlots && slots_->at[i] != o.buffer) ++i;
    const uint32_t pitch = std::max(o.pitchBytes, o.pitch * (deep_ ? 2u : 1u)); if (i == kSlots || int(o.width) < p_->width || int(o.height) < p_->height || !pitch || size_t(pitch) * o.height * 3 / 2 > slots_->bytes) { logLine("film: the chip gave a picture of %u x %u, %u bytes a row", o.width, o.height, pitch); return AVERROR_EXTERNAL; }
    struct Hold { std::shared_ptr<Slots> s; int i; }; slots_->held[i] = true; AVFrame *f = av_frame_alloc(); f->buf[0] = av_buffer_create(slots_->at[i], slots_->bytes, [](void *h, uint8_t *) { auto *x = static_cast<Hold *>(h); x->s->held[x->i] = false; delete x; }, new Hold{ slots_, i }, AV_BUFFER_FLAG_READONLY);
    f->format = deep_ ? AV_PIX_FMT_P010LE : AV_PIX_FMT_NV12; f->width = p_->width; f->height = p_->height; f->data[0] = slots_->at[i]; f->data[1] = f->data[0] + size_t(pitch) * o.height; f->linesize[0] = f->linesize[1] = int(pitch);
    f->color_range = p_->color_range; f->colorspace = p_->color_space; f->color_trc = p_->color_trc; f->color_primaries = p_->color_primaries; f->pts = f->best_effort_timestamp = t; ready_.push_back(f); return 0;
}

int ChipDecoder::one(const uint8_t *au, size_t size, int64_t pts, bool shown, bool marked) {
    bool key = false;
    if (hevc_) {
        stream::hevcClean(au, size, clean_); au = clean_.data(); size = clean_.size(); const int kind = stream::hevcKind(au, size); key = kind >= 16 && kind <= 23;
        // after a jump, pictures that are made from ones before the jump cannot be decoded; nor, after a key picture that failed, those that follow it
        if (lead_ && (kind == 8 || kind == 9)) return 0;
        if (kind >= 0 && kind <= 5) lead_ = false;
        if (needKey_ && kind >= 0 && !key) return 0;
    }
    if (!size) return 0;
    if (start_ && !vp9_) { if (!stream::begins(hevc_, marked, au, size, sets_, first_)) return ++waited_ > 600 ? AVERROR_EXTERNAL : 0; au = first_.data(); size = first_.size(); }
    start_ = false;
    if (size > kInput) return AVERROR(ENOMEM);
    uint8_t *in = static_cast<uint8_t *>(c_->input.at) + size_t(inputs_++ % kInputs) * kInput; std::memcpy(in, au, size); past(in, size);
    const int i = slot(); if (i < 0) return AVERROR(ENOMEM);
    if (vp9_) mark(i);
    if (live_ && failed_) { failed_ = false; if (const int e = call([&] { return sceVideodec2Reset(c_->decoder); }); e || left_) return AVERROR_EXTERNAL; }      // (this is the key picture it waited for)
    DecoderInput di{ sizeof(di), in, size, uint64_t(pts), ~uint64_t(0), 0 }; DecoderFrame df{ sizeof(df), slots_->at[i], slots_->bytes, 0, 0 }; DecoderOutput o{}; o.size = sizeof(o);
    int e = call([&] { return sceVideodec2Decode(c_->decoder, &di, &df, &o); }); if (left_) return AVERROR_EXTERNAL;
    if (live_ && !e && !o.valid) { o = {}; o.size = sizeof(o); e = call([&] { return sceVideodec2Flush(c_->decoder, &df, &o); }); if (left_) return AVERROR_EXTERNAL; }        // it keeps one back: asked for now
    if (live_ && !e && !o.valid) e = -1;
    if (++given_ == 1 || (o.valid && !told_)) logLine("film: chip, picture %d: %08x, %u x %u, %u bytes a row", given_, unsigned(e), o.width, o.height, o.pitchBytes);
    told_ = told_ || o.valid; if (key) needKey_ = e != 0;
    if (e) {
        if (live_) { if (++bad_ == 1) logLine("live: the chip refused a picture: %08x", unsigned(e)); start_ = failed_ = true; times_.clear(); return bad_ > 8 ? AVERROR_EXTERNAL : 0; }
        // before the first picture after a jump some may be made from what never came
        if (++bad_ == 1) logLine("film: the chip refused a picture: %08x", unsigned(e));
        return bad_ > (told_ ? 32 : 8) || (key && ++badKeys_ > 1) ? AVERROR_EXTERNAL : 0;
    }
    if (key) badKeys_ = 0;
    if (shown) times_.insert(pts);
    while (times_.size() > 40) times_.erase(times_.begin());
    return take(&o);
}

int ChipDecoder::send(const AVPacket *p) {
    if (!c_ || left_ || !c_->decoder) return AVERROR_EXTERNAL;
    int e = 0;
    if (p && !filter_) return one(p->data, size_t(p->size), p->pts, true, p->flags & AV_PKT_FLAG_KEY);
    if (filter_) {
        if (p) { av_packet_unref(in_); if ((e = av_packet_ref(in_, p)) < 0) return e; }
        if ((e = av_bsf_send_packet(filter_, p ? in_ : nullptr)) < 0 && e != AVERROR_EOF) { if (p) av_packet_unref(in_); return ++bad_ > 8 ? e : 0; }
        e = 0; while (av_bsf_receive_packet(filter_, out_) >= 0) { if (!e) e = one(out_->data, size_t(out_->size), out_->pts, !vp9_ || stream::vp9Shown(out_->data, size_t(out_->size)), out_->flags & AV_PKT_FLAG_KEY); av_packet_unref(out_); }
    }
    if (p || e < 0) return e;
    ended_ = true; return 0;
}
int ChipDecoder::slot() {
    for (int k = 0; k < kSlots; ++k) if (const int i = (slots_->next + k) % kSlots; !slots_->held[i]) { slots_->next = (i + 1) % kSlots; return i; }
    return -1;
}
bool ChipDecoder::drain() {
    for (int tries = 0; tries < 16 && ready_.empty(); ++tries) {
        const int i = slot(); if (i < 0 || left_ || !c_ || !c_->decoder) return false;
        if (vp9_) mark(i);
        DecoderFrame df{ sizeof(df), slots_->at[i], slots_->bytes, 0, 0 }; DecoderOutput o{}; o.size = sizeof(o);
        if (call([&] { return sceVideodec2Flush(c_->decoder, &df, &o); }) || left_ || !o.valid || !o.pictures || take(&o) != 0) return false;
    }
    return !ready_.empty();
}
int ChipDecoder::receive(AVFrame *out) {
    if (ready_.empty() && !(ended_ && drain())) return ended_ ? AVERROR_EOF : AVERROR(EAGAIN);
    av_frame_move_ref(out, ready_.front()); av_frame_free(&ready_.front()); ready_.erase(ready_.begin()); return 0;
}

#endif

}  // namespace vey
