// The adaptive triggers: what a game on a PC tells a DualSense, in the words the console's own library takes.
#pragma once
#include <cstdint>

namespace vey::dualsense {
constexpr int kSize = 120;
// null: that trigger is left as it is. false: nothing to change
bool commands(const uint8_t *leftKind, const uint8_t *left, const uint8_t *rightKind, const uint8_t *right, uint8_t out[kSize]);
}
