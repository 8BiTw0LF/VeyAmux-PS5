/* The small panel over a game: what its game makes a second, what is shown with ours, and how evenly. Two bits a dot, 128 x 32 (framegen/veyamux/panel.hlsl draws them).
 * Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
enum { PANEL_WIDE = 128, PANEL_HIGH = 32, PANEL_WORDS = 256, PANEL_BARS = 64 };
/* how the screen came along: one for each picture of the game's */
struct panel { struct { uint32_t shown, us; } one[PANEL_BARS]; uint32_t at, last_shown, last_us; int begun; };
void panel_add(struct panel *p, uint32_t shown, uint32_t us);      /* the console's count of all pictures shown so far, and when the last one was (millionths of a second); both may go round */
struct panel_says { float real, shown, ms, most; };                /* a second: the game's own, all; the time a picture stays on the average, and the longest of those in the bars */
struct panel_says panel_reads(const struct panel *p);
void panel_draw(const struct panel *p, const struct panel_says *says, uint32_t dots[PANEL_WORDS]);
