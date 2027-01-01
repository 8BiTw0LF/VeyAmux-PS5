/* What the graphics chip is given for a picture between two of a game's: the passes of framegen/veyamux/plan.h as its commands, with the
 * shaders, tables and images they use, laid out in one block of memory inside the game. Only numbers are made here: nothing is written to a
 * game (director.c does that), so all of it is tested on a PC.
 * Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "../framegen/veyamux/plan.h"

/* the block: a head of 256 KiB (counters the chip writes, then what frames_build makes), our two pictures, the images we work with */
#define FRAMES_FENCE 0x000u                         /* where the chip notes how far it has come */
#define FRAMES_DONE 0x040u                          /* ... and that a picture is finished */
#define FRAMES_CLOCK 0x080u                         /* two clocks: the start and the end of a picture's work */
#define FRAMES_NOTE 0x100u                          /* 256 bytes for the console's answers */
#define FRAMES_READ 0x0c0u                          /* ... a PS4 game: and how far it has read in the queue that is ours alone */
#define FRAMES_MADE 0x1000u                         /* what frames_build makes is to be put here */
#define FRAMES_HEAD 0x40000u
/* a picture as the screen wants it, 32 bits a pixel; and the whole block for frame generation with `count` pictures of ours, and what the work needs */
static inline __attribute__((always_inline)) uint32_t frames_picture(uint32_t width, uint32_t height) { return ((width + 127) & ~127u) * ((height + 127) & ~127u) * 4; }
static inline __attribute__((always_inline)) uint32_t frames_bytes(uint32_t width, uint32_t height, uint32_t count) { return (FRAMES_HEAD + count * frames_picture(width, height) + width * height / 10 * 29 + 0x12ffff) & ~0xffffu; }
/* compressed pictures: beside each lie its keys, a byte for 256 of the picture. So many bytes are enough for one; ours, all "not compressed" (0xff), lie behind the block's other parts */
static inline __attribute__((always_inline)) uint32_t frames_keys(uint32_t width, uint32_t height) { return (((width + 1023) & ~1023u) * ((height + 1023) & ~1023u) / 32 + 0xffff) & ~0xffffu; }
struct frames_tight { const uint64_t *keys; uint32_t control; int aligned; };       /* where the game's keys are; the attribute's word on how it was compressed; as the chip's drawing half lays them out, or plainly */
#define FRAMES_PROGRAMS 9u                          /* so many different runs: a game with three pictures needs six, as what is kept of the picture before has two places; and a PS4 game's own pictures alone take three more */
#define FRAMES_CRT_BYTES 0x2c0000u                  /* the same for an old screen: the head, and the small picture */
#define FRAMES_RING 0x30000u                        /* a PS4 game: the last quarter of the head is eight rooms for commands, used in turn */
#define FRAMES_ROOM_BYTES 0x2000u
#define FRAMES_SETS 6u                              /* so many pictures a game may have for that */
enum { FRAMES_GEOM = 1, FRAMES_LOTTES, FRAMES_EASYMODE, FRAMES_ZFAST, FRAMES_LCD, FRAMES_LOOKS };      /* app/crt_looks.h's numbers */

struct frames_run {                                 /* read by the code inside the game (hook.c) */
    uint64_t words, marks;                          /* where the commands are, and which of them count on: place | step << 16 */
    uint32_t words_first, words_all, marks_first, marks_all;     /* first: only the brightness of this picture, when there is none before it; an old screen: only the small picture, which nobody sees */
    uint32_t raise, words_more, marks_more, unused; /* the counters go up by this much; more: with the second of two pictures in between (each) */
};
struct frames { size_t size; uint64_t panel, image[FG_IMAGES], when[FRAMES_PROGRAMS]; uint32_t width, height, pitch; uint64_t large; struct frames_run run[FRAMES_PROGRAMS]; };     /* width, height, pitch: an old screen's small picture (image[0]) */
/* the small panel (panel.h) over every picture that is shown: wanted from now on, or not. frames.panel: where its dots go, 1024 bytes; 0: none. ours, and the game's own: a
 * compressed one is written compressed (tight, its keys) */
#define FRAMES_PANEL 0x2000u
struct ng_words; struct ng_image;
void frames_panel(int wanted);
int frames_panel_wanted(void);
int frames_panel_lay(uint64_t base, uint64_t at, unsigned char *made, uint32_t height, int ten);        /* FRAMES_PANEL bytes at `at`, a multiple of 256; made: the same place here */
int frames_panel_draw(struct ng_words *words, uint64_t at, unsigned char *made, uint32_t slot, const struct ng_image *to, const struct frames_tight *tight, uint64_t keys);
enum { FRAMES_OK, FRAMES_SIZE, FRAMES_PLACE, FRAMES_SHADER, FRAMES_ROOM };
/* base: where the block is; far: where our pictures begin (base + FRAMES_HEAD, unless the rest lies elsewhere); picture: the game's 2 to 4, shown in turn. run[c]: for the picture in buffer c % count, after the one in the buffer before it;
 * with three of them c + 3 is the same with the other place for what is kept. own: how many are ours, `count`, or 2 for three of the game's (they take turns, as what is kept does), or 0: ours goes into the game's picture that comes next (three or more; not compressed). each: how many of ours there is room for behind each of the game's, 1 or 2 (all the
 * first ones, then all the second ones: at two thirds of the way). when[c]: where the time of the first one is noted, a float: a half, or a third when both are shown. ten: they have 10 bits a colour. made: FRAMES_HEAD - FRAMES_MADE bytes */
int frames_build(uint32_t width, uint32_t height, uint64_t base, uint64_t far, const uint64_t *picture, uint32_t count, uint32_t own, uint32_t each, int ten, const struct frames_tight *tight, unsigned char *made, struct frames *out);
/* an old screen instead: each of the game's `count` pictures is made small, and drawn again into itself as that screen shows it */
int frames_crt(int look, uint32_t width, uint32_t height, uint64_t base, uint64_t far, const uint64_t *picture, uint32_t count, int ten, const struct frames_tight *tight, unsigned char *made, struct frames *out);      /* tight, or NULL. With it the picture goes to ours, at `far` */
/* only the small panel, over the game's own pictures: nothing else is looked at or changed. The first FRAMES_HEAD bytes of a block are enough */
int frames_alone(uint32_t width, uint32_t height, uint64_t base, const uint64_t *picture, uint32_t count, int ten, unsigned char *made, struct frames *out);
/* only the small picture (as for an old screen, 1280 x 480 at image[0], rows of `pitch` pixels), of compressed pictures: to see whether they are read the right way. Its place is where ours will be later */
int frames_peek(uint32_t width, uint32_t height, uint64_t base, const uint64_t *picture, uint32_t count, int ten, const struct frames_tight *tight, unsigned char *made, struct frames *out);
/* the same in a PS4 game, with the older chip's commands and shaders. tiled, neo: how its pictures lie (neo: as on a PS4 Pro); pitch: pixels from a row to the next */
struct frames_old { uint32_t width, height, pitch; int tiled, neo, ten, beside; };      /* beside: the commands are for a queue beside the drawing (hook.h: fn_queue), which knows other words */
int frames_crt_old(int look, const struct frames_old *as, uint64_t base, const uint64_t *picture, uint32_t count, unsigned char *made, struct frames *out);
/* only the small panel, as frames_alone */
int frames_alone_old(const struct frames_old *as, uint64_t base, const uint64_t *picture, uint32_t count, unsigned char *made, struct frames *out);
uint64_t frames_old_at(const struct frames_old *as, uint32_t x, uint32_t y);       /* where the 8 x 8 pixels from (x, y) on are in such a picture, if tiled; else the pixel */
/* Frame generation in a PS4 game: the same passes as in a PS5 game, and, if `large`, the game's picture and ours made as large as a 4K screen (SGSR 1; only pictures that fill 16:9 well and are
 * at most 2560 across). far: where ours begin: the ones in between, one for each of the game's, as large as the game's; or with `large` one of those that nobody sees, then `count` large ones in
 * between and `count` large ones of the game's own. run[c] as for frames_build; behind them (from frames_old_alone on) is one for each of the game's pictures without ours: made large, with the panel if it is wanted (no words: nothing to do). out->width and so on: the large ones; image[FG_OURS]:
 * the small one in between (the first); large: where the large ones begin, 0: there are none */
#define FRAMES_LARGE 3840u
static inline __attribute__((always_inline)) uint32_t frames_large_height(uint32_t width, uint32_t height) { const uint32_t h = (FRAMES_LARGE * height / width + 1) & ~1u; return width <= 2560 && h <= 2160 && h >= 1600 ? h : 0; }
static inline __attribute__((always_inline)) uint32_t frames_old_picture(uint32_t pitch, uint32_t height) { return ((pitch + 127) & ~127u) * ((height + 127) & ~127u) * 4; }
static inline __attribute__((always_inline)) uint32_t frames_old_bytes(uint32_t width, uint32_t height, uint32_t pitch, uint32_t count, int large) {
    return (FRAMES_HEAD + (large ? 1 : count) * frames_old_picture(pitch, height) + (large ? count * 2 * frames_old_picture(FRAMES_LARGE, frames_large_height(width, height)) : 0) + (width + 128) * height / 10 * 31 + 0x17ffff) & ~0xffffu; }
static inline __attribute__((always_inline)) uint32_t frames_old_alone(uint32_t count) { return count & 1 ? count * 2 : count; }
int frames_build_old(const struct frames_old *as, int large, uint64_t base, uint64_t far, const uint64_t *picture, uint32_t count, unsigned char *made, struct frames *out);
int frames_bits(const uint32_t *pixels, size_t count);     /* 8 or 10 bits a colour; 0: these do not tell */
extern const unsigned char *const frames_shader[FG_SHADERS], *const frames_shader_end[FG_SHADERS];      /* shaders.c */
extern const unsigned char *const frames_panel_shader, *const frames_panel_shader_end;
extern const unsigned char *const frames_look[FRAMES_LOOKS], *const frames_look_end[FRAMES_LOOKS];             /* 0: the small picture */
extern const unsigned char *const frames_old_shader[FG_SHADERS + 2], *const frames_old_shader_end[FG_SHADERS + 2];      /* frame generation for the older chip; then what makes a picture large, and the small panel */
extern const unsigned char *const frames_old_look[FRAMES_LOOKS], *const frames_old_look_end[FRAMES_LOOKS];     /* the same for the older chip */
