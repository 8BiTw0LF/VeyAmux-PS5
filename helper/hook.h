/* A window in a game's own picture, in any game that shows it with sceAgcDcbSetFlip. Two pointers in the game's import tables
 * (imports.h finds them by name) lead through a small piece of our code in a page of its own:
 *   sceVideoOutRegisterBuffers2: notes where the game's screen buffers are, and lets the call through
 *   sceAgcDcbSetFlip:            while the window is on, puts a few fill commands before the game's own flip
 * The game's code and its files are not changed, and everything is gone when the game ends.
 *
 * That the flip is the place, how room is taken in the game's command buffer, and the words for waiting and finishing are from FGNG
 * (Swordpdf/ps5-fgng, GPL-3.0-or-later); the fill command is the one of Mesa's radv (MIT).
 * Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <sys/types.h>

#define HOOK_MAGIC 0x4b4f4f4859455631ull
#define HOOK_BUFFERS 16u
struct hook_buffer { uint64_t data, meta, format; uint32_t handle, width, height, tiling, dcc, set; };
struct hook {                                       /* the page both sides see; only `show` is written once the game runs */
    uint64_t magic;
    uint64_t fn_flip, fn_register, fn_nop, fn_size, fn_alloc, fn_map;
    volatile uint32_t show;                         /* 1: the window is on */
    volatile uint32_t registers, register_said;     /* calls seen; the console's last answer */
    volatile uint32_t flips, index, mode, handle;   /* the last flip */
    volatile uint32_t drawn, unfit, no_room;        /* flips with the window; with a buffer we do not know; without space for our commands */
    volatile uint32_t done;                         /* the last window the GPU has finished, as our code saw it */
    volatile int32_t memory_said;                   /* the console's answer when 64 KiB were asked for */
    volatile uint64_t memory;
    volatile uint64_t attribute[8];                 /* the game's description of its last registered buffers */
    struct hook_buffer buffers[HOOK_BUFFERS];
};
struct hook_place { uint64_t flip, set; };          /* the two pointers' places in the game */
/* The game, just started and not yet showing anything. 0, or the step that failed (hook.c); *page: where struct hook is in it. */
int hook_enter(pid_t game, const struct hook_place *at, uint64_t *page, int *detail);
int hook_look(pid_t game, uint64_t page, struct hook *out);     /* 1: it is ours and was read */
int hook_show(pid_t game, uint64_t page, int on);               /* 0: written */
