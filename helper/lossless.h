/* Lossless Scaling's frame generation (LSFG) in a game, from a graph pack the user made on a PC from his own copy (FGNG's builder, Swordpdf): nothing of it is part of
 * VeyAmux, and nothing of it leaves the console. The pack is a list of passes, images and shaders (fgng/common/ng_pack.h). It is laid out here once for every picture of the
 * game's turn, so that the code in the game (hook.c) runs it as it runs our own: the first half of a list for every picture, the rest when a picture came before it.
 * Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "frames.h"

#define LOSSLESS_PROGRAMS 6u                        /* the most a game's two, three or four pictures need */
#define LOSSLESS_ROOM 0x20000u                      /* a list of our own with it: 22072 words at 4K with two between (FGNG), and the changes of picture */
struct lossless { uint32_t width, height, reach; uint64_t images; };       /* the picture it is for; bytes that have to lie where the shaders reach, from the block's start; bytes anywhere: its images, and four lists */
/* the first pack in the folder that fits. 0, or why not (LOSSLESS_ in words: lossless_why) */
int lossless_open(const char *folder, struct lossless *out, char *name, size_t size);
int lossless_open_memory(void *file, size_t bytes, struct lossless *out);     /* the file is kept, and changed */
const char *lossless_why(int error);
/* the same as frames_build: `made` has lossless.reach - FRAMES_MADE bytes; far: ours, count * each of them, then the images. *lists: where the four lists of our own go */
int lossless_build(uint64_t base, uint64_t far, const uint64_t *picture, uint32_t count, uint32_t each, int ten, unsigned char *made, struct frames *out, uint64_t *lists);
