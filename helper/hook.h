/* The way into a game's own picture, in any game that shows it with sceAgcDcbSetFlip: two pointers in the game's import tables
 * (imports.h finds them by name) lead through a small piece of our code in room the game leaves over (room.h).
 *   sceVideoOutRegisterBuffers2: notes where the game's screen buffers are
 *   sceAgcDcbSetFlip:            counts the pictures; frame generation goes in here
 * Both let the game's call through as it is. None of the game's threads is borrowed, none of its code or files is changed, and all of it
 * is gone when the game ends.
 *
 * Going in with the game held by SIGSTOP, and code behind the program's own, is how FGNG (Swordpdf/ps5-fgng) and Leonida Enhanced
 * Edition (lowbit) do it, both GPL-3.0; the latter also found that a game thread borrowed with ptrace never recovers.
 * Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <sys/types.h>

#define HOOK_MAGIC 0x324b4f4f48594556ull
#define HOOK_BUFFERS 6u
struct hook {                                       /* in the game's memory; written there by our code, only read from here. Small: other tools need the room too */
    uint64_t magic, fn_flip, fn_register, fn_size, fn_free;
    volatile uint32_t entered, registers, register_said;        /* calls begun and finished; the console's last answer */
    volatile uint32_t flips, index, mode;                       /* pictures; the last one */
    volatile int32_t free_said;
    volatile uint32_t handle, set, start, count;                /* the last registration that was accepted */
    uint32_t unused;
    volatile uint64_t free;                         /* memory the graphics can use that the game had left at its first call */
    volatile uint64_t attribute[7];                 /* its description: [0] tiling above, [1] width above, [2] height, [4] format, [6] compression */
    volatile uint64_t data[HOOK_BUFFERS], meta[HOOK_BUFFERS];   /* its first buffers, and where their compression is noted */
};
struct hook_place { uint64_t flip, set, code, code_room, data, data_room; };    /* the rooms; hook_enter looks for a free stretch in each */
enum { HOOK_IN, HOOK_BIG, HOOK_STOP, HOOK_READ, HOOK_FUNCTIONS, HOOK_CODE, HOOK_DATA, HOOK_WRITE, HOOK_SET, HOOK_FLIP, HOOK_BUSY, HOOK_WAIT };
/* HOOK_FUNCTIONS: not linked yet, or another tool's; HOOK_BUSY: another tool holds the game right now; HOOK_WAIT: the room
 * cannot be read yet (a page of a big program is not there before it is used): try again, the game was not even stopped. HOOK_IN: *data is where struct hook is */
int hook_enter(pid_t game, const struct hook_place *at, uint64_t *data, int *detail);   /* else where it stopped, with the game as it was */
int hook_look(pid_t game, uint64_t data, struct hook *out);     /* 1: it is ours and was read */
int hook_alive(pid_t game);                         /* 0: gone, or on its way out: then nothing of it is touched */
const char *hook_seen(void);                        /* what the last look at the room for the code, and for the notes, found */
