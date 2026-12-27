// After ProsperoLight's src/ps5_dualsense.cpp (Copyright (C) 2026 BlackBearReloaded, GPL-3.0-or-later): which of the console's modes each effect becomes.
#include "triggers.h"

#include <algorithm>
#include <bit>
#include <cstring>

namespace vey::dualsense {

namespace {
struct Command { uint32_t mode; uint8_t reserved[4], data[48]; };
struct Param { uint8_t mask, reserved[7]; Command each[2]; };
static_assert(sizeof(Param) == kSize);
enum Mode : uint32_t { Off = 0, Feedback = 1, Weapon = 2, Shaking = 3, Zones = 4, ShakingZones = 6 };
enum Kind : uint8_t { Bow = 0x22, Galloping = 0x23, Machine = 0x27 };

void one(Command &c, uint8_t kind, const uint8_t *d) {   // (an effect that is unknown or makes no sense turns the trigger's off)
    c = {}; const unsigned zones = d[0] | unsigned(d[1]) << 8; const auto strength = [](uint8_t v) { return uint8_t(v ? 1 + v * 7u / 255 : 0); };
    switch (kind) {
    case 0x21: case 0x26: {
        const uint32_t each = d[2] | uint32_t(d[3]) << 8 | uint32_t(d[4]) << 16 | uint32_t(d[5]) << 24; const unsigned from = kind == 0x21 ? 0 : 1; c.mode = from ? ShakingZones : Zones; if (from) c.data[0] = d[8];
        for (unsigned z = 0; z < 10; ++z) c.data[from + z] = zones >> z & 1 ? uint8_t((each >> 3 * z & 7) + 1) : 0;
        break; }
    case 0x25: { if (std::popcount(zones & 0x3ff) != 2 || zones >> 10) break; const unsigned a = unsigned(std::countr_zero(zones)), b = unsigned(std::bit_width(zones)) - 1; if (a < 2 || a > 7 || b > 8) break; c.mode = Weapon; c.data[0] = uint8_t(a); c.data[1] = uint8_t(b); c.data[2] = uint8_t((d[2] & 7) + 1); break; }
    case 0x01: case 0x11: c.mode = Feedback; c.data[0] = uint8_t(d[0] * 10u / 256); c.data[1] = strength(d[1]); break;
    case 0x06: c.mode = Shaking; c.data[0] = uint8_t(d[2] * 10u / 256); c.data[1] = strength(d[1]); c.data[2] = d[0]; break;
    case 0x02: case 0x12: c.mode = Weapon; c.data[0] = uint8_t(2 + d[0] * 5u / 255); c.data[1] = uint8_t(std::min(8u, std::max(d[1] * 9u / 255, c.data[0] + 1u))); c.data[2] = strength(d[2]); break;
    case Bow: case Galloping: case Machine: {          // made of two: the nearest that the console has
        if (zones >> 10 || std::popcount(zones) != 2) break;
        const unsigned a = unsigned(std::countr_zero(zones)), b = unsigned(std::bit_width(zones)) - 1, low = d[2] & 7, high = d[2] >> 3 & 7;
        if (kind == Bow) { if (b > 8) break; c.mode = Zones; std::fill(c.data + a, c.data + b, uint8_t(low + 1)); break; }
        if (kind == Galloping && high >= low) break;
        const unsigned much = kind == Galloping ? 2 : (low + high + 1) / 2; if (d[3] && much) { c.mode = ShakingZones; c.data[0] = d[3]; std::fill(c.data + 1 + a, c.data + 2 + b, uint8_t(much)); }
        break; }
    default: break;
    }
}
}  // namespace

bool commands(const uint8_t *leftKind, const uint8_t *left, const uint8_t *rightKind, const uint8_t *right, uint8_t out[kSize]) {
    Param p{}; if (leftKind) { p.mask |= 1; one(p.each[0], *leftKind, left); }
    if (rightKind) { p.mask |= 2; one(p.each[1], *rightKind, right); }
    std::memcpy(out, &p, kSize); return p.mask != 0;
}

}  // namespace vey::dualsense
