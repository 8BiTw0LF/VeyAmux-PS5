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
#define INSIDE_VERSION 6u                            /* up it when the injected code changes, so a running older one is replaced */
struct inside {                                     /* the page both sides see */
    uint32_t magic, version, beats, buttons, error;          /* beats: grows as long as the thread lives; buttons: 0 while a system menu is up */
    int32_t handle, user, created, quiet;           /* created: pthread_create's answer; quiet: 1 stops the reading */
    int (*user_of)(int *);
    int (*open)(int, int, int, const void *);
    int (*handle_of)(int, int, int);
    int (*read)(int, void *);
    int (*close)(int);
    int (*rest)(uint32_t);
    int (*thread)(void *, const void *, void *(*)(void *), void *);
    uint64_t id;
    /* reading the interface to see what drawing a menu needs: filled in once, nothing is changed (inside_loop) */
    int32_t probe, probed;                            // probe: do it; probed: done
    uint32_t found;                                   // one bit a thing found (inside.c lists them)
    uint64_t guard;                                   // the "main thread only" check's code, 0 if not found
    uint8_t guard_bytes[16];
    void *(*root_domain)(void);
    void *(*thread_attach)(void *);
    void *(*domain)(void);
    void *(*assembly_open)(void *, const char *);
    void *(*assembly_image)(void *);
    void *(*class_from)(void *, const char *, const char *);
    void *(*method_from)(void *, const char *, int);
    void *(*compile)(void *);
    void *(*property_from)(void *, const char *);
    void *(*property_get)(void *);                    // mono_property_get_get_method
    void *(*property_set)(void *);                    // mono_property_get_set_method
    void *(*runtime_invoke)(void *, void *, void **, void **);
    void *(*string_new)(void *, const char *);
    void *(*object_new)(void *, void *);
    void (*object_init)(void *);
    void *(*object_unbox)(void *);
    // drawing: a window over the game. want_draw asks for it; guard_off says the "main thread" check is lifted; drawn/draw_step report back
    int32_t want_probe, probe_stage;                  // want_probe: do the Mono look-up now (only when the user asks); probe_stage: how far it got
    int32_t want_draw, guard_off, drawn, draw_step;
    void *saved_domain, *saved_pui, *saved_appsys;    // from the probe, for the draw
    float win_x, win_y, col_r, col_g, col_b, col_a;   // the title's place and colour (set on this side: no float constants in the injected code)
    char pui_dll[96], appsys_dll[96], core_dll[96];   // where the interface's own assemblies live
    char text[768];                                   // the class and method names, NUL between, filled on this side (inside.c sets the order)
};
/* 0, or where it stopped (the numbers are in inside.c); page: where struct inside is in that process. */
int inside_enter(pid_t shell, uint64_t *page, int *detail, int probe);   // probe: also read what a menu needs
int inside_look(pid_t shell, uint64_t page, struct inside *out);   /* 1: it is ours and was read */
int inside_debug(void);                              /* lets this program stop and look into others; 0, or what was refused */
