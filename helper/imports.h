/* Where a running game calls the console to show a picture: found in the game's own import tables, as the kernel keeps them, so
 * no address of any game is written down here. Only read; nothing in the game is changed.
 * Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <sys/types.h>

enum { FLIP_AGC, FLIP_VIDEO, FLIP_EOP, FLIP_GNM, FLIP_GNM_WORK, FLIP_BUFFERS, FLIP_BUFFERS2, FLIP_PAD, FLIP_KINDS };
extern const char *const import_names[FLIP_KINDS];
struct import {
    int kind, system;                               /* system: the module is the console's own, not the game's */
    char module[64];
    uint64_t base, slot, target;                    /* slot: the pointer the calls go through; 0: imported, but no slot was found */
    int linked;                                     /* the slot points out of the module: the console has filled it in */
};
/* How many were found (at most `most` are given), or -1: the tables could not be read. modules: how many were looked through. main_only:
 * just the game's own program, the first in the list; the rest of the list is not touched (it changes while a game starts). */
int imports_find(pid_t pid, struct import *out, int most, int *modules, int main_only);
