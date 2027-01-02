/* veyamuxd - VeyAmux's helper on the console: a payload that lists the installed games, hands over their pictures and
 * starts the one picked in VeyAmux (helper/protocol.h). It answers only this console, reads only the console's own list of
 * installed titles (/user/app, /user/appmeta), changes nothing in them, and starts a game the way the home screen does: a game the
 * console will not start is not started.
 *
 * On a PC (VEYD_HOST) it serves a folder made like the console's, for tests.
 *
 * Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later */
#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#ifndef VEYD_HOST
#include <sys/sysctl.h>
#include <ps5/kernel.h>
#include "careful.h"
#include "director.h"
#include "hook.h"
#include "imports.h"
#include "room.h"
#include "shell.h"
#endif
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "protocol.h"

static const char *root = "";                       /* "" on the console */
static char pending[VEYD_TITLE + 1];                /* the game to start when VeyAmux is gone */
static int pending_ticks, pending_fg, pending_panel;                /* pending_fg: 1 with frame generation, 1 + n with old screen n, 10 + hook.h's OLD_... in a PS4 game */

static void note(const char *format, ...) __attribute__((format(printf, 1, 2)));
static void note(const char *format, ...) { va_list a; va_start(a, format); printf("[veyamuxd] "); vprintf(format, a); printf("\n"); va_end(a); fflush(stdout); }

#include "nexhen.h"
/* while no game runs */
static void nexhen_rest(void) { static int wait; if (wait) { --wait; return; } if (!pending[0] && nexhen_back()) wait = 30; }

#ifndef VEYD_HOST
/* libSceSystemService and libSceUserService, through the SDK's stubs */
typedef struct { uint32_t size; int32_t user_id; uint32_t app_opt; uint64_t crash_report; uint64_t check_flag; } launch_param;
extern int sceUserServiceInitialize(void *);
extern int sceUserServiceGetForegroundUser(int *);
extern uint32_t sceLncUtilGetAppIdOfRunningBigApp(void);
extern int sceLncUtilGetAppTitleId(uint32_t, char *);
extern int sceLncUtilLaunchApp(const char *, const char *argv[], launch_param *);
static int running(char *id, size_t size) {
    char buffer[64] = { 0 }; const uint32_t app = sceLncUtilGetAppIdOfRunningBigApp();
    id[0] = 0;
    if (app == 0 || app == 0xffffffffu || sceLncUtilGetAppTitleId(app, buffer) != 0) return 0;
    snprintf(id, size, "%.31s", buffer);
    return 1;
}
static int launch(const char *id) {
    int user = -1; launch_param p; memset(&p, 0, sizeof(p));
    if (sceUserServiceGetForegroundUser(&user) != 0) return -1;
    p.size = (uint32_t)sizeof(p); p.user_id = user;
    return sceLncUtilLaunchApp(id, NULL, &p);
}
#else
static int running(char *id, size_t size) { (void)size; id[0] = 0; return 0; }
static int launch(const char *id) { note("would start %s", id); return 0; }
#endif

/* ---- frame generation: the way into a game while it starts (hook.h). Only for a game that was started with it; every other one is not
 * touched at all. The way in is hook.h, what is done there director.h. What happened is in /data/veyamux/games.log, which VeyAmux
 * copies into its own log. */
#ifndef VEYD_HOST
static void game_name(const char *id, char *out, size_t size);
static long long game_screen(const char *id);
static void record(const char *format, ...) __attribute__((format(printf, 1, 2)));
static void record(const char *format, ...) {
    char text[600]; va_list a; va_start(a, format); vsnprintf(text, sizeof(text), format, a); va_end(a); note("%s", text);
    struct stat st; const int fresh = stat("/data/veyamux/games.log", &st) != 0 || st.st_size > (1 << 18); FILE *f = fopen("/data/veyamux/games.log", fresh ? "w" : "a");
    if (f) { fprintf(f, "%s\n", text); fflush(f); fsync(fileno(f)); fclose(f);   /* (on the disk before the next step: it must outlive the console) */ if (fresh) chmod("/data/veyamux/games.log", 0666); }
}
extern int sceKernelGetAppInfo(pid_t, void *);
static int is_title(pid_t pid, const char *id) {    /* (other programs are called eboot.bin too) */
    char info[0x100] = { 0 }; if (sceKernelGetAppInfo(pid, info) != 0) return 0;
    for (size_t i = 0; i + VEYD_TITLE <= sizeof(info); ++i) if (memcmp(info + i, id, VEYD_TITLE) == 0) return 1;
    return 0;
}
static pid_t process(const char *id) {              /* the game with this title id, -1: it does not run */
    int name[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0 }; size_t size = 0; pid_t found = -1;
    if (sysctl(name, 4, NULL, &size, NULL, 0) != 0) return -1;
    size += 1 << 16; unsigned char *all = malloc(size); if (!all) return -1;
    if (sysctl(name, 4, all, &size, NULL, 0) == 0)
        for (size_t at = 0; at + 464 <= size;) {        /* the console's kinfo_proc: size, pid at 72, name at 447 */
            int length, pid; memcpy(&length, all + at, 4); if (length < 464 || at + (size_t)length > size) break;
            memcpy(&pid, all + at + 72, 4); if (strcmp((const char *)all + at + 447, "eboot.bin") == 0 && is_title(pid, id) && hook_alive(pid)) found = pid;
            at += (size_t)length;
        }
    free(all); return found;
}
enum { FG_OFF, FG_START, FG_LINK, FG_ASK, FG_SET, FG_RUNS };
static struct { char id[VEYD_TITLE + 1]; int vast, look_of, state, tries, waits, said, again, placed, searched, gives, queues; unsigned ms, age, next, look; uint64_t asker; pid_t game; struct hook_place at; uint64_t data; uint32_t flips; int busy; uint64_t guard, guard_slot; int guarded, guard_was, cleaned; unsigned guard_until; } fg;
static int room_of(const char *id, const char *file, uint64_t base, struct hook_place *at, int *codes, int *datas) {     /* from the head of the file */
    static const char *const places[] = { "/mnt/sandbox/%s_000/app0/%s", "/mnt/sandbox/%s_001/app0/%s", "/system_ex/app/%s/%s", "/user/app/%s/%s" };
    int said = -9;
    for (size_t i = 0; i < sizeof(places) / sizeof(places[0]); ++i) {
        char path[256]; unsigned char head[0x2000]; struct room code, data; snprintf(path, sizeof(path), places[i], id, file); FILE *f = fopen(path, "rb"); if (!f) continue;
        const size_t n = fread(head, 1, sizeof(head), f); fclose(f); const int e = room_find(head, n, &code, &data);
        if (!fg.waits) record("fg: %s: %d; room behind the code %llx (%llu), behind the data %llx (%llu)", path, e, (unsigned long long)code.at, (unsigned long long)code.size, (unsigned long long)data.at, (unsigned long long)data.size);
        if (e != 0 && e != -4) { said = e; continue; }
        if (code.size && *codes < HOOK_ROOMS) at->code[(*codes)++] = (struct hook_room){ base + code.at, code.size };
        if (data.size && *datas < HOOK_ROOMS) at->data[(*datas)++] = (struct hook_room){ base + data.at, data.size };
        if (!veyd_ps4(id)) { struct room more[8]; const int others = room_others(head, n, more, 8); int to = 0; while (to < HOOK_OPEN && at->open[to].size) ++to;      /* (a PS4 game's code is never locked) */
            for (int k = 0; k < others && to < HOOK_OPEN; ++k) { at->open[to++] = (struct hook_room){ base + more[k].at, more[k].size }; if (!fg.waits) record("fg:   behind a part that is not code: %llx (%llu)", (unsigned long long)more[k].at, (unsigned long long)more[k].size); } }
        return 0;
    }
    return said;
}
/* a program that was made for one place: its tables count from 0 (imports.h) */
static void fg_place(void) {
    static const char *const places[] = { "/mnt/sandbox/%s_000/app0/eboot.bin", "/mnt/sandbox/%s_001/app0/eboot.bin", "/system_ex/app/%s/eboot.bin", "/user/app/%s/eboot.bin" }; uint64_t at = 0;
    for (size_t i = 0; i < sizeof(places) / sizeof(places[0]); ++i) { char path[256]; unsigned char head[0x2000]; snprintf(path, sizeof(path), places[i], fg.id); FILE *f = fopen(path, "rb"); if (!f) continue; const size_t n = fread(head, 1, sizeof(head), f); fclose(f); at = room_lowest(head, n); if (at) record("fg: this program is made for one place, %llx", (unsigned long long)at); fg.placed = 1; break; }
    imports_lowest(at);
}
/* the console's libraries by what is in them, whatever they are called */
static int console_is(pid_t game, uint64_t at, const char *name) {
    static uint64_t said; char module[64]; const int is = imports_console(game, at, name, module);
    if (is && said != at) { said = at; record("fg: %s is %s of %s", name, is > 1 ? "that" : "something", module); } return is;
}
static uint64_t console_has(pid_t game, const char *name) { char module[64]; return imports_function(game, name, module); }
static void console_names(void) { static const char *const words[] = { "Gnm", "VideoOut", "Agc", "kernel", NULL }; char text[400]; imports_consoles(fg.game, words, text, sizeof(text)); record("fg: the console's libraries here:%s", text); }
/* the guard (hook.h) is let go: the game goes on, whatever has become of it */
static void fg_unguard(void) {
    static const char *const was[] = { "ours was in before it came there", "it waited there for ours", "nobody waited", "it waited there for ours", "it waited there for ours, and gave it room", "it went on by itself" };
    if (!fg.guard) return; const int at = hook_guard_at(fg.game, fg.guard), went = hook_guard_go(fg.game, fg.guard, fg.guard_slot); fg.guard_was = at;
    record("fg: the game's first call, %u ms after it was seen: %s (%d)", fg.age, at >= 0 && at <= GUARD_LEFT ? was[at] : "?", went); fg.guard = 0;
}
static void fg_end(const char *why, int number) { fg_unguard(); record("fg: %s (%d)", why, number); fg.state = FG_OFF; }
static const char *const looks[] = { "frame generation", "CRT-Geom", "CRT-Lottes", "CRT-Easymode", "zfast-CRT", "LCD" };
/* Games that need all of the memory themselves: they stayed dark when frame generation took some of it before them. The next time they are left alone */
#define FULL "/data/veyamux/full_memory.txt"
/* 0: no, 1: nothing is taken of the graphics memory, only of the other kind, 2: not even that worked (" never"). GTA VI takes 6236 MiB in one piece and all but 1 MiB of the rest, so for it that is known from the start */
static int is_full(const char *id) { char line[32]; int found = !strcmp(id, "PPSA01547") || !strcmp(id, "PPSA38500"); FILE *f = fopen(FULL, "r"); while (f && fgets(line, sizeof(line), f)) if (strncmp(line, id, VEYD_TITLE) == 0) { const int now = strstr(line, " never") ? 2 : 1; if (now > found) found = now; } if (f) fclose(f); return found; }
static void set_full(const char *id, int never) { if (is_full(id) > never) return; FILE *f = fopen(FULL, "a"); if (!f) return; fprintf(f, "%s%s\n", id, never ? " never" : ""); fclose(f); chmod(FULL, 0666); }
/* Games that take all of the graphics memory: the next time they are told of a little less, so that frame generation fits. If a game does not start then, never again */
/* games that keep an account of the graphics memory they use (hook.h: book), by where two of their pointers lie: another version of the game has them elsewhere, and is left alone. The places are FGNG's
 * (Swordpdf and contributors, GPL-3.0; games/gta6/game.c). A game that ended early or stayed dark with it is noted in FULL as " pool", and goes without from then on */
static const struct { char id[2][VEYD_TITLE + 1]; const char *version; uint64_t flip, buffers, book, on, most, limit; } accounts[] = {
    { { "PPSA01547", "PPSA38500" }, "01.003.001", 0xa3477b8, 0xa346b20, 0xe479a70, 0xe479a68, 0xe2d9a78, 0x185c00000 },
    { { "PPSA01547", "PPSA38500" }, "01.002.001", 0xa3eb6c0, 0xa3eaa28, 0xe55d3a0, 0xe55d398, 0xe3bd3f8, 0x185c00000 } };
static int account_bad(const char *id) { char line[32]; int found = 0; FILE *f = fopen(FULL, "r"); while (f && fgets(line, sizeof(line), f)) found |= strncmp(line, id, VEYD_TITLE) == 0 && strstr(line, " pool"); if (f) fclose(f); return found; }
static void set_account_bad(const char *id) { FILE *f = fopen(FULL, "a"); if (!f) return; fprintf(f, "%s pool\n", id); fclose(f); chmod(FULL, 0666); }

/* games that ended at once after they had waited at the guard: they start as before from then on */
#define NO_GUARD "/data/veyamux/no_guard.txt"
static int guard_bad(const char *id) { char line[32]; int found = 0; FILE *f = fopen(NO_GUARD, "r"); while (f && fgets(line, sizeof(line), f)) found |= strncmp(line, id, VEYD_TITLE) == 0; if (f) fclose(f); return found; }
static void set_guard_bad(const char *id) { FILE *f = fopen(NO_GUARD, "a"); if (!f) return; fprintf(f, "%s\n", id); fclose(f); chmod(NO_GUARD, 0666); }
#define TIGHT "/data/veyamux/tight_memory.txt"
#define TIGHT_CUT (256ull << 20)
static int is_tight(const char *id) { char line[32]; int found = 0; FILE *f = fopen(TIGHT, "r"); while (f && fgets(line, sizeof(line), f)) if (strncmp(line, id, VEYD_TITLE) == 0 && found >= 0) found = strstr(line, " left") ? -1 : 1; if (f) fclose(f); return found; }      /* (older versions wrote " firm", " no", " never" and " alone" for ways that are gone or took more) */
static void set_tight(const char *id, const char *how) { FILE *f = fopen(TIGHT, "a"); if (!f) return; fprintf(f, "%s%s\n", id, how); fclose(f); chmod(TIGHT, 0666); }
/* What was found out about a game's pictures, so that frame generation is there at once the next time: a line for each game, the last one counts */
#define KNOWN "/data/veyamux/known_games.txt"
static const char *known_of(const char *id) { static char found[64]; char line[96]; found[0] = 0; FILE *f = fopen(KNOWN, "r"); while (f && fgets(line, sizeof(line), f)) if (strncmp(line, id, VEYD_TITLE) == 0 && line[VEYD_TITLE] == ' ') snprintf(found, sizeof(found), "%.60s", line + VEYD_TITLE + 1); if (f) fclose(f); return found[0] ? found : NULL; }
static void set_known(const char *id, const char *what) { FILE *f = fopen(KNOWN, "a"); if (!f) return; fprintf(f, "%s %s\n", id, what); fclose(f); chmod(KNOWN, 0666); }
static const char *fg_put(const void *bytes, size_t size, int keep) {     /* a file in the game's own part of the disk, for as long as it is read */
    static const char *const places[] = { "", "/download0", "/temp0" }; static char path[160], seen[64];
    if (path[0]) { unlink(path); path[0] = 0; }
    if (!keep) return NULL;
    for (int k = 0; k < 6; ++k) { snprintf(path, sizeof(path), "/mnt/sandbox/%s_%03d%s/veyamux-work.bin", fg.id, k / 3, places[k % 3]); FILE *const f = fopen(path, "wb"); if (!f) continue; const size_t n = fwrite(bytes, 1, size, f); if (fclose(f) == 0 && n == size) { chmod(path, 0644); snprintf(seen, sizeof(seen), "%s/veyamux-work.bin", places[k % 3]); return seen; } unlink(path); }
    path[0] = 0; return NULL;
}
static void fg_begin(const char *id, int how) { char name[256]; memset(&fg, 0, sizeof(fg)); if (how == 1 && !veyd_ps4(id) && (is_full(id) == 1 || is_tight(id) < 0)) { fg.at.other_only = 1; record("---- %s: it needs all of the graphics memory itself: nothing of it is taken, and what it asks for is noted (%s)", id, FULL); } else if (how == 1 && !veyd_ps4(id) && is_tight(id) > 0) { fg.at.cut = TIGHT_CUT; fg.at.early = ((uint64_t)frames_bytes(3840, 2160, 2) + 2 * frames_keys(3840, 2160) + 0x1ffff) & ~0x1ffffull; record("---- %s: %llu MiB of the graphics memory are taken before the game takes the rest (%s)", id, (unsigned long long)fg.at.early >> 20, TIGHT); } fg.at.alone = how == 1 && pending_panel; if (how >= 10) { fg.at.want = (uint32_t)how - 10; how = 1; } else if (how == 1 && veyd_ps4(id)) fg.at.want = OLD_FRAMES; if (veyd_ps4(id)) fg.at.want |= OLD_SCREEN | (how ? 0 : OLD_ONLY); fg.look_of = how - 1; fg.at.kind = veyd_ps4(id) ? HOOK_OLD : !how ? HOOK_SCREEN : how > 1 ? HOOK_CRT : HOOK_FRAMES; snprintf(fg.id, sizeof(fg.id), "%s", id); fg.state = FG_START; game_name(id, name, sizeof(name)); record("---- %s (%s), firmware %08x: %s; attribute3 %llx", id, name, kernel_get_fw_version(), how ? looks[fg.look_of] : "120 Hz", (unsigned long long)game_screen(id)); }
static int fg_full(const char *id) { if (is_full(id) < 2) return 0; record("---- %s: it needs all of the memory itself, so it starts without frame generation (%s)", id, FULL); return 1; }
static int fg_quick(void) { return fg.state == FG_START || fg.state == FG_LINK || fg.state == FG_ASK || (fg.state != FG_OFF && fg.busy == 1); }
static void fg_told(const char *text) { record("%s", text); }
/* the pointers among `all` that this kind of game needs. 2: all there and linked, 1: not linked yet, 0: they are not all there */
static void add_slot(int k, uint64_t slot) { int to = 0; while (to < HOOK_SLOTS && fg.at.slot[k][to] && fg.at.slot[k][to] != slot) ++to; if (to < HOOK_SLOTS) fg.at.slot[k][to] = slot; }
static void fg_account(const struct import *all, int n) {
    if (fg.at.kind != HOOK_FRAMES || fg.at.book[0] || account_bad(fg.id)) return;
    for (size_t k = 0; k < sizeof(accounts) / sizeof(accounts[0]); ++k) {
        uint64_t base = 0; int flip = 0, buffers = 0; if (strcmp(fg.id, accounts[k].id[0]) && strcmp(fg.id, accounts[k].id[1])) continue;
        for (int i = 0; i < n; ++i) if (!all[i].system && all[i].slot && all[i].linked) { if (all[i].kind == FLIP_AGC && all[i].slot - all[i].base == accounts[k].flip) { flip = 1; base = all[i].base; } if (all[i].kind == FLIP_BUFFERS2 && all[i].slot - all[i].base == accounts[k].buffers) buffers = 1; }
        uint64_t used = 0, most = 0; unsigned char on = 0; if (!flip || !buffers || careful_read(fg.game, base + accounts[k].book, &used, 8) || careful_read(fg.game, base + accounts[k].most, &most, 8) || careful_read(fg.game, base + accounts[k].on, &on, 1) || on > 1 || used > accounts[k].limit || most > accounts[k].limit) continue;
        fg.at.book[0] = base + accounts[k].book; fg.at.book[1] = base + accounts[k].on; fg.at.book[2] = base + accounts[k].most; fg.at.book[3] = accounts[k].limit;
        record("fg: version %s: it keeps an account of its graphics memory (%llu MiB now, %llu at most, %d), and room for ours is made in its pool", accounts[k].version, (unsigned long long)used >> 20, (unsigned long long)accounts[k].limit >> 20, on); return;
    }
    if (is_full(fg.id) && (!strcmp(fg.id, accounts[0].id[0]) || !strcmp(fg.id, accounts[0].id[1])) && !fg.tries) {
        uint64_t flip = 0, buffers = 0; for (int i = 0; i < n; ++i) if (!all[i].system && all[i].slot) { if (all[i].kind == FLIP_AGC) flip = all[i].slot - all[i].base; if (all[i].kind == FLIP_BUFFERS2) buffers = all[i].slot - all[i].base; }
        record("fg: a version of this game whose account is not known (its pointers lie at %llx and %llx): no frame generation", (unsigned long long)flip, (unsigned long long)buffers);
    }
}
static int fg_slots(const struct import *all, int n) {
    static const int kinds[2][4] = { { FLIP_AGC, FLIP_BUFFERS2, FLIP_RATE, FLIP_STATUS }, { FLIP_GNM, FLIP_GNM_WORK, FLIP_VIDEO, FLIP_BUFFERS } }; const int old = fg.at.kind == HOOK_OLD; int linked = 1; memset(fg.at.slot, 0, sizeof(fg.at.slot)); fg.at.send = 0;
    for (int i = 0; i < n; ++i) for (int k = 0; k < 4; ++k) if (all[i].kind == kinds[old][k] && all[i].slot && !all[i].system) { add_slot(k, all[i].slot); linked &= all[i].linked; }
    if (old && fg.at.want) for (int i = 0; i < n; ++i) if ((all[i].kind == FLIP_RATE || all[i].kind == FLIP_STATUS || all[i].kind == FLIP_PENDING) && all[i].slot && !all[i].system) { add_slot(all[i].kind == FLIP_RATE ? 4 : all[i].kind == FLIP_STATUS ? 5 : 12, all[i].slot); linked &= all[i].linked; }
    if (old && fg.at.want) for (int i = 0; i < n; ++i) if (all[i].kind == FLIP_SUBMIT && all[i].slot && all[i].linked && !all[i].system) fg.at.send = all[i].slot;
    if (old && fg.at.want) for (int i = 0; i < n; ++i) if ((all[i].kind == FLIP_WAITS || all[i].kind == FLIP_WAITS + 3) && all[i].slot && !all[i].system) { add_slot(all[i].kind == FLIP_WAITS ? 6 : 7, all[i].slot); linked &= all[i].linked; }
    if (!old) for (int i = 0; i < n; ++i) if (all[i].kind >= FLIP_SENT && all[i].kind < FLIP_WAITS && (all[i].kind < FLIP_MEMORY || all[i].kind >= FLIP_PENDING || fg.at.cut || fg.at.other_only || fg.at.book[0]) && all[i].slot && !all[i].system && all[i].linked) add_slot(4 + all[i].kind - FLIP_SENT, all[i].slot);
    if (old ? !fg.at.slot[3][0] || !(fg.at.slot[0][0] || fg.at.slot[1][0] || fg.at.slot[2][0]) : !fg.at.slot[0][0] || !fg.at.slot[1][0]) return 0;
    return linked ? 2 : 1;
}
/* The tables name what the game calls, or do not even do that, but not where: then the pointers themselves are looked for, and stand in for those that are missing. How many there are now */
static int fg_search(struct import *all, int n, int most) {
    static struct import more[64]; uint64_t target[FLIP_KINDS][IMPORTS_TWINS] = { { 0 } }; unsigned read = 0, dark = 0; int has[FLIP_KINDS] = { 0 }, there = 0, took = 0;
    const uint32_t both = 1u << FLIP_RATE | 1u << FLIP_STATUS | 1u << FLIP_PENDING, wants = both | (fg.at.kind == HOOK_OLD ? 1u << FLIP_GNM | 1u << FLIP_GNM_WORK | 1u << FLIP_VIDEO | 1u << FLIP_BUFFERS | 1u << FLIP_WAITS | 1u << (FLIP_WAITS + 3) : 1u << FLIP_AGC | 1u << FLIP_BUFFERS2 | 1u << FLIP_OUTPUT);
    for (int i = 0; i < n; ++i) if (!all[i].system && all[i].slot && all[i].linked) has[all[i].kind] = 1;
    for (int k = 0; k < FLIP_KINDS; ++k) if (!has[k] && k < 32 && (wants >> k & 1)) for (int q = 0; q < IMPORTS_TWINS; ++q) { target[k][q] = hook_function(fg.game, import_names[k], q); there += target[k][q] != 0; }
    const int found = there ? imports_search(fg.game, target, more, 64, &read, &dark) : 0;
    for (int i = 0; i < found; ++i) { int at = -1; for (int j = 0; j < n && at < 0; ++j) if (all[j].kind == more[i].kind && !all[j].system && !(all[j].slot && all[j].linked)) at = j; if (at < 0) { if (n >= most) break; at = n++; } all[at] = more[i]; ++took; }
    if (!fg.searched++ || took) { char text[300] = ""; size_t m = 0; for (int i = 0; i < found && m < sizeof(text); ++i) m += (size_t)snprintf(text + m, sizeof(text) - m, " %s (%s+%llx)", import_names[more[i].kind], more[i].module, (unsigned long long)more[i].raw);
        record("fg: the tables do not say where: %d of the console's functions looked for in %u KiB (%u could not be read), found:%s", there, read, dark, found > 0 ? text : " none"); }
    return n;
}
/* what a game that needs all of the graphics memory does with it: what a way to make room there has to go by */
static void fg_asks(const struct hook *h) {
    if (h->magic != HOOK_MAGIC) return;
    record("fg: the other kind of memory: %llu MiB were there; block %llx (%08x, %u), our pictures %08x; the graphics memory was asked for %u large pieces; %llu MiB of it are free in one piece now", (unsigned long long)h->left_of >> 20, (unsigned long long)h->block, (unsigned)h->block_said, h->block_why, (unsigned)h->joined, h->asks, (unsigned long long)h->free_now >> 20);
    record("fg: it got %u pieces under 16 MiB, %llu MiB in all, and %u larger ones, %llu MiB", h->all_asks[0], (unsigned long long)h->all_asked[0] >> 20, h->all_asks[1], (unsigned long long)h->all_asked[1] >> 20);
    if (h->book) { static uint64_t used; uint64_t now = 0; if (hook_alive(fg.game) && careful_read(fg.game, h->book, &now, 8) == 0) used = now; record("fg: its account: %llu MiB at first, %llu when last looked at; %llu MiB put on it, %u times", (unsigned long long)h->book_was >> 20, (unsigned long long)used >> 20, (unsigned long long)h->lent >> 20, h->booked); }
    if (h->book) record("fg: its pool: %llx to %llx by now (the largest block seen: %llu MiB); %llu MiB of it given back in %u pieces (%08x)", (unsigned long long)h->pool[0], (unsigned long long)h->pool[1], (unsigned long long)h->pool_most >> 20, (unsigned long long)h->freed >> 20, h->gave, (unsigned)h->gave_said);
    for (uint32_t i = 0; i < h->asks && i < HOOK_ASKS; i += 4) { char text[400] = ""; size_t m = 0; for (uint32_t k = i; k < i + 4 && k < h->asks && k < HOOK_ASKS && m < sizeof(text); ++k) m += (size_t)snprintf(text + m, sizeof(text) - m, "  %llu KiB of kind %x (%08x)", (unsigned long long)h->ask_of[k][0] >> 10, (unsigned)(h->ask_of[k][1] >> 32), (unsigned)h->ask_of[k][1]); record("fg: %s", text); }
}
static void fg_names(const struct import *all, int n) {      /* what the game uses instead, for the log */
    char text[400] = ""; size_t m = 0; for (int i = 0; i < n && m < sizeof(text); ++i) m += (size_t)snprintf(text + m, sizeof(text) - m, " %s (%s)", import_names[all[i].kind], all[i].module);
    record("fg: it uses%s", n > 0 ? text : " none of the functions that are known");
    for (int i = 0; i < n && i < 12; ++i) if (!all[i].system && (!all[i].slot || !all[i].linked)) record("fg:   %s: the table has %llx, the module lies at %llx and is %llx large; the pointer %llx leads to %llx", import_names[all[i].kind], (unsigned long long)all[i].raw, (unsigned long long)all[i].base, (unsigned long long)all[i].size, (unsigned long long)all[i].slot, (unsigned long long)all[i].target);
}
/* the program is there within moments; then the console fills its pointers in. A game whose engine is a module of its own calls the console from there; and one
 * whose own code cannot be read has such modules too, with room behind theirs */
static void fg_in(int e, int detail);
static int fg_held(void) { const int at = fg.guard ? hook_guard_at(fg.game, fg.guard) : GUARD_LEFT; return at == GUARD_HOLDS || at == GUARD_HAS_ROOM; }
/* a guard at the first call of the game's own program, put there while the console still fills in its pointers */
static void fg_guard(const struct import *all, int n) {
    static struct hook_place at; const struct import *first = NULL; int codes = 0, datas = 0, detail = 0; uint64_t to = 0, guard = 0; if (guard_bad(fg.id)) { record("fg: no guard at its first call (%s)", NO_GUARD); return; }
    if (nexhen_auto && nexhen_there() && nexhen_starts(fg.id)) { record("fg: nexHEN starts something in this game itself: the start is left to it"); return; }
    for (int i = 0; i < n; ++i) if (!all[i].system && all[i].slot && (all[i].kind == FLIP_FIRST || (all[i].kind == FLIP_FIRST + 1 && !first))) first = &all[i];
    if (!first) return;
    memset(&at, 0, sizeof(at)); ++fg.waits; room_of(fg.id, "eboot.bin", first->base, &at, &codes, &datas); --fg.waits;       /* (waits: that look is not for the log) */
    const int e = hook_guard(fg.game, &at, 3000, &guard, &detail); if (e != HOOK_IN) { record("fg: no guard at its first call (%d, %x; %s)", e, (unsigned)detail, hook_seen()); return; }
    for (int i = 0; i < 2000 && hook_alive(fg.game); ++i) { if (careful_read(fg.game, first->slot, &to, 8) == 0 && to && (to < first->base || to >= first->base + first->size)) break; to = 0; usleep(200); }
    if (!to || hook_guard_set(fg.game, guard, first->slot, to) != 0) { record("fg: no guard at its first call: its pointer leads to %llx", (unsigned long long)to); hook_guard_clean(fg.game, guard); return; }
    fg.guard = guard; fg.guard_slot = first->slot; fg.guard_until = fg.age + (first->linked ? 300 : 1000);        /* (if it was filled in before we looked, the game may be past it) */
}
/* the game waits at the guard, and its own room is too small: it gets memory, and ours goes in there */
static int fg_roomy(int *e, int *detail) {
    uint64_t room = 0; if (!fg_held() || !hook_guard_room(fg.game, fg.guard, &room)) return 0;
    memset(fg.at.code, 0, sizeof(fg.at.code)); memset(fg.at.data, 0, sizeof(fg.at.data)); memset(fg.at.open, 0, sizeof(fg.at.open)); fg.at.code[0] = (struct hook_room){ room, HOOK_ASK_BYTES / 4 }; fg.at.data[0] = (struct hook_room){ room + HOOK_ASK_BYTES / 4, HOOK_ASK_BYTES / 4 };
    record("fg: its own room is too small (%d; %s); it got more at %llx before it began", *e, hook_seen(), (unsigned long long)room); *e = hook_enter(fg.game, &fg.at, &fg.data, detail); return 1;
}
static void fg_link(void) {
    static struct import all[64]; struct own own[24]; int modules, detail = 0, n = imports_find(fg.game, all, 64, &modules, IMPORTS_PROGRAM), there; if (n < 0) return;
    if (fg.age < fg.next) return;
    if (!fg.placed) { fg_place(); if (fg.placed || fg.age < 2000) return; }      /* (then the tables are read anew) */
    if (!fg.guarded) { fg.guarded = 1; fg_guard(all, n); if (fg.guard && (n = imports_find(fg.game, all, 64, &modules, IMPORTS_PROGRAM)) < 0) return; }
    there = fg_slots(all, n);
    if (there == 1 && fg.age < 1500 && !fg_held()) return;       /* (longer than that: it is not a pointer at all) */
    if (there != 2) {                                   /* (the list of modules changes while a game starts, so two looks have to agree) */
        static struct import again[64]; int m2 = 0; fg.next = fg.age + 150;
        n = imports_find(fg.game, all, 64, &modules, IMPORTS_OWN); if (n < 0 || imports_find(fg.game, again, 64, &m2, IMPORTS_OWN) != n || m2 != modules || memcmp(all, again, (size_t)n * sizeof(*all)) != 0) return;
        there = fg_slots(all, n); if (there != 2 && fg.searched < 20) { n = fg_search(all, n, 64); there = fg_slots(all, n); if (there != 2) fg.next = fg.age + (fg.searched < 8 ? 100 : 1000); }
        if (there != 2 && fg_held()) fg_unguard();  /* (what it calls comes later: it has to go on for that) */
        if (there != 2) { if (fg.age > 19000) { fg_names(all, n); fg_end("this game shows its picture in a way that is not supported yet", modules); } return; }
        if (!fg.tries) record("fg: the game calls the console from a module of its own (%d looked at)", modules);
    }
    if (!fg.waits && !fg.tries) { char by[300] = ""; size_t m = 0; for (int i = 0; i < n && m < sizeof(by); ++i) if (all[i].kind == FLIP_RATE || all[i].kind == FLIP_STATUS || all[i].kind == FLIP_PENDING || (all[i].kind >= FLIP_WAITS && all[i].kind < FLIP_ALSO)) m += (size_t)snprintf(by + m, sizeof(by) - m, " %s", import_names[all[i].kind] + 11);
        record("fg: going into process %d; it keeps time by%s", (int)fg.game, by[0] ? by : " nothing that is known");
        by[0] = 0; m = 0; for (int i = 0; i < n && m < sizeof(by); ++i) if ((all[i].kind >= FLIP_ALSO && all[i].kind < FLIP_FIRST) || (all[i].kind >= FLIP_MEMORY && all[i].kind < FLIP_PENDING)) m += (size_t)snprintf(by + m, sizeof(by) - m, " %s", import_names[all[i].kind] + 3);
        record("fg: its memory and commands:%s", by[0] ? by : " nothing that is known"); if (fg.at.kind == HOOK_OLD) console_names(); hook_finds(console_is, console_has); }
    if (!fg.at.code[0].size || !fg.at.data[0].size || fg.waits) {
        int codes = 0, datas = 0, found = 0, said = -9; memset(fg.at.code, 0, sizeof(fg.at.code)); memset(fg.at.data, 0, sizeof(fg.at.data)); memset(fg.at.open, 0, sizeof(fg.at.open));
        static struct own again[24]; found = imports_own(fg.game, own, 24); if (imports_own(fg.game, again, 24) != found || memcmp(own, again, (size_t)found * sizeof(*own)) != 0) return;
        for (int i = 0; i < found; ++i) { char file[160]; const int one = room_of(fg.id, own[i].path, own[i].base, &fg.at, &codes, &datas); if (!i) said = one; else if (one == -9 && !strchr(own[i].path, '/')) { snprintf(file, sizeof(file), "sce_module/%s", own[i].path); room_of(fg.id, file, own[i].base, &fg.at, &codes, &datas); } }
        if ((!codes || !datas) && !fg.at.open[0].size) { fg_end("no room found in this game", said); return; }
    }
    fg_account(all, n); if (fg.at.book[0]) fg_slots(all, n);
    int e = hook_enter(fg.game, &fg.at, &fg.data, &detail);
    if (e == HOOK_CODE || e == HOOK_DATA || e == HOOK_WAIT) {
        if (fg.guard && hook_guard_at(fg.game, fg.guard) == GUARD_WAITS_FOR_IT && fg.age < fg.guard_until) { fg.next = fg.age + 10; return; }      /* (the game is not there yet: it can give room then) */
        if (!fg_roomy(&e, &detail) && fg.guard) { const uint64_t guard = fg.guard; fg_unguard(); if (!fg.cleaned++) { hook_guard_clean(fg.game, guard); e = hook_enter(fg.game, &fg.at, &fg.data, &detail); } }       /* (without the guard there is as much room as ever) */
    }
    if (e == HOOK_FUNCTIONS && fg_held()) fg_unguard();
    if (e == HOOK_BUSY) return;                     /* (another tool holds the game: after it) */
    if (e == HOOK_WAIT) { if (!fg.waits++) record("fg: waiting for the game's pages: %s", hook_seen()); fg.next = fg.age + 50; if (fg.waits >= 20) fg_end("there is no way in: no room that can be used", detail); return; }
    if (e == HOOK_FUNCTIONS) { ++fg.tries; if (fg.age < 6000) { fg.next = fg.age + 20; return; } for (int k = 0; k < 4; ++k) if (fg.at.slot[k][0]) { uint64_t to = 0; careful_read(fg.game, fg.at.slot[k][0], &to, sizeof(to)); record("fg:   pointer %d at %llx leads to %llx", k, (unsigned long long)fg.at.slot[k][0], (unsigned long long)to); } }     /* (not linked yet) */
    if (fg.at.kind == HOOK_OLD && !fg.asker && is_full(fg.id) < 2 && (e == HOOK_CODE || e == HOOK_DATA)) {      /* (too little room: a PS4 game can be asked for some) */
        if (detail < 0 && fg.age < 6000) { fg.next = fg.age + 20; return; }        /* (the console is still laying it out: Watch Dogs) */
        const int asked = hook_ask(fg.game, &fg.at, &fg.asker, &detail); record("fg: its own room is too small (%d; %s); asked it for more, %u ms after it was seen: %d, %x", e, hook_seen(), fg.age, asked, (unsigned)detail); if (asked != HOOK_IN && detail < 0 && fg.age < 6000) { fg.next = fg.age + 20; return; }
        if (asked == HOOK_IN) { fg.state = FG_ASK; fg.age = fg.tries = 0; return; }
    }
    fg_in(e, detail);
}
/* the game's thread waits with the memory it got: ours goes in there, and it goes on */
static void fg_ask(void) {
    uint64_t room = 0; int detail = 0, e; const int there = fg.at.code[0].at && fg.tries ? 1 : hook_asked(fg.game, &fg.at, fg.asker, &room); if (!there) { if (fg.age > 40000) fg_end("the game did not set up its screen", 0); return; }
    if (there < 0) { hook_go(fg.game, &fg.at, fg.asker); fg_end("the game got no memory that can be run", 0); return; }
    if (!fg.tries) { memset(fg.at.code, 0, sizeof(fg.at.code)); memset(fg.at.data, 0, sizeof(fg.at.data)); memset(fg.at.open, 0, sizeof(fg.at.open)); fg.at.code[0] = (struct hook_room){ room, HOOK_ASK_BYTES / 4 }; fg.at.data[0] = (struct hook_room){ room + HOOK_ASK_BYTES / 4, HOOK_ASK_BYTES / 4 }; fg.age = 0; }
    ++fg.tries; e = hook_enter(fg.game, &fg.at, &fg.data, &detail); if ((e == HOOK_WAIT || e == HOOK_BUSY) && fg.age < 2000) return;
    const int went = hook_go(fg.game, &fg.at, fg.asker); record("fg: it got room at %llx, and goes on: %d", (unsigned long long)fg.at.code[0].at, went); fg_in(e, detail);
}
static void fg_in(int e, int detail) {
    fg_unguard();
    record("fg: process %d, %u ms after it was seen: step %d, %x, %d waits; %s", (int)fg.game, fg.age, e, (unsigned)detail, fg.waits, hook_seen());
    if (e != HOOK_IN) { fg_end("the game runs without it", e); return; }
    fg.state = FG_SET; fg.age = 0; fg.busy = 1; director_begin(fg.game, fg.data, fg.look_of, fg_told); director_files(fg_put); director_panel(pending_panel); director_known(known_of(fg.id));
}
static void fg_say(const char *when, const struct hook *h) {
    record("fg, %s: calls %u/%u (%08x), pictures %u, last %d mode %u; screen %x set %u, %u buffers from %u, %u x %u, format %llx, tiling %u, compression %llx; free %llu KiB (%08x)", when, h->entered, h->registers, h->register_said, h->flips, (int)h->index, h->mode,
        h->handle, h->set, h->count, h->start, (unsigned)(h->attribute[1] >> 32), (unsigned)h->attribute[2], (unsigned long long)h->attribute[4], (unsigned)(h->attribute[0] >> 32), (unsigned long long)h->attribute[6], (unsigned long long)(h->free >> 10), (unsigned)h->free_said);
}
static void fg_sent(const struct hook *h) {         /* how it hands its commands over: what a way for games with too short a list has to go by */
    if (h->old) { record("fg: %u works given to the chip, the last to stage %u, held %u times; our own queue %d (%08x), rung %u times", h->made, h->stage, h->slept, h->lane, (unsigned)h->lane_said, h->rung); if (h->waited[0] | h->waited[1]) record("fg: it waited for a refresh %u times and asked %u times how many there were%s", h->waited[0], h->waited[1], h->twice == 1 ? "; it gets 60 a second" : ""); return; }
    record("fg: sent by %u, %u, %u, %u calls; the change of picture found in %u, %u others before it; words free %u%s, too few %u times; asked what is shown %u times, how many wait %u", h->sent[0], h->sent[1], h->sent[2], h->sent[3], h->found, h->between, h->left, h->grows ? " (it grows)" : "", h->few, h->looked[0], h->looked[1]);
    for (int k = 0; k < 4; ++k) if (h->sent[k]) record("fg:   %s: %llx %llx %llx %llx", import_names[FLIP_SENT + k], (unsigned long long)h->with[k][0], (unsigned long long)h->with[k][1], (unsigned long long)h->with[k][2], (unsigned long long)h->with[k][3]);
}
static void fg_buffers(const struct hook *h) { for (unsigned i = 0; i < HOOK_BUFFERS && i < h->count; ++i) record("fg: buffer %u at %llx, its compression at %llx", h->start + i, (unsigned long long)h->data[i], (unsigned long long)h->meta[i]); }
/* 120 Hz and a variable refresh rate for a game that does not ask for them (shell.h): the way is there before the game is started, and gone after it */
static int attributes(const char *id, uint32_t out[3]);
static int gate_told;
static pid_t shell_process(void) {
    int name[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0 }; size_t size = 0; pid_t found = -1; if (sysctl(name, 4, NULL, &size, NULL, 0) != 0) return -1;
    size += 1 << 16; unsigned char *all = malloc(size); if (!all) return -1;
    if (sysctl(name, 4, all, &size, NULL, 0) == 0) for (size_t at = 0; at + 464 <= size;) { int length, pid; memcpy(&length, all + at, 4); if (length < 464 || at + (size_t)length > size) break; memcpy(&pid, all + at + 72, 4); if (strncmp((const char *)all + at + 447, "SceShellCore", 12) == 0) found = pid; at += (size_t)length; }
    free(all); return found;
}
static void gate_open(const char *id) {
    static const char *const files[] = { "/system/vsh/SceShellCore.elf", "/system_ex/vsh/SceShellCore.elf" }, *const what[] = { "the way is open", "another tool gives the games 120 Hz already", "the shell's code cannot be read", "the call was not found", "the shell is busy", "no room", "it could not be written" };
    uint32_t has[3];
    if (!attributes(id, has)) { record("120 Hz: %s has no description to go by", id); return; }
    if (shell_wanted(has[2]) == has[2]) { record("120 Hz: the game asks for it itself (attribute3 %x)", (unsigned)has[2]); return; }
    struct shell_place at; struct own own; struct room code, data; unsigned char head[0x2000]; int e = -1, detail = 0; memset(&at, 0, sizeof(at)); at.pid = shell_process();
    if (at.pid <= 0 || imports_own(at.pid, &own, 1) != 1) { record("120 Hz: the shell was not found (%d)", (int)at.pid); return; }
    for (size_t i = 0; i < 2 && e < 0; ++i) { FILE *const f = fopen(files[i], "rb"); if (!f) continue; const size_t n = fread(head, 1, sizeof(head), f); fclose(f); e = room_find(head, n, &code, &data); if (e != 0) { record("120 Hz: %s: %d", files[i], e); return; } }
    if (e != 0) { record("120 Hz: the shell's file cannot be read"); return; }
    at.base = own.base; at.code = (struct hook_room){ own.base + code.at, code.size }; at.data = (struct hook_room){ own.base + data.at, data.size };
    record("120 Hz: the shell is process %d at %llx; room behind the code %llx (%llu), behind the data %llx (%llu)", (int)at.pid, (unsigned long long)at.base, (unsigned long long)code.at, (unsigned long long)code.size, (unsigned long long)data.at, (unsigned long long)data.size);
    e = shell_open(&at, id, has, &detail); gate_told = 0; record("120 Hz: %s (%d, %x); attributes %x %x %x%s%s", what[e], e, (unsigned)detail, (unsigned)has[0], (unsigned)has[1], (unsigned)has[2], e == SHELL_ROOM ? "; " : "", e == SHELL_ROOM ? hook_seen() : "");
}
static void gate_look(void) {                       /* once the game runs: what became of it */
    struct shell_notes n; char text[600]; size_t m = 0; if (gate_told || !shell_is_open() || !shell_look(&n)) return;
    gate_told = 1; record("120 Hz: %u descriptions read, %u of this game; attribute3 %x became %x, at word %u", n.calls, n.asked, n.before, n.after, n.at ? n.at - 1 : 0);
    if (n.at) return;
    for (uint32_t i = 0; i < n.words && i < SHELL_WORDS && m < sizeof(text); ++i) m += (size_t)snprintf(text + m, sizeof(text) - m, " %x", n.seen[i]);
    if (n.asked) record("120 Hz: not found among%s", text);
}
static void gate_shut(void) { if (shell_is_open()) { gate_look(); record("120 Hz: %s", shell_close() ? "the shell is as it was" : "the shell is busy, once more"); } }
static void fg_step(unsigned ms) {
    static struct hook h;                           /* (as it was last seen) */
    if (fg.state != FG_SET && fg.state != FG_RUNS && (h.magic || h.sets)) memset(&h, 0, sizeof(h));
    if (fg.state == FG_OFF) { static unsigned rest; if ((rest += ms) >= 1000) { rest = 0; gate_shut(); nexhen_rest(); } return; }
    fg.ms += ms; fg.age += ms;
    if (fg.state == FG_START) {
        if ((fg.game = process(fg.id)) > 0) { fg.state = FG_LINK; fg.age = 0; } else if (fg.age > 40000) fg_end("the game did not start", 0);
        return;
    }
    if (fg.state == FG_LINK) {
        if (!hook_alive(fg.game)) {                 /* (Grand Theft Auto IV: a small program first, which starts the game itself) */
            if (fg.again >= 3) { fg_end("the game ended while it started, before anything was changed", fg.again); return; }
            if (!fg.again++) record("fg: process %d ended while it started; is there another?", (int)fg.game);
            const struct hook_place was = fg.at; memset(&fg.at, 0, sizeof(fg.at)); fg.at.kind = was.kind; fg.at.cut = was.cut; fg.at.other_only = was.other_only; fg.at.early = was.early; fg.at.alone = was.alone; fg.at.want = was.want; fg.guard = 0; fg.guarded = fg.cleaned = 0; fg.tries = fg.waits = 0; fg.next = 0; fg.age = 0; fg.state = FG_START;
        } else if (fg.age > 20000) { if (fg.waits) record("fg: %s", hook_seen()); fg_end("the game was not ready in time", fg.waits); } else fg_link();
        return;
    }
    if (fg.state == FG_ASK) { if (!hook_alive(fg.game)) fg_end("the game ended while it started", 0); else fg_ask(); return; }
    if (fg.busy) { const unsigned gone = fg.ms; fg.ms = 0; fg.busy = director_step(gone); fg.look += gone; } else fg.look = fg.ms;
    if (fg.look < ((fg.at.other_only || fg.at.book[0]) && fg.state == FG_SET ? 100u : 1000u)) return;
    { const char *const what = fg.busy ? director_learned() : NULL; if (what) { set_known(fg.id, what); record("fg: remembered for the next time (%s)", what); } }
    fg.look = fg.ms = 0;
    if (!hook_alive(fg.game)) {
        record("fg: %s has ended after %u s", fg.id, fg.age / 1000); const int ran = fg.state == FG_RUNS; fg.state = FG_OFF; if (h.old) fg_sent(&h);
        if (fg.age < 10000 && (fg.guard_was == GUARD_HOLDS || fg.guard_was == GUARD_HAS_ROOM || fg.guard_was == GUARD_LEFT)) { set_guard_bad(fg.id); record("fg: it ended at once after it had waited for us: the next time it is not held (%s)", NO_GUARD); }
        if (fg.asker && fg.age < 10000 && !h.sets) { set_full(fg.id, 1); record("fg: it ended with the memory it was asked for: from now on it starts without us (%s)", FULL); }
        if (fg.at.book[0]) { fg_asks(&h); if (fg.age < 10000 || director_dark() || (h.flips > 600 && h.freed && !h.booked)) { set_account_bad(fg.id); record("fg: %s: from now on nothing of the graphics memory is taken (%s)", h.freed && !h.booked ? "what should be its account does not look like one" : "not this way either", FULL); } return; }
        if (fg.at.other_only) { fg_asks(&h); if (fg.age < 10000 || director_dark()) { set_full(fg.id, 1); record("fg: not with the other kind of memory either: from now on it starts without frame generation (%s)", FULL); } return; }
        if (fg.at.kind == HOOK_FRAMES && fg.age < 10000 && !fg.at.cut) { set_full(fg.id, 0); record("fg: it ended at once: ours took what it wanted for itself. The next time nothing is taken of the graphics memory (%s)", FULL); return; }
        if (fg.at.cut && !ran) { set_tight(fg.id, " left"); record("fg: it showed nothing with less memory: from now on it is told of all of it again (%s)", TIGHT); }
        if (!fg.look_of && fg.vast && director_dark()) { set_full(fg.id, 0); record("fg: it stayed dark: it seems to need all of the memory itself. The next time nothing is taken of it (%s)", FULL); }
        return;
    }
    { static struct hook now; if (!hook_look(fg.game, fg.data, &now)) return; h = now; }       /* (h stays as it was last seen when the game is gone) */
    if (h.old && !h.fn_give && fg.gives < 16) {      /* (its library may come later than the game's own pointers) */
        ++fg.gives; char module[64]; const uint64_t at = imports_function(fg.game, import_names[FLIP_SUBMIT], module);
        if (at && hook_send(fg.game, fg.data, offsetof(struct hook, fn_give), &at, sizeof(at)) == 0) record("fg: the call for lists of our own is in %s, after %u ms", module, fg.age); else if (fg.gives == 16) console_names();
    }
    if (h.old && !h.fn_queue && fg.queues < 16) {
        ++fg.queues; char module[64]; const uint64_t ring = imports_function(fg.game, import_names[FLIP_RING], module), queue = ring ? imports_function(fg.game, import_names[FLIP_QUEUE], module) : 0;
        if (queue && hook_send(fg.game, fg.data, offsetof(struct hook, fn_ring), &ring, sizeof(ring)) == 0 && hook_send(fg.game, fg.data, offsetof(struct hook, fn_queue), &queue, sizeof(queue)) == 0) record("fg: the calls for a queue of our own are in %s, after %u ms", module, fg.age);
    }
    if (fg.state == FG_SET) {
        if (h.registers && h.flips) { fg.vast = h.block && !h.flex && h.free > HOOK_VAST; gate_look(); fg_say("the first pictures", &h); fg_buffers(&h); if (h.cut) record("fg: memory: asked for the size %u times, held below the line %u times, let above it %u times (%llu %llu %llu %llu KiB); ours %llu MiB at %llx (%08x)", h.asked[0], h.asked[1], h.asked[2], (unsigned long long)(h.wish_of[0] >> 10), (unsigned long long)(h.wish_of[1] >> 10), (unsigned long long)(h.wish_of[2] >> 10), (unsigned long long)(h.wish_of[3] >> 10), (unsigned long long)h.early >> 20, (unsigned long long)h.early_at, (unsigned)h.early_said);
            if (!fg.look_of && director_poor() && fg.at.cut) { set_tight(fg.id, " left"); record("fg: there was no room even so (%d, %08x, %llu MiB in one piece at first): from now on it is left alone", (int)(h.early >> 20), (unsigned)h.early_said, (unsigned long long)h.early_most >> 20); }
            if (!fg.look_of && director_poor() && !fg.at.cut && !fg.at.other_only && !is_tight(fg.id)) { set_tight(fg.id, ""); record("fg: it takes all of the graphics memory. The next time it is started from VeyAmux it is told of a little less, so that frame generation fits (%s)", TIGHT); }
            fg.state = FG_RUNS; fg.age = 0; fg.flips = h.flips; }
        else if (fg.age > 30000 && !fg.said) { fg.said = 1; fg_say("nothing shown in 30 s", &h); }
        return;
    }
    static const unsigned when[3] = { 10, 30, 120 };                /* seconds */
    if (fg.said < 5) { if (fg.said < 2) fg.said = 2; if (fg.age / 1000 >= when[fg.said - 2]) { char t[64]; snprintf(t, sizeof(t), "after %u s, %u a second", fg.age / 1000, (h.flips - fg.flips) / (fg.age / 1000)); fg_say(t, &h); if (fg.said == 2 || fg.said == 3) fg_sent(&h); if (fg.at.other_only || fg.at.book[0]) fg_asks(&h); ++fg.said; } }
}
#else
static void fg_begin(const char *id, int how) { if (nexhen_auto && nexhen_there() && nexhen_starts(id)) note("nexHEN starts something in %s itself", id); note("%s in %s", how > 1 ? "an old screen" : how ? "frame generation" : "a screen of 120 Hz", id); }
static int fg_quick(void) { return 0; }
static int fg_full(const char *id) { (void)id; return 0; }
static void gate_open(const char *id) { note("120 Hz for %s", id); }
static void gate_shut(void) { }
static void fg_step(unsigned ms) { static unsigned rest; if (!pending[0] && (rest += ms) >= 1000) { rest = 0; nexhen_rest(); } }
#endif

static int valid(const char *id) {                  /* PPSA12345, CUSA12345: nothing that could leave the folder */
    if (strlen(id) != VEYD_TITLE) return 0;
    for (int i = 0; i < 9; ++i) if (i < 4 ? !isupper((unsigned char)id[i]) : !isdigit((unsigned char)id[i])) return 0;
    return 1;
}
static char *slurp(const char *path, size_t limit, size_t *size) {
    FILE *f = fopen(path, "rb"); struct stat st; char *data = NULL;
    *size = 0;
    if (!f) return NULL;
    if (fstat(fileno(f), &st) == 0 && st.st_size > 0 && (size_t)st.st_size <= limit && (data = malloc((size_t)st.st_size + 1)) != NULL) {
        *size = fread(data, 1, (size_t)st.st_size, f); data[*size] = 0;
    }
    fclose(f);
    return data;
}

/* a JSON string's text from its opening quote; control characters and quotes made harmless */
static int json_text(const char *at, char *out, size_t size) {
    size_t n = 0;
    if (*at++ != '"') return 0;
    while (*at && *at != '"' && n + 5 < size) {
        unsigned c = (unsigned char)*at++;
        if (c == '\\') {
            c = (unsigned char)*at; if (c) ++at;
            if (c == 'u') {
                unsigned v = 0; int i = 0;
                for (; i < 4 && isxdigit((unsigned char)*at); ++i, ++at) v = v * 16 + (unsigned)(isdigit((unsigned char)*at) ? *at - '0' : (tolower((unsigned char)*at) - 'a' + 10));
                if (i < 4 || (v >= 0xD800 && v < 0xE000)) c = '?';
                else if (v < 0x80) c = v;
                else if (v < 0x800) { out[n++] = (char)(0xC0 | v >> 6); c = 0x80 | (v & 63); }
                else { out[n++] = (char)(0xE0 | v >> 12); out[n++] = (char)(0x80 | (v >> 6 & 63)); c = 0x80 | (v & 63); }
            } else if (c != '"' && c != '\\' && c != '/') c = ' ';
        }
        out[n++] = c < 32 ? ' ' : (char)c;
    }
    out[n] = 0;
    return n > 0;
}
static const char *json_value(const char *text, const char *key) {   /* after "key" : */
    char quoted[64]; const char *at = text;
    snprintf(quoted, sizeof(quoted), "\"%s\"", key);
    while ((at = strstr(at, quoted)) != NULL) {
        at += strlen(quoted); while (isspace((unsigned char)*at)) ++at;
        if (*at == ':') { ++at; while (isspace((unsigned char)*at)) ++at; return at; }
    }
    return NULL;
}
static int name_from_json(const char *text, char *out, size_t size) {      /* the default language's titleName */
    const char *params = json_value(text, "localizedParameters"), *at; char language[32];
    if (params && (at = json_value(params, "defaultLanguage")) != NULL && json_text(at, language, sizeof(language)) &&
        (at = json_value(params, language)) != NULL && (at = json_value(at, "titleName")) != NULL && json_text(at, out, size)) return 1;
    return (at = json_value(text, "titleName")) != NULL && json_text(at, out, size);
}
static uint32_t u16(const unsigned char *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t u32(const unsigned char *p) { return u16(p) | u16(p + 2) << 16; }
static int sfo_text(const unsigned char *d, size_t n, const char *want, char *out, size_t size) {  /* a PS4 title's param.sfo: TITLE, CATEGORY */
    const size_t wanted = strlen(want) + 1;
    if (n < 20 || memcmp(d, "\0PSF", 4) != 0) return 0;
    const size_t keys = u32(d + 8), values = u32(d + 12), count = u32(d + 16);
    for (size_t i = 0; i < count && i < 512 && 20 + (i + 1) * 16 <= n; ++i) {
        const unsigned char *e = d + 20 + i * 16; const size_t key = keys + u16(e), length = u32(e + 4), value = values + u32(e + 12);
        if (key > n || wanted > n - key || memcmp(d + key, want, wanted) != 0 || length == 0 || value > n || length > n - value) continue;
        size_t k = 0; for (; k + 1 < length && k + 1 < size && d[value + k]; ++k) out[k] = d[value + k] < 32 ? ' ' : (char)d[value + k];
        out[k] = 0;
        return k > 0;
    }
    return 0;
}

#ifndef VEYD_HOST
static uint32_t sfo_number(const unsigned char *d, size_t n, const char *want) {
    const size_t wanted = strlen(want) + 1; if (n < 20 || memcmp(d, "\0PSF", 4) != 0) return 0;
    const size_t keys = u32(d + 8), values = u32(d + 12), count = u32(d + 16);
    for (size_t i = 0; i < count && i < 512 && 20 + (i + 1) * 16 <= n; ++i) {
        const unsigned char *e = d + 20 + i * 16; const size_t key = keys + u16(e), value = values + u32(e + 12);
        if (key <= n && wanted <= n - key && memcmp(d + key, want, wanted) == 0 && u16(e + 2) == 0x404 && u32(e + 4) == 4 && value <= n && n - value >= 4) return u32(d + value);
    }
    return 0;
}
#endif
static const char *const metas[] = { "/user/appmeta", "/user/appmeta/external", "/system_data/priv/appmeta", "/system_data/priv/appmeta/external" };
static int meta_file(const char *id, const char *file, char *path, size_t size) {
    struct stat st;
    for (size_t i = 0; i < sizeof(metas) / sizeof(metas[0]); ++i) {
        snprintf(path, size, "%s%s/%s/%s", root, metas[i], id, file);
        if (stat(path, &st) == 0 && st.st_size > 0) return (int)(st.st_size > 0x7fffffff ? 0 : st.st_size);
    }
    return 0;
}
/* its name, and what the console calls it: 1 for a media app, 0 for a game */
static int title_of(const char *id, char *out, size_t size) {
    char path[512]; size_t n; char *data; int ok = 0, app = 0;
    if (meta_file(id, "param.json", path, sizeof(path)) && (data = slurp(path, 4u << 20, &n)) != NULL) {
        const char *kind = json_value(data, "applicationCategoryType"); const long k = kind ? strtol(kind, NULL, 10) : 0; app = k >= 65536 && k < 131072;     /* (0 a game, 65536 and up media, 131072 and up the console's own) */
        ok = name_from_json(data, out, size); free(data);
    }
    if (!ok && meta_file(id, "param.sfo", path, sizeof(path)) && (data = slurp(path, 4u << 20, &n)) != NULL) {
        char kind[8] = { 0 }; if (sfo_text((unsigned char *)data, n, "CATEGORY", kind, sizeof(kind))) app = kind[0] == 'g' && kind[1] == 'd' && islower((unsigned char)kind[2]);     /* (gd a game, gde and its like an app) */
        ok = sfo_text((unsigned char *)data, n, "TITLE", out, size); free(data);
    }
    if (!ok) snprintf(out, size, "%.9s", id);
    return app;
}
#ifndef VEYD_HOST
static int attributes(const char *id, uint32_t out[3]) {        /* what the console's database has of a game too */
    if (veyd_ps4(id)) {                             /* (a PS4 game has no third one: 0 in the shell's description) */
        char path[512]; size_t n; char *data; if (!meta_file(id, "param.sfo", path, sizeof(path)) || (data = slurp(path, 4u << 20, &n)) == NULL) return 0;
        out[0] = sfo_number((unsigned char *)data, n, "ATTRIBUTE"); out[1] = sfo_number((unsigned char *)data, n, "ATTRIBUTE2"); out[2] = 0; free(data); return 1;
    }
    static const char *const names[] = { "attribute", "attribute2", "attribute3" }; char path[512]; size_t n; char *data; if (!meta_file(id, "param.json", path, sizeof(path)) || (data = slurp(path, 4u << 20, &n)) == NULL) return 0;
    for (int i = 0; i < 3; ++i) { const char *const at = json_value(data, names[i]); out[i] = at && isdigit((unsigned char)*at) ? (uint32_t)strtoull(at, NULL, 10) : 0; }
    free(data); return 1;
}
#endif
/* attribute3 of a PS5 game: with bit 0x40 the console lets it have a screen of 120 Hz, without it never (0x80290016), unless shell.h adds it. -1: it does not say */
static long long attribute3(const char *id) {
    char path[512]; size_t n; char *data; long long out = -1;
    if (meta_file(id, "param.json", path, sizeof(path)) && (data = slurp(path, 4u << 20, &n)) != NULL) { const char *const at = json_value(data, "attribute3"); if (at && isdigit((unsigned char)*at)) out = strtoll(at, NULL, 10); free(data); }
    return out;
}
#ifndef VEYD_HOST
static void game_name(const char *id, char *out, size_t size) { title_of(id, out, size); }
static long long game_screen(const char *id) { return attribute3(id); }
#endif

/* when it was played last, as far as its saves can tell (they are only looked at from the outside): 0 for never */
static long long played(const char *id) {
    char home[256]; snprintf(home, sizeof(home), "%s/user/home", root); DIR *users = opendir(home); struct dirent *u; long long last = 0;
    if (!users) return 0;
    while ((u = readdir(users)) != NULL) {
        char path[1024]; struct dirent *e; struct stat st; DIR *dir;
        if (u->d_name[0] == '.' || strlen(u->d_name) > 16) continue;
        const int n = snprintf(path, sizeof(path), "%s/%s/%s/%s", home, u->d_name, veyd_ps4(id) ? "savedata" : "savedata_prospero", id);
        if ((dir = opendir(path)) == NULL) continue;
        while ((e = readdir(dir)) != NULL) if (e->d_name[0] != '.' && snprintf(path + n, sizeof(path) - (size_t)n, "/%s", e->d_name) < (int)(sizeof(path) - (size_t)n) && stat(path, &st) == 0 && (long long)st.st_mtime > last) last = (long long)st.st_mtime;
        closedir(dir);
    }
    closedir(users);
    return last > (long long)time(NULL) ? 0 : last;
}

static void answer(int client, const char *head, const char *body, size_t size) {
    size_t sent = 0; const size_t n = strlen(head);
    if (send(client, head, n, 0) != (ssize_t)n) return;
    while (sent < size) { const ssize_t r = send(client, body + sent, size - sent, 0); if (r <= 0) return; sent += (size_t)r; }
}
static int by_name(const void *a, const void *b) { return strcasecmp((const char *)a + 16, (const char *)b + 16); }
static void list(int client) {
    static const char *const places[] = { "/user/app", "/mnt/ext0/user/app", "/mnt/ext1/user/app" };
    enum { ROW = 256, MOST = 2000 };
    char *rows = malloc((size_t)ROW * MOST), *text = malloc((size_t)(ROW + 64) * MOST); size_t count = 0, n = 0;
    if (!rows || !text) { free(rows); free(text); answer(client, "ERR out of memory\n", NULL, 0); return; }
    for (size_t p = 0; p < sizeof(places) / sizeof(places[0]); ++p) {
        char path[256]; DIR *dir; struct dirent *e;
        snprintf(path, sizeof(path), "%s%s", root, places[p]);
        if ((dir = opendir(path)) == NULL) continue;
        while ((e = readdir(dir)) != NULL && count < MOST) {
            size_t i = 0;
            if (!valid(e->d_name) || (strncmp(e->d_name, "PPSA", 4) != 0 && strncmp(e->d_name, "CUSA", 4) != 0) || strcmp(e->d_name, VEYD_SELF) == 0) continue;   /* games, and not VeyAmux itself */
            while (i < count && strcmp(rows + i * ROW, e->d_name) != 0) ++i;
            if (i < count) continue;                /* (listed already) */
            snprintf(rows + count * ROW, 16, "%.9s", e->d_name); rows[count * ROW + 15] = (char)title_of(e->d_name, rows + count * ROW + 16, ROW - 16); ++count;
        }
        closedir(dir);
    }
    qsort(rows, count, ROW, by_name);
    for (size_t i = 0; i < count; ++i) {
        char path[512]; const char *id = rows + i * ROW;
        n += (size_t)snprintf(text + n, ROW + 64, "%s\t%s\t%d\t%s\t%lld\t%lld\n", id, id + 16, meta_file(id, "icon0.png", path, sizeof(path)), id[15] ? "app" : "game", played(id), attribute3(id));
    }
    char head[32]; snprintf(head, sizeof(head), "OK %zu\n", n);
    answer(client, head, text, n);
    free(rows); free(text);
}

static int stop;
static void serve(int client) {
    char line[128]; size_t n = 0; struct timeval tv = { 5, 0 };
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)); setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    while (n + 1 < sizeof(line)) { if (recv(client, line + n, 1, 0) != 1) return; if (line[n] == '\n') break; ++n; }
    line[n] = 0; if (n && line[n - 1] == '\r') line[n - 1] = 0;
    if (strlen(line) + 1 < n) return;               /* (nothing hidden behind a zero) */
    char *id = strchr(line, ' '); if (id) *id++ = 0;
    { const size_t l = id ? strlen(id) : 0; const int over = strcmp(line, "LAUNCH") == 0 && l > VEYD_TITLE + 1 && id[l - 1] == '+'; if (over) id[l - 1] = 0; if (strcmp(line, "LAUNCH") == 0) pending_panel = over; }
    if (strcmp(line, "HELLO") == 0) answer(client, "OK 0 veyamuxd " VEYD_VERSION "\n", NULL, 0);
    else if (strcmp(line, "LIST") == 0) list(client);
    else if (strcmp(line, "STOP") == 0) { answer(client, "OK 0\n", NULL, 0); stop = 1; }
    else if (strcmp(line, "NEXHEN") == 0) { nexhen_auto = !id || strcmp(id, "OFF") != 0; answer(client, nexhen_there() ? "OK 0 there\n" : "OK 0 gone\n", NULL, 0); }
    else if (strcmp(line, "LAUNCH") == 0 && id && strlen(id) == VEYD_TITLE + 3 && strcmp(id + VEYD_TITLE, " FG") == 0 && (id[VEYD_TITLE] = 0, valid(id))) {
        snprintf(pending, sizeof(pending), "%s", id); pending_ticks = 0; pending_fg = 1;
        answer(client, "OK 0\n", NULL, 0); note("%s starts with frame generation when VeyAmux has closed", id);
    }
    else if (strcmp(line, "LAUNCH") == 0 && id && strlen(id) == VEYD_TITLE + 4 && veyd_ps4(id) && (strcmp(id + VEYD_TITLE, " FGS") == 0 || strcmp(id + VEYD_TITLE, " SGS") == 0)) {
        const int large = id[VEYD_TITLE + 1] == 'S'; id[VEYD_TITLE] = 0; if (!valid(id)) { answer(client, "ERR not a request\n", NULL, 0); return; }
        snprintf(pending, sizeof(pending), "%s", id); pending_ticks = 0; pending_fg = 10 + (large ? OLD_LARGE : OLD_LARGE | OLD_FRAMES);
        answer(client, "OK 0\n", NULL, 0); note("%s starts with large pictures%s when VeyAmux has closed", id, large ? "" : " and frame generation");
    }
    else if (strcmp(line, "LAUNCH") == 0 && id && strlen(id) == VEYD_TITLE + 5 && strncmp(id + VEYD_TITLE, " CRT", 4) == 0 && id[VEYD_TITLE + 4] >= '1' && id[VEYD_TITLE + 4] <= '5') {
        const int look = id[VEYD_TITLE + 4] - '0'; id[VEYD_TITLE] = 0; if (!valid(id)) { answer(client, "ERR not a request\n", NULL, 0); return; }
        snprintf(pending, sizeof(pending), "%s", id); pending_ticks = 0; pending_fg = 1 + look;
        answer(client, "OK 0\n", NULL, 0); note("%s starts with old screen %d when VeyAmux has closed", id, look);
    }
    else if (!id || !valid(id)) answer(client, "ERR not a request\n", NULL, 0);
    else if (strcmp(line, "ICON") == 0) {
        char path[512], head[32]; size_t size; char *data;
        if (!meta_file(id, "icon0.png", path, sizeof(path)) || (data = slurp(path, VEYD_MAX_BODY, &size)) == NULL) { answer(client, "ERR no picture\n", NULL, 0); return; }
        snprintf(head, sizeof(head), "OK %zu\n", size); answer(client, head, data, size); free(data);
    } else if (strcmp(line, "LAUNCH") == 0) {
        snprintf(pending, sizeof(pending), "%s", id); pending_ticks = 0; pending_fg = 0;
        answer(client, "OK 0\n", NULL, 0); note("%s starts when VeyAmux has closed", id);
    } else answer(client, "ERR not a request\n", NULL, 0);
}

/* VeyAmux's own pictures on the home screen: the console keeps a copy from when it was installed, and an update changes only the folder it lies in. So
 * what differs is copied; only VeyAmux's own, and only where the console has a place for it */
static void own_pictures(void) {
    static const char *const names[] = { "icon0.png", "pic0.dds", "pic1.dds" }; char from[512], place[512], to[600], part[640]; struct stat st; int copied = 0;
    snprintf(place, sizeof(place), "%s/user/appmeta/" VEYD_SELF, root); if (stat(place, &st) != 0 || !S_ISDIR(st.st_mode)) return;
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        size_t n = 0, m = 0; snprintf(from, sizeof(from), "%s/data/homebrew/" VEYD_SELF "/sce_sys/%s", root, names[i]); snprintf(to, sizeof(to), "%s/%s", place, names[i]); snprintf(part, sizeof(part), "%s.new", to);
        char *const a = slurp(from, 32u << 20, &n), *const b = a ? slurp(to, 32u << 20, &m) : NULL;
        if (a && n && (!b || n != m || memcmp(a, b, n) != 0)) {
            FILE *const f = fopen(part, "wb"); int ok = f && fwrite(a, 1, n, f) == n; if (f) ok = fclose(f) == 0 && ok;
            if (ok && rename(part, to) == 0) ++copied; else unlink(part);
        }
        free(a); free(b);
    }
    if (copied) note("the home screen has %d new pictures of VeyAmux", copied);
}

int main(int argc, char **argv) {
    signal(SIGPIPE, SIG_IGN); signal(SIGHUP, SIG_IGN);
#ifdef VEYD_HOST
    if (argc > 1) root = argv[1];
#else
    (void)argc; (void)argv; sceUserServiceInitialize(NULL);
#endif
    const int s = socket(AF_INET, SOCK_STREAM, 0), yes = 1; struct sockaddr_in a; memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET; a.sin_port = htons(VEYD_PORT); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof(a)) != 0 || listen(s, 4) != 0) { note("port %d: %s (already running?)", VEYD_PORT, strerror(errno)); return 1; }
    note("version " VEYD_VERSION " answers on 127.0.0.1:%d", VEYD_PORT);
    own_pictures();
    while (!stop) {
        fd_set set; struct timeval tv = { 0, fg_quick() ? 10000 : 250000 };      /* (a game that starts does not wait) */
        FD_ZERO(&set); FD_SET(s, &set);
        if (select(s + 1, &set, NULL, NULL, &tv) > 0) { const int c = accept(s, NULL, NULL); if (c >= 0) { serve(c); close(c); } }
        struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); const uint64_t now = (uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u;
        static uint64_t last; const unsigned gone = last ? (unsigned)(now - last) : 0; last = now; fg_step(gone > 2000 ? 0 : gone);   /* (rest mode does not count) */
        if (pending[0]) {                           /* wait until nothing runs in front, at most 20 s */
            char id[32]; static char quiet[VEYD_TITLE + 1];
            if (strcmp(quiet, pending) != 0) { strcpy(quiet, pending); if (nexhen_quiet()) pending_ticks = -6; }     /* (1.5 s: nexHEN takes its own out of the way) */
            if (!running(id, sizeof(id)) && ++pending_ticks >= 2) {
                if ((pending_fg == 1 || pending_fg >= 10) && fg_full(pending)) pending_fg = 0;
                char name[256]; const int screen = !title_of(pending, name, sizeof(name)); if (screen) gate_open(pending);      /* every game gets 120 Hz and a variable refresh rate; media apps are left alone */
                const int said = launch(pending); note("start %s: 0x%08x", pending, (unsigned)said);
                if ((pending_fg || screen) && said >= 0) fg_begin(pending, pending_fg);
                pending[0] = quiet[0] = 0;
            }
            else if (id[0] && ++pending_ticks > 80) { note("%s still runs: %s is not started", id, pending); pending[0] = quiet[0] = 0; }
        }
    }
    gate_shut(); close(s); return 0;
}
