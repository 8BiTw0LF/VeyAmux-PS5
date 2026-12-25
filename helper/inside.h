/* The controller while a game is in front. A program of its own is refused it (scePadOpen: 0x809b0081); the console's own interface,
 * SceShellUI, which lies over every game, is not. One small thread of ours is started there: it reads the controller 30 times a
 * second into a page of ours and does nothing else. The game is not touched, no function of the console is changed, nothing is
 * written to disk but a note of where the page is, and all of it is gone when the console restarts.
 *
 * The way in is that of ps5-dualsense-overlay (erickdavestech) and Common FPS for PS5 (porhe911), with pt.c from shsrv (John
 * Tornblom), all GPL-3.0-or-later. That the controller can be read there: EnriqueWood's test on a PS5 Pro.
 *
 * Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <sys/types.h>

#define INSIDE_MAGIC 0x56455931u
struct inside {                                     /* the page both sides see */
    uint32_t magic, beats, buttons, error;          /* beats: grows as long as the thread lives; buttons: 0 while a system menu is up */
    int32_t handle, user, created, quiet;           /* created: pthread_create's answer; quiet: 1 stops the reading */
    int (*user_of)(int *);
    int (*open)(int, int, int, const void *);
    int (*handle_of)(int, int, int);
    int (*read)(int, void *);
    int (*close)(int);
    int (*rest)(uint32_t);
    int (*thread)(void *, const void *, void *(*)(void *), void *);
    uint64_t id;
};
/* 0, or where it stopped (the numbers are in inside.c); page: where struct inside is in that process. */
int inside_enter(pid_t shell, uint64_t *page, int *detail);
int inside_look(pid_t shell, uint64_t page, struct inside *out);   /* 1: it is ours and was read */
