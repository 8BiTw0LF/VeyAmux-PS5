/* The way into a game's own picture, in any game that shows it with sceAgcDcbSetFlip: pointers in the import tables of the game, or of a
 * module it brought along (imports.h finds them by name), lead through a small piece of our code in room left over behind the code of either
 * (room.h). A game whose own code cannot be read, as GTA VI's, has such a module: its page tables are not needed (ViceTuner, HSgod, GPL-3.0,
 * found that room first).
 *   sceVideoOutRegisterBuffers2: notes where the game's screen buffers are
 *   sceAgcDcbSetFlip:            counts the pictures; frame generation goes in here
 * A PS4 game does it another way: sceGnmSubmitAndFlipCommandBuffers, with a list of command buffers, or sceVideoOutSubmitFlip. An old screen's
 * commands then go in as one more list, in front of the place where the console itself puts the change of picture (as VCFG does on a PS4, MIT).
 * Both let the game's call through. Instead of frame generation there can be an old screen (`crt`): the game's own picture is drawn anew as such
 * a screen shows it, just before it is shown. That adds no pictures, so it goes at any pace and with up to six of the game's; never both.
 * Without frame generation that is all; with it, the first registration also takes a block of memory and
 * adds two pictures of ours to the game's list, and a picture that is shown gets our commands in front of it (frames.h). What they do is
 * decided outside the game (director.c). None of the game's threads is borrowed, none of its code or files is changed, and all of it
 * is gone when the game ends.
 *
 * Going in with the game held by SIGSTOP, and code behind the program's own, is how FGNG (Swordpdf/ps5-fgng) and Leonida Enhanced
 * Edition (lowbit) do it, both GPL-3.0; the latter also found that a game thread borrowed with ptrace never recovers.
 * Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <sys/types.h>

#include "frames.h"
#include "protocol.h"

#define HOOK_MAGIC 0x334b4f4f48594556ull
#define HOOK_BUFFERS 6u
#define HOOK_CHUNK 1024u
#define HOOK_RESERVE 0x2000000ull                   /* graphics memory that must be left for the game: 32 MiB */
/* A game that has more than this left when it registers its screen has not taken its own yet. Some take nearly everything then (GTA VI: about 1 MiB stays,
 * as FGNG measured), so what an old screen needs comes from the other kind of memory there, which the game does not count */
#define HOOK_VAST 0x40000000ull
#define HOOK_ROOMY 0x4000000ull                     /* 64 MiB, if there are to be two of ours for one of the game's */
#define HOOK_RESERVE_ALONE 0x100000ull              /* the panel alone takes 256 KiB */
#define HOOK_LENT 0x2000000ull                      /* 32 MiB more than was given back are put on the game's account */
#define HOOK_GIVEN 0x10000000ull                    /* 256 MiB of its pool at most are given back */
#define HOOK_ASKS 16
#define HOOK_RESERVE_OLD 0x80000ull                 /* ... and in a PS4 game so much is left (Watch Dogs has 960 KiB), or of the other kind */
#define HOOK_RESERVE_FLEX 0x1000000ull              /* of the other kind, 16 MiB have to be left */
#define HOOK_RESERVE_CRT 0x800000ull                /* an old screen takes so little that 8 are enough */
enum { DOOR_PUT = 1, DOOR_GET, DOOR_CALL, DOOR_SUM };     /* SUM: `size` bytes at `at` go to memory, and are added up in `said` (door_sum) */
static inline __attribute__((always_inline)) uint64_t door_sum(const volatile uint32_t *at, uint32_t size) { uint64_t a = 1, b = 0; for (uint32_t i = 0; i < size / 4; ++i) { a += at[i]; b += a; } return a ^ b << 24; }
struct door {                                       /* one request at a time, answered by the game's own thread at its next picture */
    volatile uint32_t ask, answered;                /* a request is there when they differ */
    uint32_t kind, size;                            /* put `bytes` at `at`; get them from there; call the function at `at` with `value` */
    uint64_t at, value[5]; volatile uint64_t said;
    volatile unsigned char bytes[HOOK_CHUNK];
};
struct hook {                                       /* in the game's memory. Small: other tools need the room too */
    uint64_t magic;
    union { uint64_t fn[4]; struct { uint64_t fn_flip, fn_register, fn_pace, fn_status; }; struct { uint64_t fn_submit, fn_workload, fn_video, fn_buffers; }; };     /* what the pointers led to: a PS5 game's, a PS4 game's */
    uint64_t fn_size, fn_free;
    volatile uint32_t entered, registers, register_said;        /* calls begun and finished; the console's last answer */
    volatile uint32_t flips, index, mode;                       /* pictures; the last one */
    volatile int32_t free_said;
    volatile uint32_t handle, set, start, count;                /* the last registration that was accepted */
    volatile uint32_t sets;                         /* how many were */
    volatile uint64_t free;                         /* memory the graphics can use that the game had left at its first call */
    volatile uint64_t attribute[7];                 /* its description: [0] tiling above, [1] width above, [2] height, [4] format, [6] compression */
    volatile uint64_t data[HOOK_BUFFERS], meta[HOOK_BUFFERS];   /* its first buffers, and where their compression is noted */
    /* frame generation (frames.h): the console's functions, 0 when it is not wanted or not there */
    uint64_t fn_take, fn_map, fn_room, fn_offers, fn_configure, fn_rate, fn_neo, fn_flex;
    volatile uint64_t block;                        /* our memory in the game; 0: none (block_said, block_why) */
    volatile int32_t block_said, offers, configured, joined;    /* the console's answers: the memory; a screen of 120 Hz, and the wish for it; our pictures beside the game's */
    volatile uint32_t block_why, first;             /* first: the number of our first picture on the screen, 0: they are not there */
    /* the small panel alone, in a game that leaves no room for frame generation (alone: allowed; only: why it is so, a BLOCK_...; 0: it is not): crt is 1 then, and the block the smallest there is.
     * fn_left: how much of the other kind of memory is there, left: what it said */
    uint32_t alone, only; uint64_t fn_left; volatile uint64_t left_of;
    uint32_t flex;                                  /* 1: the block is of that other kind */
    volatile uint32_t run;                          /* 0 nothing, 1 the work without showing it, 2 shown */
    uint32_t old;                                   /* a PS4 game */
    uint32_t crt, tight;                            /* tight: the pictures are compressed; their keys are at meta, ours at keys (all "not compressed") */
    uint32_t bytes, room;                      /* 1: an old screen, not frame generation; how much memory it takes, and for how many of the game's pictures that is */
    volatile uint32_t value, last, made, shown, late, full;     /* the counter; the buffer before; pictures worked on, shown, left out as the chip was behind; no room for commands */
    /* a PS4 game: how it shows its pictures (by each of three calls), and how the last list of commands of one of them looked: how many lists, its words, where
     * the console's place in it begins (0: not found), the words there and at its end; odd: pictures left alone as that was not found */
    volatile uint32_t ways[3], lists, words, place, ends[8], odd;
    /* a PS5 game: the pace it asked for (at 60 Hz: 0 every refresh, 1 every second one); twice: 1 when the screen runs at 120 Hz now, so its wish counts double, 2 when the game saw that and asked anew */
    volatile int32_t wish; volatile uint32_t twice, half, three; uint32_t each; volatile uint32_t few, left, grows, turns;        /* few: pictures left alone as the game's list of commands had no room for ours, left: how many words it had. A list that has less than a change of picture takes (64 words) has to grow for the game itself, so it may be asked for more (`grows`, Phantom Blade Zero); any other never is: a game may end over that (Marvel's Wolverine). each: so many of ours for one of the game's are on the console's list, 1 or 2; three: both are shown, as the game makes 40 */
    volatile uint64_t keys, clear;                  /* clear: the attribute's eighth word: a colour some blocks may stand for */
    uint64_t far;                                   /* where our pictures begin: behind the block's head, or, if the third 4 GiB had no room for all of it, at another place */
    /* how the game hands its commands to the chip, only counted: by each of four calls (imports.h's FLIP_SENT), with what; how often the list with the change of picture
     * was found in one, and how many others were sent before it */
    uint64_t fn_sent[4]; volatile uint32_t sent[4]; volatile uint64_t with[4][4]; volatile uint32_t found, between;
    /* a list of our own for a game whose list is too short: our work and every change of picture go into it, and it is sent right behind the list they were meant for (as
     * Prism5 does, HSgod, GPL-3.0). own: allowed (director.c); row: so many of the game's lists were found one after the other; a game may
     * record a picture before the last one's list is sent (Phantom Blade Zero), so up to four wait in `queue`, from `gone` to `laid`: turn: where the change of picture is in the
     * game's list, at, words: ours, 0: only looked for; written: how many of ours were made, mine: were sent; missed: the game's list never came, so ours was sent without it */
    volatile uint32_t own, row, written, mine, missed, by, laid, gone; volatile struct { uint64_t turn, at, words; } queue[4];
    /* a game that takes all of the graphics memory is told of `cut` bytes less, so that ours still fits (the idea is Swordpdf's, in ps5-mvfg; Prism5's care: what does not
     * fit below that line gets all of the memory after all). asked: how often it asked for the size, was held below the line, and was let above it */
    uint64_t fn_memory[4], cut; volatile uint32_t asked[3], early_asked; volatile uint64_t wish_of[4];        /* wish_of: how much was wanted, the last times something was */
    volatile uint64_t early, early_at, early_most; volatile int32_t early_said;     /* ours is taken from behind that line before the game takes anything, so the game may have all of the rest: early bytes, 0: none */
    uint32_t own_room; uint64_t own_at, fn_open, fn_read, fn_close;
    /* so many pictures are ours for each time round of the game's: as many as it has itself, or 2 in a game with 3 that leaves little memory (they take turns then: ours before the
     * last is long gone from the screen when the game has drawn its next one). of: which of the game's pictures follows each of those two */
    uint32_t ours; volatile uint32_t of[2];         /* (turns: 1 in such a game) */
    /* a game may set its screen itself, and back to 60 Hz: it stays at 120 (Prism5 guards it the same way). outputs: how often it did, output_mode: what it asked for last */
    uint64_t fn_output, fn_vblank, fn_resolution; volatile uint32_t outputs, output_mode;
    uint64_t fn_pending, fn_look; volatile uint32_t looked[2];                     /* how often the game asked what is on the screen, and how many wait */
    /* for the small panel (panel.h), if it is wanted: at each of the game's pictures the console's count of all shown, and when the last one was */
    volatile uint32_t gauge, seen_at, seen[32][2];
    /* a PS4 game with frame generation and pictures made as large as the screen (frames_build_old). want: OLD_FRAMES, OLD_LARGE; first: ours on the console's list, as many as the game's, then, if
     * `large`, the game's own made large: these are shown in place of the game's. fg: pairs are shown (director.c: the screen may have no place for them). leave: our registration, taken back before
     * the game's next one; refused: what the console said to the large ones; slept: how often the game was held as its pictures were more than the screen takes: it cannot see that by its own
     * buffers, which are never on the screen then. more_calls: which other calls the console's library has (for the log) */
    uint32_t want; volatile uint32_t fg, large, slept; volatile int32_t refused, leave; uint64_t fn_sleep, fn_leave; uint32_t more_calls;
    /* some games finish a picture first and then ask for it themselves (sceVideoOutSubmitFlip; The Order: 1886): there our work goes to the chip as a list of its own, and once it is done
     * the pictures are asked for as the game does. fn_give: sceGnmSubmitCommandBuffers, the game's own if it has one. give_said: what it said when it would not, or OLD_SLOW: the chip was not done in
     * time, three times in a row (behind). stage: how far the last one came: 1 given to the chip, 2 taken, 3 done, 4 shown */
    uint64_t fn_give; volatile int32_t give_said; volatile uint32_t behind, stage;
    /* The chip may have the next picture of such a game already when it asks for this one, and that waits for this one to be shown (The Order: 1886; v0idFPS found the same and leaves such games alone): ours
     * behind it would wait for ever. So ours has a queue of its own, one of those for work beside the drawing, which waits for nobody: fn_queue: sceGnmMapComputeQueue, fn_ring: sceGnmDingDong. lane: its
     * number, 0: not asked yet, -1: none to be had (then the list goes as above). Its ring is the head's eight rooms for commands: each work fills one, rung counts them. lane_said: the console's last answer */
    uint64_t fn_queue, fn_ring; volatile int32_t lane, lane_said; volatile uint32_t rung;
    /* a PS4 game that waits for a refresh, or counts them, on a screen of 120 Hz: waited: how often it did either; halved: it is told of 60 a second since halved_time, when there were halved_at; hidden: how many it was never told of; waited_at: when its last wait ended */
    uint64_t fn_wait; volatile uint32_t waited[2], halved; volatile uint64_t halved_at, halved_time, hidden, waited_at; uint64_t fn_time;
    /* the same game's pace: its library knows only 0 to 2, too few for 30 a second on such a screen, so it is held itself until its picture's time has come: when the last one's was */
    volatile uint64_t held_at;
    /* other_only: nothing of the graphics memory (a game that ends when anything is taken there): the panel alone. watch: what the game asks of the graphics memory is noted: how much, of what kind, and what the console said; all_asks, all_asked: every one that it got, under 16 MiB and from there on: how many, and how much in all; free_now: how much is free in one piece, looked at now and then */
    uint32_t other_only, watch; volatile uint64_t free_now; volatile uint32_t asks, all_asks[2]; volatile uint64_t all_asked[2]; volatile uint64_t ask_of[HOOK_ASKS][2];
    /* A game may keep an account of the graphics memory it uses, and ask for no more once that reaches a limit of its own (Grand Theft Auto VI: 6236 MiB). Its code may be locked, the account is plain data: what
     * ours takes is added there (`lent`), so the game does with so much less. Only when it looks like such an account: the byte at book_on is 1, and what is in use is more than nothing and no more than the
     * most so far (book_most) and the limit. (The places, and what they are: FGNG, Swordpdf and contributors, GPL-3.0.) booked: how often it was added, more than once if the game begins its account anew;
     * book_was: what it was the first time */
    uint64_t fn_book, book, book_on, book_most, book_limit; volatile uint64_t lent, book_was; volatile uint32_t booked;
    /* Such a game takes one large pool at the start, as large as that limit, and the account only says how much of it is in use. So room for ours is made in the pool itself: when the game is refused something
     * after ours was taken, the end of its pool goes back to the console (`freed`, at most HOOK_GIVEN), it is asked again, and the account is raised by as much. fn_release: sceKernelReleaseDirectMemory,
     * fn_whose: sceKernelDirectMemoryQuery. pool: where the pool begins and ends by now; pool_most: the largest block there is, for the log; gave: how often, and what the console said last; giving: a thread is at it */
    uint64_t fn_release, fn_whose; volatile uint64_t pool[2], pool_most, freed; volatile uint32_t gave, giving; volatile int32_t gave_said;
    /* loan: a game with three pictures or more that leaves no graphics memory, but some of the other kind, which the screen cannot show: ours is drawn into the game's own picture that comes next. That one
     * has just left the screen, and the game waits for it until ours has, too. So it is told that its own picture is on the screen only once it is, not when ours is */
    volatile uint32_t loan;
    struct frames_run program[FRAMES_PROGRAMS];
    struct door door;
};
enum { BLOCK_NOT_ASKED, BLOCK_KIND, BLOCK_COMPRESSED, BLOCK_FEW, BLOCK_REFUSED, BLOCK_PLACE, BLOCK_TAKEN };    /* block_why */
enum { OLD_SLOW = -100 };                           /* give_said */
_Static_assert(HOOK_BUFFERS == FRAMES_SETS && HOOK_BUFFERS <= FRAMES_PROGRAMS, "as many pictures as there are programs");
enum { HOOK_COUNT, HOOK_FRAMES, HOOK_CRT, HOOK_OLD, HOOK_SCREEN };    /* only count the pictures; with what frame generation needs; what an old screen needs; the same in a PS4 game; only a screen of 120 Hz */
#define HOOK_OWN_ROOM 0x4000u                       /* four of them, in the last quarter of the block's head */
#define HOOK_OWN_ROW 120u
#define HOOK_SLOTS 4                                /* so many modules of a game may call the same function */
#define HOOK_ROOMS 8
#define HOOK_OPEN 24
struct hook_room { uint64_t at, size; };            /* size 0: the end of the list */
/* slot: the pointers, by function (as struct hook's fn; then fn_sent and fn_memory, which may be left out; the last only with a cut; then fn_pending and fn_output), 0: the end; code, data: rooms, the first one with a free stretch that can be read is taken; open: rooms behind any part
 * that is not code, for a game whose code is locked (every one from the store, from firmware 14.42 on): the first with a stretch is allowed what it lacks */
struct hook_place { int kind; uint64_t slot[14][HOOK_SLOTS], cut, early; struct hook_room code[HOOK_ROOMS], data[HOOK_ROOMS], open[HOOK_OPEN]; int alone; uint32_t want; int other_only; uint64_t send, book[4]; };       /* want: as struct hook's. In a PS4 game slot[4] and [5] are the pace and the question what is on the screen, [6] and [7] the wait for a refresh and how many there were; send: where it calls sceGnmSubmitCommandBuffers from, or 0; book: struct hook's book, book_on, book_most and book_limit, or 0 */
enum { HOOK_IN, HOOK_BIG, HOOK_STOP, HOOK_READ, HOOK_FUNCTIONS, HOOK_CODE, HOOK_DATA, HOOK_WRITE, HOOK_SET, HOOK_FLIP, HOOK_BUSY, HOOK_WAIT };
/* HOOK_FUNCTIONS: not linked yet, or another tool's; HOOK_BUSY: another tool holds the game right now; HOOK_WAIT: the room
 * cannot be read yet (a page of a big program is not there before it is used): try again. HOOK_IN: *data is where struct hook is */
int hook_enter(pid_t game, const struct hook_place *at, uint64_t *data, int *detail);   /* else where it stopped, with the game as it was */
/* A PS4 game whose code has less room than ours takes (Watch Dogs: 5 KB): a few lines go in first, in place of its registration of pictures. The game's own thread gets memory by them and waits
 * there, 3 s at the most, while everything else is put into that memory (hook_enter, with it as the room), and then goes on by the new pointer. hook_ask: HOOK_IN: they are there.
 * hook_asked: 1: it waits, and its pointers are the console's again; *room is HOOK_ASK_BYTES that can be run; 0: not yet; -1: it got none, and goes on as if nothing had been. hook_go: it goes on */
enum { HOOK_ASK_BYTES = 0x10000 };
int hook_ask(pid_t game, const struct hook_place *at, uint64_t *asker, int *detail);
int hook_asked(pid_t game, const struct hook_place *at, uint64_t asker, uint64_t *room);
int hook_go(pid_t game, const struct hook_place *at, uint64_t asker);
/* The guard: a few lines in place of the first function a program calls, before anything of its own has run. If everything else is in by then, the game never notices; if not, its thread waits there, `ms`
 * at the most, and then goes on whatever happens. (That a game can be held that way, without stopping the process or touching its code: nexHEN, ItsJokerZz, GPL-3.0-or-later.) It may also be asked for
 * memory while it waits, for a game with too little room of its own. hook_guard: HOOK_IN: the lines are in the game, in its smallest room that takes them; hook_guard_set: once the console has filled the
 * pointer in, it leads to them. hook_guard_at: GUARD_...; hook_guard_room: 1: HOOK_ASK_BYTES that can be run; hook_guard_go: the pointer is the console's again, and nobody waits any more */
enum { GUARD_WAITS_FOR_IT, GUARD_HOLDS, GUARD_OPEN, GUARD_ASKED, GUARD_HAS_ROOM, GUARD_LEFT };
int hook_guard(pid_t game, const struct hook_place *at, unsigned ms, uint64_t *guard, int *detail);
int hook_guard_set(pid_t game, uint64_t guard, uint64_t slot, uint64_t to);
int hook_guard_at(pid_t game, uint64_t guard);
int hook_guard_room(pid_t game, uint64_t guard, uint64_t *room);
int hook_guard_go(pid_t game, uint64_t guard, uint64_t slot);
void hook_guard_clean(pid_t game, uint64_t guard);      /* after that: its room is free again */
int hook_look(pid_t game, uint64_t data, struct hook *out);     /* 1: it is ours and was read */
int hook_send(pid_t game, uint64_t data, size_t at, const void *from, size_t size);    /* write a part of struct hook; 0: it is there */
int hook_hold(pid_t game);                          /* 0: it stands still until hook_free; HOOK_BUSY, HOOK_STOP */
void hook_free(pid_t game);
void hook_finds(int (*is)(pid_t, uint64_t, const char *), uint64_t (*where)(pid_t, const char *));      /* how a function is known, or found, that is not in the libraries it should be in */
uint64_t hook_function(pid_t game, const char *name, int twin);      /* where the console's function is in this game, 0: not there; twin 1: in the library's twin */
/* the same careful ways for shell.h: read and write (0: done; a write is read back), and a free stretch in rooms that may be run (code) or written (0: none) */
int hook_get(pid_t pid, uint64_t at, void *to, size_t size);
int hook_put(pid_t pid, uint64_t at, const void *from, size_t size);
uint64_t hook_space(pid_t pid, const struct hook_room *rooms, int right, size_t need, int code, int *detail);
int hook_alive(pid_t game);                         /* 0: gone, or on its way out: then nothing of it is touched */
const char *hook_seen(void);                        /* what the last look at the room for the code, and for the notes, found */
