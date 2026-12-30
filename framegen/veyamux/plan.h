/* Which shaders VeyAmux's own frame generation runs for a picture of the game, in which order, on which images: the same list for the
 * PS5 (helper/gpu.c writes the graphics chip's commands from it) and for the test on a PC (tools/fg-quality.cpp runs it with Vulkan).
 * The order and the numbers are those of VeyAmux for Linux (src/MotionEstimator.cpp, src/FsrFrameGen.cpp; measured in docs/TEKNISK.md).
 * Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { FG_LUMA, FG_FLOW, FG_FILL, FG_SELECT, FG_STILL, FG_HELD, FG_CUT, FG_BETWEEN, FG_SHADERS };
enum { FG_COLOUR, FG_R8, FG_R16F, FG_RGBA16F };      /* colour: as the game's pictures, 4 bytes a pixel */
enum { FG_LEVELS = 7, FG_IMAGES = 2 + 2 + 2 * FG_LEVELS + 2 * FG_LEVELS + 2, FG_PASSES = 40, FG_INPUTS = 6, FG_NUMBERS = 16 };
/* image numbers: the game's two pictures, ours beside them, then what we work with */
enum { FG_GAME = 0, FG_OURS = 2, FG_WORK = 4 };
struct fg_image { uint32_t width, height; uint8_t format; };
struct fg_pass {
    uint8_t shader, inputs, output, alone;          /* alone: the next pass must wait for this one */
    uint8_t input[FG_INPUTS];                       /* image numbers, for bindings 1, 2, ...; the output is binding 16 */
    uint32_t across, down;                          /* groups */
    union { uint32_t u; float f; } number[FG_NUMBERS];   /* binding 0 */
};
struct fg_plan {
    int images, passes[2], first[2];                /* for the picture in the game's buffer c: passes 0..first run always, the rest need a picture before it */
    struct fg_image image[FG_IMAGES];
    struct fg_pass pass[2][FG_PASSES];
};
/* finest: how the motion is looked for at its finest: 0 in the whole picture, 1 at half its size, 2 at a quarter (all that the games' own code
 * can: fg_plan_make). As VeyAmux for Linux: as fine as leaves 950 pixels across */
int fg_plan_make_at(struct fg_plan *plan, uint32_t width, uint32_t height, int finest);
int fg_plan_make(struct fg_plan *plan, uint32_t width, uint32_t height);   /* 0, or -1: not a size this is made for */
#ifdef __cplusplus
}
#endif
