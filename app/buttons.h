// Which button of the controller does what in a retro game, for each system of one's own choice. Numbers are RETRO_DEVICE_ID_JOYPAD_*.
#pragma once
#include <array>
#include <cstdint>

namespace vey::buttons {
constexpr std::array<int, 10> kOnes{ 8, 0, 9, 1, 10, 11, 12, 13, 14, 15 };           // A, B, X, Y, L, R, L2, R2, L3, R3: the others stay
inline constexpr const char *kNames[16] = { "B", "Y", "Select", "Start", "", "", "", "", "A", "X", "L", "R", "L2", "R2", "L3", "R3" }, *kOurs[16] = { "×", "□", "", "≡", "", "", "", "", "○", "△", "L1", "R1", "L2", "R2", "L3", "R3" };
using Map = std::array<uint8_t, 16>;                   // for each button of the game: the one on the controller
constexpr Map usual() { Map m{}; for (size_t i = 0; i < m.size(); ++i) m[i] = uint8_t(i); return m; }
constexpr bool good(const Map &m) { uint32_t seen = 0; for (const uint8_t b : m) { if (b > 15) return false; seen |= 1u << b; } if (seen != 0xffff) return false; for (size_t i = 2; i < 8; ++i) if (m[i] != i) return false; return true; }
constexpr uint32_t through(const Map &m, uint32_t held) { uint32_t out = 0; for (size_t i = 0; i < m.size(); ++i) out |= (held >> m[i] & 1u) << i; return out; }
// the two change places: no button is ever without a use, and none has two
constexpr void give(Map &m, int game, int ours) { for (uint8_t &b : m) if (b == ours) b = m[size_t(game)]; m[size_t(game)] = uint8_t(ours); }
}  // namespace vey::buttons
