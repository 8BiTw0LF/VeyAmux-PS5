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
#include "director.h"
#include "hook.h"
#include "imports.h"
#include "room.h"
#endif
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "protocol.h"

static const char *root = "";                       /* "" on the console */
static char pending[VEYD_TITLE + 1];                /* the game to start when VeyAmux is gone */
static int pending_ticks, pending_fg;                /* pending_fg: 1 with frame generation, 1 + n with old screen n */

static void note(const char *format, ...) __attribute__((format(printf, 1, 2)));
static void note(const char *format, ...) { va_list a; va_start(a, format); printf("[veyamuxd] "); vprintf(format, a); printf("\n"); va_end(a); fflush(stdout); }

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
static int room_of(const char *id, struct room *code, struct room *data) {     /* from the head of the game's program */
    static const char *const places[] = { "/mnt/sandbox/%s_000/app0/eboot.bin", "/mnt/sandbox/%s_001/app0/eboot.bin", "/system_ex/app/%s/eboot.bin", "/user/app/%s/eboot.bin" };
    int said = -9;
    for (size_t i = 0; i < sizeof(places) / sizeof(places[0]); ++i) {
        char path[128]; unsigned char head[0x2000]; snprintf(path, sizeof(path), places[i], id); FILE *f = fopen(path, "rb"); if (!f) continue;
        const size_t n = fread(head, 1, sizeof(head), f); fclose(f); const int e = room_find(head, n, code, data);
        record("fg: %s: %d; room behind the code %llx (%llu), behind the data %llx (%llu)", path, e, (unsigned long long)code->at, (unsigned long long)code->size, (unsigned long long)data->at, (unsigned long long)data->size);
        if (e == 0) return 0;
        said = e;
    }
    return said;
}
enum { FG_OFF, FG_START, FG_LINK, FG_SET, FG_RUNS, FG_SIGHT };
static struct { char id[VEYD_TITLE + 1]; int look_of, state, tries, waits, said; unsigned ms, age, next, look; pid_t game; struct hook_place at; uint64_t data; uint32_t flips; int busy; } fg;
static void fg_end(const char *why, int number) { record("fg: %s (%d)", why, number); fg.state = FG_OFF; }
static const char *const looks[] = { "frame generation", "CRT-Geom", "CRT-Lottes", "CRT-Easymode", "zfast-CRT", "LCD" };
static void fg_begin(const char *id, int how) { char name[256]; memset(&fg, 0, sizeof(fg)); fg.look_of = how - 1; fg.at.frames = how > 1 ? 2 : 1; snprintf(fg.id, sizeof(fg.id), "%s", id); fg.state = FG_START; game_name(id, name, sizeof(name)); record("---- %s (%s), firmware %08x: %s; attribute3 %llx", id, name, kernel_get_fw_version(), id[0] == 'C' ? "a look at how it shows its picture" : looks[fg.look_of], (unsigned long long)game_screen(id)); }
static int fg_quick(void) { return fg.state == FG_START || fg.state == FG_LINK || (fg.state != FG_OFF && fg.busy == 1); }
static void fg_told(const char *text) { record("%s", text); }
/* a PS4 game: its way of showing a picture is only looked at (hook.h) */
static void sight_link(const struct import *all, int n) {
    static const int kinds[SIGHT_CALLS] = { FLIP_GNM, FLIP_GNM_WORK, FLIP_VIDEO, FLIP_BUFFERS }; struct sight_place at; struct room code, data; uint64_t base = 0; int flips = 0, detail = 0; memset(&at, 0, sizeof(at));
    for (int i = 0; i < n; ++i) for (int k = 0; k < SIGHT_CALLS; ++k) if (all[i].kind == kinds[k] && all[i].slot) { if (!all[i].linked) return; at.slot[k] = all[i].slot; base = all[i].base; flips += k != SIGHT_BUFFERS; }
    if (!flips || !at.slot[SIGHT_BUFFERS]) { char text[200] = ""; size_t m = 0; for (int i = 0; i < n && m < sizeof(text); ++i) m += (size_t)snprintf(text + m, sizeof(text) - m, " %s", import_names[all[i].kind]); record("ps4: it uses%s", text); fg_end("this PS4 game shows its picture in a way that is not known yet", n); return; }
    if (fg.age < fg.next) return;
    const int said = room_of(fg.id, &code, &data); if (said) { fg_end("no room found in this game", said); return; }
    at.code = base + code.at; at.code_room = code.size; at.data = base + data.at; at.data_room = data.size;
    const int e = sight_enter(fg.game, &at, &fg.data, &detail); if (e == HOOK_BUSY) return;
    if (e == HOOK_WAIT || e == HOOK_FUNCTIONS) { fg.next = fg.age + 200; if (++fg.waits < 25) return; }
    record("ps4: process %d, %u ms after it was seen: step %d, %x; calls %d%d%d%d; %s", (int)fg.game, fg.age, e, (unsigned)detail, at.slot[0] != 0, at.slot[1] != 0, at.slot[2] != 0, at.slot[3] != 0, hook_seen());
    if (e != HOOK_IN) { fg_end("the game runs without it", e); return; }
    fg.state = FG_SIGHT; fg.age = fg.ms = 0;
}
static void sight_say(void) {
    struct sight s; char text[400]; size_t m = 0; if (!sight_look(fg.game, fg.data, &s)) return;
    record("ps4, after %u s: calls %u %u %u %u; screen %x said %08x, %u buffers from %u; last picture %u mode %u, %u lists, the last of %u bytes", fg.age / 1000, s.calls[0], s.calls[1], s.calls[2], s.calls[3], s.handle, s.registers_said, s.count, s.start, s.index, s.mode, s.lists, s.bytes);
    for (int i = 0; i < 10; ++i) m += (size_t)snprintf(text + m, sizeof(text) - m, " %x", s.about[i]);
    m += (size_t)snprintf(text + m, sizeof(text) - m, "; ends"); for (int i = 0; i < 16; ++i) m += (size_t)snprintf(text + m, sizeof(text) - m, " %08x", s.tail[i]);
    record("ps4: buffers %llx %llx %llx, described%s", (unsigned long long)s.data[0], (unsigned long long)s.data[1], (unsigned long long)s.data[2], text);
}
static void fg_link(void) {                         /* the program is there within moments; then the console fills its pointers in */
    struct import all[FLIP_KINDS]; int modules, linked = 0, detail = 0, others = 0; const int n = imports_find(fg.game, all, FLIP_KINDS, &modules, 1); uint64_t base = 0;
    if (n <= 0) return;
    if (fg.id[0] == 'C') { sight_link(all, n); return; }
    fg.at.flip = fg.at.set = 0;
    for (int i = 0; i < n; ++i) {
        if (all[i].kind == FLIP_AGC) fg.at.flip = all[i].slot; else if (all[i].kind == FLIP_BUFFERS2) fg.at.set = all[i].slot; else { others += all[i].kind != FLIP_PAD; continue; }
        linked += all[i].linked; base = all[i].base;
    }
    if (!fg.at.flip || !fg.at.set) { fg_end("this game shows its picture in a way that is not supported yet", others); return; }
    if (linked < 2) return;
    if (!fg.at.code) {
        struct room code, data; const int e = room_of(fg.id, &code, &data); if (e) { fg_end("no room found in this game", e); return; }
        fg.at.code = base + code.at; fg.at.code_room = code.size; fg.at.data = base + data.at; fg.at.data_room = data.size;
    }
    if (fg.age < fg.next) return;
    if (!fg.waits && !fg.tries) record("fg: going into process %d", (int)fg.game);
    const int e = hook_enter(fg.game, &fg.at, &fg.data, &detail);
    if (e == HOOK_BUSY) return;                     /* (another tool holds the game: after it) */
    if (e == HOOK_WAIT) { if (!fg.waits++) record("fg: waiting for the game's pages: %s", hook_seen()); fg.next = fg.age + 200; if (fg.waits >= 5) fg_end("this game's code cannot be read: not supported yet", fg.waits); return; }
    if (e == HOOK_FUNCTIONS && ++fg.tries < 10) return;             /* (not yet) */
    record("fg: process %d, %u ms after it was seen: step %d, %x, %d waits; %s", (int)fg.game, fg.age, e, (unsigned)detail, fg.waits, hook_seen());
    if (e != HOOK_IN) { fg_end("the game runs without it", e); return; }
    fg.state = FG_SET; fg.age = 0; fg.busy = 1; director_begin(fg.game, fg.data, fg.look_of, fg_told);
}
static void fg_say(const char *when, const struct hook *h) {
    record("fg, %s: calls %u/%u (%08x), pictures %u, last %d mode %u; screen %x set %u, %u buffers from %u, %u x %u, format %llx, tiling %u, compression %llx; free %llu KiB (%08x)", when, h->entered, h->registers, h->register_said, h->flips, (int)h->index, h->mode,
        h->handle, h->set, h->count, h->start, (unsigned)(h->attribute[1] >> 32), (unsigned)h->attribute[2], (unsigned long long)h->attribute[4], (unsigned)(h->attribute[0] >> 32), (unsigned long long)h->attribute[6], (unsigned long long)(h->free >> 10), (unsigned)h->free_said);
}
static void fg_buffers(const struct hook *h) { for (unsigned i = 0; i < HOOK_BUFFERS && i < h->count; ++i) record("fg: buffer %u at %llx, its compression at %llx", h->start + i, (unsigned long long)h->data[i], (unsigned long long)h->meta[i]); }
static void fg_step(unsigned ms) {
    struct hook h;
    if (fg.state == FG_OFF) return;
    fg.ms += ms; fg.age += ms;
    if (fg.state == FG_START) {
        if ((fg.game = process(fg.id)) > 0) { fg.state = FG_LINK; fg.age = 0; } else if (fg.age > 40000) fg_end("the game did not start", 0);
        return;
    }
    if (fg.state == FG_LINK) {
        if (!hook_alive(fg.game)) fg_end("the game ended while it started, before anything was changed", 0); else if (fg.age > 20000) { if (fg.waits) record("fg: %s", hook_seen()); fg_end("the game was not ready in time", fg.waits); } else fg_link();
        return;
    }
    if (fg.state == FG_SIGHT) {
        static const unsigned at[4] = { 5, 20, 60, 300 };
        if (!hook_alive(fg.game)) { record("ps4: %s has ended after %u s", fg.id, fg.age / 1000); fg.state = FG_OFF; } else if (fg.said < 4 && fg.age / 1000 >= at[fg.said]) { ++fg.said; sight_say(); }
        return;
    }
    if (fg.busy) { const unsigned gone = fg.ms; fg.ms = 0; fg.busy = director_step(gone); fg.look += gone; } else fg.look = fg.ms;
    if (fg.look < 1000) return;
    fg.look = fg.ms = 0;
    if (!hook_alive(fg.game)) { record("fg: %s has ended after %u s", fg.id, fg.age / 1000); fg.state = FG_OFF; return; }
    if (!hook_look(fg.game, fg.data, &h)) return;
    if (fg.state == FG_SET) {
        if (h.registers && h.flips) { fg_say("the first pictures", &h); fg_buffers(&h); fg.state = FG_RUNS; fg.age = 0; fg.flips = h.flips; }
        else if (fg.age > 30000 && !fg.said) { fg.said = 1; fg_say("nothing shown in 30 s", &h); }
        return;
    }
    static const unsigned when[3] = { 10, 30, 120 };                /* seconds */
    if (fg.said < 5) { if (fg.said < 2) fg.said = 2; if (fg.age / 1000 >= when[fg.said - 2]) { char t[64]; snprintf(t, sizeof(t), "after %u s, %u a second", fg.age / 1000, (h.flips - fg.flips) / (fg.age / 1000)); fg_say(t, &h); ++fg.said; } }
}
#else
static void fg_begin(const char *id, int how) { note("%s in %s", how > 1 ? "an old screen" : "frame generation", id); }
static int fg_quick(void) { return 0; }
static void fg_step(unsigned ms) { (void)ms; }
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
/* attribute3 of a PS5 game: with bits 0x80040 the console lets it have a screen of 120 Hz, without them never (0x80290016). -1: it does not say */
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
        const int n = snprintf(path, sizeof(path), "%s/%s/%s/%s", home, u->d_name, id[0] == 'P' ? "savedata_prospero" : "savedata", id);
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
    if (strcmp(line, "HELLO") == 0) answer(client, "OK 0 veyamuxd " VEYD_VERSION "\n", NULL, 0);
    else if (strcmp(line, "LIST") == 0) list(client);
    else if (strcmp(line, "STOP") == 0) { answer(client, "OK 0\n", NULL, 0); stop = 1; }
    else if (strcmp(line, "LAUNCH") == 0 && id && strlen(id) == VEYD_TITLE + 3 && strcmp(id + VEYD_TITLE, " FG") == 0 && (id[VEYD_TITLE] = 0, valid(id))) {
        snprintf(pending, sizeof(pending), "%s", id); pending_ticks = 0; pending_fg = 1;
        answer(client, "OK 0\n", NULL, 0); note("%s starts with frame generation when VeyAmux has closed", id);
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
            char id[32];
            if (!running(id, sizeof(id)) && ++pending_ticks >= 2) {
                const int said = launch(pending); note("start %s: 0x%08x", pending, (unsigned)said);
                if (pending_fg && said >= 0) fg_begin(pending, pending_fg);
                pending[0] = 0;
            }
            else if (id[0] && ++pending_ticks > 80) { note("%s still runs: %s is not started", id, pending); pending[0] = 0; }
        }
    }
    close(s); return 0;
}
