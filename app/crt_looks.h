// The old screens there are to choose from (crt.h draws them).
#pragma once
#include <algorithm>
#include <cstdint>

namespace vey {

enum CrtLook { CrtOff, CrtGeom, CrtLottes, CrtEasymode, CrtZfast, CrtLcd, CrtLooks };
inline constexpr const char *kCrtNames[CrtLooks] = { "", "CRT-Geom", "CRT-Lottes", "CRT-Easymode", "zfast-CRT", "LCD" };      // (the same in every language)
// how many pixels the old screen gets of a picture: a retro game's own; a new game's 480 lines
inline void crtGrid(int look, uint32_t width, uint32_t height, uint32_t &w, uint32_t &h) {
    if (height > 700) { h = 480; w = look == CrtLcd ? (width * 480 / height + 1) & ~1u : std::min(width, 1280u); return; }
    const uint32_t times = height > 300 ? (height + 120) / 240 : 1; h = height / times; w = look == CrtLcd ? width / times : std::min(width, 1280u);       // (a console of 480 lines drew every other one at a time)
}

}  // namespace vey
