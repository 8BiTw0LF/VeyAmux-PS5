#include "screen.h"

#include <cstdint>
#include <cstdlib>

#include "retro.h"

#if !defined(PS5_HOST_REFERENCE)
extern "C" {
int __real_sceVideoOutRegisterBuffers2(int handle, int set, int start, void *buffers, int count, void *attribute, int option, void *reserved);
int __wrap_sceVideoOutRegisterBuffers2(int handle, int set, int start, void *buffers, int count, void *attribute, int option, void *reserved);
void __real_sceVideoOutSetBufferAttribute2(void *attribute, uint64_t format, uint32_t tiling, uint32_t width, uint32_t height, uint64_t option, uint32_t a, uint64_t b);
void __wrap_sceVideoOutSetBufferAttribute2(void *attribute, uint64_t format, uint32_t tiling, uint32_t width, uint32_t height, uint64_t option, uint32_t a, uint64_t b);
int sceVideoOutSubmitChangeBufferAttribute2(int handle, int set, void *attribute, void *option);
int sceVideoOutGetOutputStatus(int handle, void *status);
int sceVideoOutWaitVblank(int handle);
}

namespace {
constexpr uint64_t kOrdinary = 0x8000000000000000, kHdr = 0x8100070400000000;      // 8 bits, blue first; 10 bits, blue first, BT.2020 with PQ
// the buffers the title's Vulkan shows its pictures in, seen on their way to the console (ps5/tools/link-title.sh sends these two calls here)
struct { int handle = -1, set = 0; uint32_t tiling = 0, width = 0, height = 0; } shown;
}

void __wrap_sceVideoOutSetBufferAttribute2(void *attribute, uint64_t format, uint32_t tiling, uint32_t width, uint32_t height, uint64_t option, uint32_t a, uint64_t b) {
    shown.tiling = tiling; shown.width = width; shown.height = height; __real_sceVideoOutSetBufferAttribute2(attribute, format, tiling, width, height, option, a, b);
}
int __wrap_sceVideoOutRegisterBuffers2(int handle, int set, int start, void *buffers, int count, void *attribute, int option, void *reserved) {
    const int r = __real_sceVideoOutRegisterBuffers2(handle, set, start, buffers, count, attribute, option, reserved); if (!r) { shown.handle = handle; shown.set = set; } return r;
}
#endif

namespace vey {

#if defined(PS5_HOST_REFERENCE)
bool Screen::hdr(bool) { return !closed(); }
int Screen::range() { return 2; }
bool Screen::closed() { return std::getenv("VEYAMUX_HDR_CLOSED") != nullptr; }
#else
static bool closed_ = false;
bool Screen::closed() { return closed_; }
bool Screen::hdr(bool on) {
    if (shown.handle < 0) return false;
    sceVideoOutWaitVblank(shown.handle); sceVideoOutWaitVblank(shown.handle);            // (the last picture of the old kind is on the screen, not waiting for it)
    alignas(8) uint8_t attribute[80] = {}; __real_sceVideoOutSetBufferAttribute2(attribute, on ? kHdr : kOrdinary, shown.tiling, shown.width, shown.height, 0, 0, 0);
    const int r = sceVideoOutSubmitChangeBufferAttribute2(shown.handle, shown.set, attribute, nullptr);
    logLine("screen: %s asked for, %u x %u: 0x%08x", on ? "HDR" : "ordinary colour", shown.width, shown.height, unsigned(r)); if (on) closed_ = unsigned(r) == 0x80290003; return r == 0;
}
int Screen::range() {
    if (shown.handle < 0) return 0;
    struct { uint32_t resolution, range; uint64_t refresh, flags, more[13]; } s = {}; if (sceVideoOutGetOutputStatus(shown.handle, &s) != 0) return 0;
    return s.range == 2 || (s.flags & 1) ? 2 : s.range == 1 ? 1 : 0;
}
#endif

}  // namespace vey
