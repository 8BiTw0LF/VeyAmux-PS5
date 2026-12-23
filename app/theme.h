// The four themes' colours, as in VeyAmux for Linux (qml/Theme.qml).
#pragma once
#include "ui.h"
namespace vey {
enum ThemeId { Vice, Code, Inferno, Retro, ThemeCount };
struct Theme {
    const char *id, *title;
    Color bg, surface, surfaceDeep, border, accent, accent2, accentInk, heading, text, label, dim, g0, g1, overlay, backHeading, backText;
    float round; Font body, strong, head; float headScale; bool headCaps; uint8_t light[3];
};
inline const Theme kThemes[ThemeCount] = {
    { "vice", "Vice", rgb(0x0d0716), rgb(0x231736), rgb(0x1a1029), rgb(0xffffff, .18f), rgb(0xff3d8e), rgb(0xff9d3d), rgb(0x1a0711), rgb(0xffffff), rgb(0xf2e9ff), rgb(0xcdb9ea), rgb(0xa593c9),
      rgb(0xff3d8e), rgb(0xff9d3d), rgb(0x0d0716, .80f), rgb(0xffffff), rgb(0xffffff), 1.f, Body, Bold, Bold, 1.f, false, { 255, 30, 110 } },
    { "code", "Code", rgb(0x000000), rgb(0x06190b), rgb(0x030f06), rgb(0x00ff41, .22f), rgb(0x00ff41), rgb(0x00b82e), rgb(0x001405), rgb(0xd4ffde), rgb(0xb6f7c5), rgb(0x6fe08f), rgb(0x43b062),
      rgb(0x00ff41), rgb(0x00b82e), rgb(0x000000, .80f), rgb(0xd4ffde), rgb(0x8ff0aa), .45f, Mono, MonoBold, MonoBold, .92f, false, { 0, 255, 50 } },
    { "inferno", "Inferno", rgb(0x0a0404), rgb(0x2a0d0a), rgb(0x1a0806), rgb(0xffb08a, .22f), rgb(0xd6181e), rgb(0xff7a1a), rgb(0xfff3ea), rgb(0xfff3ea), rgb(0xf2ddd2), rgb(0xd9a796), rgb(0xb5877a),
      rgb(0xa3080c), rgb(0xe8550f), rgb(0x0a0404, .82f), rgb(0xfff3ea), rgb(0xf0d3c3), .5f, Body, Bold, Capitals, 1.f, false, { 255, 60, 0 } },
    { "retro", "Retro", rgb(0x141414), rgb(0x4a4a4a), rgb(0x1e1e1e), rgb(0x000000), rgb(0xe3262e), rgb(0xe3262e), rgb(0xffffff), rgb(0xffffff), rgb(0xececec), rgb(0xc4c4c4), rgb(0xa3a3a3),
      rgb(0xe3262e), rgb(0xe3262e), rgb(0x2b2b2b, 1.f), rgb(0x2b2b2b), rgb(0x3c3c3c), 0.f, Body, Bold, Pixel, .58f, true, { 200, 30, 30 } },
};
}  // namespace vey
