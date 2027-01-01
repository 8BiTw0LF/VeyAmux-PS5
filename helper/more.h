/* More memory for a PS4 game that runs as on a PS4 Pro: 3 GiB on top of what the console gives it (5.25 GiB and a little), so that what VeyAmux needs fits beside what the game takes. When a game
 * starts, the console's shell lays out its place (sceKernelBeginAppMount2) and then starts it; in between, one number in the kernel's data says how much is added for it. The shell's own pointer to
 * that call is led through a small piece of our code, which waits there for the one game that was named, for as long as that number is written, and is the shell's own again when the game has ended.
 * Nothing of the game, no file and none of the kernel's code is changed.
 *
 * The whole way was found by gasb07 and those who helped with NeoEnabler (github.com/gasb07/NeoEnabler, GPL-3.0-only; 14.42: kildahldev): the number, where it lies on each firmware, what has to be true
 * before it may be written, and that it stays until the game has ended. Only the firmwares it was seen to work on are here. Ours is the pointer instead of the shell's code.
 * Copyright (C) 2026 gasb07, 2027 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdint.h>
#include <sys/types.h>
#include "hook.h"

#define MORE_MAGIC 0x31304552304d4556ull
struct more_notes {                                 /* in the shell's memory */
    uint64_t magic, original, fn_sleep; char title[16];
    volatile uint32_t armed, owned;                 /* the named game is waited for; the number is ours: no other game may start before it is the console's again */
    volatile uint32_t state, claim, go;             /* MORE_...; we have seen it; done */
    volatile uint32_t calls, category, refused; volatile int32_t said;
};
enum { MORE_IDLE, MORE_MOUNTED, MORE_HELD, MORE_WENT, MORE_LATE };      /* it has its place and waits a second for us; it waits for `go`, 5 s at the most; it goes on; nobody came */
struct more_place { pid_t pid; struct hook_room code, data; uint64_t slot, function, sleep; };      /* the shell; room behind its code and data; its pointer to the call, and where the call and the sleep are */
typedef void (*more_tell)(const char *text);
int more_known(uint32_t firmware);                  /* 1: this firmware is known here */
int more_start(const struct more_place *at, const char *title, more_tell tell);     /* 1: the named game is waited for */
int more_back(const struct more_place *at, more_tell tell);     /* a helper that was started anew: what the one before it left is taken over */
int more_step(unsigned ms, int runs);               /* again and again; runs: a game is there. 1: soon again */
int more_has(void);                                 /* 1: the game that runs now has it */
