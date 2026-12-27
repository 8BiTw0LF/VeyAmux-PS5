// The console's video decoder, made up for the PC: FFmpeg behind the same calls, as strict as the real one is known to be. It refuses wrong sizes,
// a level too low for the picture, a start without a key picture and its parameter sets, Dolby Vision's extra parts, and a parameter set given twice.
// VP9: a picture comes at once, or, four at a time, three calls after it was asked for; and one that is never shown takes its turn too: said to be there, but its
// memory is as it was before.
// VEYAMUX_CHIP_FAIL=n: the n'th picture and all after it are refused; VEYAMUX_CHIP_HANG=n: that one never comes back.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <sys/mman.h>
#include <unistd.h>
#include <vector>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/imgutils.h>
}
#include "../app/media/chip.h"
namespace vey {
#include "../app/media/chip_ps5.h"
}
using namespace vey;
namespace {
struct Fake { AVCodecContext *c = nullptr; DecoderConfig config{}; bool started = false, ending = false; int given = 0; AVFrame *kept = nullptr; std::deque<bool> turns; std::deque<AVFrame *> made; void forget() { turns.clear(); for (AVFrame *x : made) av_frame_free(&x); made.clear(); av_frame_free(&kept); } };
int alive = 0; std::mutex m; std::map<int64_t, size_t> direct; int64_t nextStart = 0x100000;
int numberOf(const char *name) { const char *v = std::getenv(name); return v ? std::atoi(v) : -1; }
struct Tell { ~Tell() { if (alive || !direct.empty()) { std::printf("FAIL the chip's things are left behind: %d decoders and queues, %zu pieces of memory\n", alive, direct.size()); std::fflush(stdout); if (!std::getenv("VEYAMUX_CHIP_HANG")) _exit(3); } } } tell;
bool out(Fake &f, DecoderFrame *to, DecoderOutput *o) {
    AVFrame *p = av_frame_alloc(); const bool have = f.kept ? (av_frame_move_ref(p, f.kept), av_frame_free(&f.kept), true) : avcodec_receive_frame(f.c, p) >= 0;
    if (have) {
        const bool deep = p->format == AV_PIX_FMT_YUV420P10LE; const uint32_t w = uint32_t(p->width + 15) & ~15u, h = uint32_t(p->height + 15) & ~15u, pitch = (w + 255) & ~255u, bytes = pitch * (deep ? 2 : 1); if (size_t(bytes) * h * 3 / 2 > to->bytes) { std::printf("FAIL the picture has no room\n"); _exit(3); }
        uint8_t *b = static_cast<uint8_t *>(to->buffer); std::memset(b, 0x55, size_t(bytes) * h * 3 / 2);
        for (int y = 0; y < p->height; ++y) if (!deep) std::memcpy(b + size_t(y) * bytes, p->data[0] + y * p->linesize[0], size_t(p->width)); else for (int x = 0; x < p->width; ++x) reinterpret_cast<uint16_t *>(b + size_t(y) * bytes)[x] = uint16_t(reinterpret_cast<uint16_t *>(p->data[0] + y * p->linesize[0])[x] << 6);
        for (int y = 0; y < (p->height + 1) / 2; ++y) for (int x = 0; x < (p->width + 1) / 2; ++x) for (int k = 0; k < 2; ++k) { uint8_t *at = b + size_t(bytes) * (h + uint32_t(y)); const uint8_t *from = p->data[1 + k] + y * p->linesize[1 + k]; if (deep) reinterpret_cast<uint16_t *>(at)[x * 2 + k] = uint16_t(reinterpret_cast<const uint16_t *>(from)[x] << 6); else at[x * 2 + k] = from[x]; }
        o->valid = 1; o->pictures = 1; o->codec = f.config.codec; o->width = w; o->height = h; o->pitch = pitch; o->pitchBytes = bytes; o->buffer = to->buffer; o->bytes = to->bytes;
    }
    av_frame_free(&p); return have;
}
bool turn(Fake &f, DecoderFrame *to, DecoderOutput *o) {
    if (f.turns.empty()) return false;
    const bool shown = f.turns.front(); f.turns.pop_front(); if (shown && !f.made.empty()) { f.kept = f.made.front(); f.made.pop_front(); return out(f, to, o); }
    const uint32_t w = uint32_t(f.config.width), h = uint32_t(f.config.height); o->valid = 1; o->pictures = 1; o->codec = f.config.codec; o->width = w; o->height = h; o->pitch = o->pitchBytes = (w + 255) & ~255u; o->buffer = to->buffer; o->bytes = to->bytes; return true;
}
}  // namespace
extern "C" {
int sceSysmoduleLoadModule(uint16_t id) { return id == 207 ? 0 : -1; }
size_t sceKernelGetDirectMemorySize(void) { return size_t(12) << 30; }
int sceKernelAllocateDirectMemory(int64_t, int64_t, size_t size, size_t align, int type, int64_t *start) { std::lock_guard l(m); if (type != 12 || size % 0x4000 || align != 0x4000 || !size) return int(0x80020016); *start = nextStart; nextStart += int64_t(size); direct[*start] = size; return 0; }
int sceKernelMapDirectMemory(void **at, size_t size, int protection, int, int64_t start, size_t) { std::lock_guard l(m); if (protection != 0x33 || !direct.count(start) || direct[start] != size) return -1; *at = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); return 0; }
int sceKernelReleaseDirectMemory(int64_t start, size_t) { std::lock_guard l(m); return direct.erase(start) ? 0 : -1; }
int sceKernelMunmap(void *at, size_t size) { return munmap(at, size); }
int sceKernelMapNamedFlexibleMemory(void **at, size_t size, int, int, const char *) { *at = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); return 0; }
int sceKernelReleaseFlexibleMemory(void *, size_t) { return 0; }
int sceVideodec2QueryComputeMemoryInfo(ComputeMemory *c) { if (c->size != 24) return -1; c->bytes = 0x498000; return 0; }
int sceVideodec2AllocateComputeQueue(const ComputeConfig *c, const ComputeMemory *b, void **q) { if (c->size != 16 || b->size != 24 || !b->at) return -1; *q = new int; ++alive; return 0; }
int sceVideodec2ReleaseComputeQueue(void *q) { delete static_cast<int *>(q); --alive; return 0; }
int sceVideodec2QueryDecoderMemoryInfo(const DecoderConfig *c, DecoderMemory *b) {
    const bool large = c->width > 1920 || c->height > 1088; const uint32_t least = c->codec == 1 ? (large ? 52 : 51) : c->codec == 974921 ? (large ? 153 : 123) : c->codec == 2382845 ? (large ? 51 : 41) : ~0u;
    if (c->size != 72 || b->size != 72 || c->level < least || c->pictures != -1 || c->resource != 1 || !c->queue) return int(0x811d0200);
    b->cpuBytes = 1000000; b->gpuBytes = 3000000; b->bothBytes = 500000; b->frameBytes = uint64_t((c->width + 255) & ~255) * uint64_t(c->height) * 3 / 2 * (c->profile == 2 ? 2 : 1); b->frameAlign = 256; return 0;
}
int sceVideodec2CreateDecoder(const DecoderConfig *c, const DecoderMemory *b, void **d) {
    if (!b->cpu || !b->gpu || !b->both || b->gpuBytes % 0x4000) return -1;
    auto *f = new Fake; f->config = *c; f->c = avcodec_alloc_context3(avcodec_find_decoder(c->codec == 1 ? AV_CODEC_ID_H264 : c->codec == 974921 ? AV_CODEC_ID_HEVC : AV_CODEC_ID_VP9)); f->c->thread_count = 1; if (c->depth == 1) f->c->flags |= AV_CODEC_FLAG_LOW_DELAY; if (avcodec_open2(f->c, nullptr, nullptr) < 0) return -1;
    *d = f; ++alive; return 0;
}
int sceVideodec2DeleteDecoder(void *d) { auto *f = static_cast<Fake *>(d); f->forget(); avcodec_free_context(&f->c); delete f; --alive; return 0; }
int sceVideodec2Reset(void *d) { auto *f = static_cast<Fake *>(d); f->forget(); avcodec_flush_buffers(f->c); f->started = f->ending = false; return 0; }
int sceVideodec2Decode(void *d, DecoderInput *in, DecoderFrame *to, DecoderOutput *o) {
    auto *f = static_cast<Fake *>(d); if (in->size != 48 || to->size != 32 || o->size != 56 || !in->bytes) return -1;
    ++f->given; if (const int n = numberOf("VEYAMUX_CHIP_HANG"); n >= 0 && f->given >= n) for (;;) pause();
    if (const int n = numberOf("VEYAMUX_CHIP_FAIL"); n >= 0 && f->given >= n) return int(0x811d0302);
    const uint8_t *a = static_cast<uint8_t *>(in->au);
    if (f->config.codec != 2382845) {
        if (a[0] || a[1] || !(a[2] == 1 || (!a[2] && a[3] == 1))) return int(0x811d0301);
        std::map<int, int> sets; bool key = false, skipped = false;
        for (size_t i = 0; i + 4 < in->bytes; ++i) if (!a[i] && !a[i + 1] && a[i + 2] == 1) { const int k = f->config.codec == 1 ? a[i + 3] & 31 : a[i + 3] >> 1 & 63; if (f->config.codec == 1) { sets[k]++; key = key || k == 5; } else { if (k >= 48) return int(0x811d0304); if (k >= 32 && k <= 34 && sets[k]++) return int(0x811d0301); key = key || (k >= 16 && k <= 23); skipped = skipped || k == 8 || k == 9; } }
        if (!f->started && (!key || !(f->config.codec == 1 ? sets[7] && sets[8] : sets[33] && sets[34]))) return int(0x811d0303);
        if (skipped && f->given < 12 && !f->c->frame_num) return int(0x811d0303);
    } else if ((a[in->bytes - 1] & 0xe0) == 0xc0) return int(0x811d0305);     // several pictures in one
    f->started = true; AVPacket *p = av_packet_alloc(); av_new_packet(p, int(in->bytes)); std::memcpy(p->data, a, in->bytes); const int e = avcodec_send_packet(f->c, p); av_packet_free(&p); to->accepted = 1; if (e < 0) return int(0x811d0302);
    if (f->config.codec == 2382845) { AVFrame *k = av_frame_alloc(); const bool shown = avcodec_receive_frame(f->c, k) >= 0; f->turns.push_back(shown); if (shown) f->made.push_back(k); else av_frame_free(&k); if (f->turns.size() > (f->config.depth == 1 ? 0u : 3u)) turn(*f, to, o); return 0; }
    if (f->config.depth == 1) { AVFrame *k = av_frame_alloc(); if (avcodec_receive_frame(f->c, k) >= 0) f->kept = k; else av_frame_free(&k); return 0; }
    out(*f, to, o); return 0;
}
int sceVideodec2Flush(void *d, DecoderFrame *to, DecoderOutput *o) { auto *f = static_cast<Fake *>(d); if (f->kept) { out(*f, to, o); return 0; } if (!f->turns.empty()) { turn(*f, to, o); return 0; } if (!f->ending) { avcodec_send_packet(f->c, nullptr); f->ending = true; } out(*f, to, o); return 0; }
}
