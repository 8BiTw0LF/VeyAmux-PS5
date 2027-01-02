/* Where a running game calls the console to show a picture: found in the game's own import tables, as the kernel keeps them, so
 * no address of any game is written down here. Only read; nothing in the game is changed.
 * Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <sys/types.h>

enum { FLIP_AGC, FLIP_VIDEO, FLIP_EOP, FLIP_GNM, FLIP_GNM_WORK, FLIP_BUFFERS, FLIP_BUFFERS2, FLIP_PAD, FLIP_RATE, FLIP_STATUS, FLIP_SENT, FLIP_MEMORY = FLIP_SENT + 4, FLIP_PENDING = FLIP_MEMORY + 4, FLIP_OUTPUT, FLIP_WAITS, FLIP_ALSO = FLIP_WAITS + 4, FLIP_SUBMIT = FLIP_ALSO + 12, FLIP_QUEUE, FLIP_RING, FLIP_FIRST, FLIP_KINDS = FLIP_FIRST + 2 };       /* FLIP_SENT: the four ways to hand commands to the chip; FLIP_MEMORY: the four to ask for graphics memory; FLIP_WAITS: four a game can keep time by; FLIP_ALSO: how it takes its memory and hands over a PS4 game's commands, only for the log; FLIP_FIRST: the first two things a program calls at all, before anything of its own (hook.h: the guard) */
extern const char *const import_names[FLIP_KINDS];
struct import {
    int kind, system;                               /* system: the module is the console's own, not the game's */
    char module[64];
    uint64_t base, slot, target;                    /* slot: the pointer the calls go through; 0: imported, but no slot was found */
    uint64_t raw, size;                             /* as the table has it, and how large the module is (for the log) */
    int linked;                                     /* the slot points out of the module: the console has filled it in */
};
/* How many were found (at most `most` are given), or -1: the tables could not be read. modules: how many were looked through. IMPORTS_PROGRAM:
 * just the game's own program, the first in the list; the rest of the list is not touched (it changes while a game starts). */
enum { IMPORTS_ALL, IMPORTS_PROGRAM, IMPORTS_OWN };  /* the last: the program and the modules it brought along, not the console's. Only while the game is held still */
/* Some older PS4 games are made for one place (0x400000 most often), and their tables count from 0, not from where the program begins. at: where the first part of its file wants to lie; 0: anywhere */
void imports_lowest(uint64_t at);
int imports_find(pid_t pid, struct import *out, int most, int *modules, int which);
/* Where the tables do not tell: the pointers themselves, in the written part of the program and of the modules it brought along, by where the console's functions are (target: by
 * kind, two for the libraries that have a twin; 0: not wanted). It is known that way whatever the tables look like (the idea is edgar1016's, illusionyy/ps-patch-system). read: how many KiB were
 * looked through, dark: how many could not be. As `out` of imports_find, all of them linked */
enum { IMPORTS_TWINS = 2 };
int imports_search(pid_t pid, uint64_t target[FLIP_KINDS][IMPORTS_TWINS], struct import *out, int most, unsigned *read, unsigned *dark);
/* The console's own libraries, whatever they are called: a PS4 game gets others than a PS5 one, and an old one others again.
 * imports_console: 2 when `at` is what one of them has under that name, 1 when it only lies in one, 0 when it is somewhere else (not linked yet, or another tool's). imports_function: where the first
 * that has it has it, 0: none. module: which one. imports_consoles: the names of those with one of the words in them */
int imports_console(pid_t pid, uint64_t at, const char *name, char module[64]);
uint64_t imports_function(pid_t pid, const char *name, char module[64]);
void imports_consoles(pid_t pid, const char *const *words, char *to, size_t size);
struct own { uint64_t base; char path[128]; };      /* a module the game brought along, as "sce_module/libc.prx": from the game's folder on, or its name alone */
int imports_own(pid_t pid, struct own *out, int most);          /* the program itself comes first, as "eboot.bin"; only while the game is held still */
