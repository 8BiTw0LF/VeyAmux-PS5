/* Frame generation or an old screen in a game, decided from outside it: the code in the game (hook.h) only does as it is told, one small step at a picture.
 * The order is: look at the game's pictures, send the work there and read it back, let the chip do it unseen, compare what came out with the
 * game's own picture, and only then show it; after that, watch that the game keeps its speed. Whatever is not as it should be ends in the
 * game running as if nothing were there. Every step is in the log before the next one is taken.
 * Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <sys/types.h>

typedef void (*director_say)(const char *text);
void director_begin(pid_t game, uint64_t data, int look, director_say say);     /* the hook is in; data: where its notes are; look: 0 frame generation, else which old screen */
int director_step(unsigned ms);                     /* 1: call again soon; 2: again within a second; 0: it is over, for this game */
/* What is large goes by a file (and Lossless Scaling's pack instead of our own, if the game's block was taken for it: hook.h, reach). put: a file the game itself can open: its path there, or NULL; keep 0: it goes away */
typedef const char *(*director_put)(const void *bytes, size_t size, int keep);
void director_files(director_put put);
/* what was found out about a game the last time, so that it need not be again; NULL: nothing. learned: the same for the next time, once it has been shown for a while; NULL: not yet, or nothing new */
void director_known(const char *text);
const char *director_learned(void);
/* the small panel: how many pictures a second, over every picture that is shown */
void director_panel(int wanted);
int director_dark(void);
int director_poor(void);                            /* the game left too little graphics memory for frame generation */                            /* 1: it still waits for a first picture that is more than one colour, and has for 20 seconds or so */
