/* 120 Hz and a variable refresh rate for a game whose own file does not ask for them. When a game starts, the console's shell (SceShellCore)
 * reads the game's description from its database; two bits in attribute3 say whether the game may have a screen of 120 Hz, and whether the
 * screen may follow it. Without the first the console refuses the wish later (0x80290016). The one call that reads the description is led
 * through a small piece of our code in room left over behind the shell's own (room.h): it lets the call through, and for the one game that was
 * started with frame generation it adds the two bits to the answer. No file and no database is changed, every other game gets what it
 * always got, and the call is the shell's own again when the game has ended.
 *
 * That this call is the place, how to find it on each firmware, and where the bits are: illusionyy/ps-patch-system and its fork
 * dsancalm/ps5-force-120hz, Apache-2.0. The same patterns are used here. The place of the bits is not taken for granted: the three attributes
 * of the game, known from its own file, have to be there one after the other, or nothing is changed.
 * Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <sys/types.h>
#include "hook.h"

#define SHELL_MAGIC 0x31304c4c48534556ull
#define SHELL_FROM 0x1c0u                           /* the attributes are looked for from here on in the description */
#define SHELL_WORDS 48u
struct shell_notes {                                /* in the shell's memory */
    uint64_t magic, original;                       /* the function the call was for */
    char title[16]; uint32_t has[3], fourth, expected, words;       /* the game, its attributes; the description is the call's fourth argument, or the third; which word they should begin at */
    volatile uint32_t calls, asked, at, before, after;              /* all calls; those for this game; the word + 1 where they were (0: not found); attribute3 then, and now */
    volatile uint32_t seen[SHELL_WORDS];
};
struct shell_place { pid_t pid; uint64_t base; struct hook_room code, data; };       /* the shell; where its program is loaded; the room behind its code and data. Its code: from base to the room */
/* SHELL_IN: the way is there. SHELL_OTHER: another tool has the call, and does the same. The others: nothing was changed */
enum { SHELL_IN, SHELL_OTHER, SHELL_READ, SHELL_CALL, SHELL_HOLD, SHELL_ROOM, SHELL_WRITE };
int shell_open(const struct shell_place *at, const char *title, const uint32_t has[3], int *detail);
int shell_is_open(void);
int shell_look(struct shell_notes *out);            /* 1: read */
int shell_close(void);                              /* 1: the call is the shell's own again */
static inline uint32_t shell_wanted(uint32_t a) { const uint32_t follow = a & 0x1c0000u; return (follow && follow != 0x1c0000u ? a : (a & ~0x1c0000u) | 0x40000u) | 0x40u; }     /* (all three together: never) */
