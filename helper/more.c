/* See more.h. The first function runs inside the shell: it is copied there as it is, so it may use nothing outside itself.
 * Copyright (C) 2026 gasb07, 2027 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-only */
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <ps5/kernel.h>
#include "more.h"

extern const unsigned char __start_vey_mount[], __stop_vey_mount[];
#define PLACEHOLDER 0x5a544e554f4d5a5aull           /* replaced by the address of the notes */
#define GAME 0xf000u                                /* the first word of the call's first argument, for a game; its title id follows */
typedef uint64_t (*call_fn)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);

__attribute__((section("vey_mount"), noinline, used)) static uint64_t shell_mount(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    uint64_t p; __asm__ volatile("movabsq %1, %0" : "=r"(p) : "i"(PLACEHOLDER)); struct more_notes *const s = (struct more_notes *)p;
    const int game = a && *(const volatile uint32_t *)a == GAME; const volatile char *const title = (const volatile char *)(a + 4);
    for (uint32_t i = 0; game && s->owned && i < 20000; ++i) ((call_fn)s->fn_sleep)(500, 0, 0, 0, 0, 0);
    if (game && s->owned) { ++s->refused; return 0x80020010u; }      /* (busy: better not started than with a number that is not for it) */
    const uint64_t said = ((call_fn)s->original)(a, b, c, d, e, f); ++s->calls;
    if (!game || (int32_t)said < 0 || !s->armed) return said;
    for (uint32_t i = 0; i < 9; ++i) if (title[i] != s->title[i]) return said;
    s->armed = 0; s->said = (int32_t)said; s->category = GAME; s->state = MORE_MOUNTED;
    for (uint32_t i = 0; !s->claim && i < 2000; ++i) ((call_fn)s->fn_sleep)(500, 0, 0, 0, 0, 0);
    if (!s->claim) { s->state = MORE_LATE; return said; }
    s->state = MORE_HELD; for (uint32_t i = 0; !s->go && i < 10000; ++i) ((call_fn)s->fn_sleep)(500, 0, 0, 0, 0, 0);
    s->state = MORE_WENT; return said;
}

/* where it lies in the kernel's data, on the firmwares it was seen to work on */
struct layout { uint32_t firmware, added, container, backing, number, profile, most; uint16_t category, flags, extra; };
static const struct layout layouts[] = {
    { 0x0900, 0x2d940b8, 0x2d8dfe0, 0x2d8dfb8, 0x2d94110, 0x2d95400, 0x2d95418, 0x118, 0x140, 0xb0 }, { 0x1001, 0x2d5c0b8, 0x2d55fe0, 0x2d55fb8, 0x2d5c110, 0x2d5d400, 0x2d5d418, 0x118, 0x140, 0xb0 },
    { 0x1202, 0x2e880b8, 0x2e81fe0, 0x2e81fb8, 0x2e88110, 0x2e89400, 0x2e89418, 0x118, 0x140, 0xb0 }, { 0x1220, 0x2e880b8, 0x2e81fe0, 0x2e81fb8, 0x2e88110, 0x2e89400, 0x2e89418, 0x118, 0x140, 0xb0 },
    { 0x1270, 0x2e880b8, 0x2e81fe0, 0x2e81fb8, 0x2e88110, 0x2e89400, 0x2e89418, 0x118, 0x140, 0xb0 }, { 0x1300, 0x2ee00b8, 0x2ed9fe0, 0x2ed9fb8, 0x2ee0110, 0x2ee1400, 0x2ee1418, 0x118, 0x140, 0xb0 },
    { 0x1320, 0x2ee00b8, 0x2ed9fe0, 0x2ed9fb8, 0x2ee0110, 0x2ee1400, 0x2ee1418, 0x118, 0x140, 0xb0 }, { 0x1360, 0x2ef40b8, 0x2eedfe0, 0x2eedfb8, 0x2ef4110, 0x2ef5400, 0x2ef5418, 0x118, 0x140, 0xb0 },
    { 0x1442, 0x2f040b8, 0x2efe000, 0x2efe008, 0x2f04110, 0x2f05400, 0x2f05418, 0x128, 0x150, 0 } };
#define ADDED 0xc0000000ull                         /* 3 GiB */
#define USUAL 0x150000000ull                        /* 5.25 GiB */
#define EXTRA 0x1c000000ull                         /* where it is not noted (14.42) */
struct state { uint64_t added, most, container, budget, reserved, available, backing, extra; uint32_t number, profile, category, app; uint8_t flags, mode; };
static const struct layout *layout_of(uint32_t firmware) { for (size_t i = 0; i < sizeof(layouts) / sizeof(layouts[0]); ++i) if (layouts[i].firmware == firmware >> 16) return &layouts[i]; return NULL; }
int more_known(uint32_t firmware) { return layout_of(firmware) != NULL; }

static struct { more_tell tell; struct more_place at; const struct layout *as; uint64_t stub, notes; char title[16]; int state, told; unsigned age, look; uint32_t app; } o;
enum { OFF, WAITS, OWNS };
static void say(const char *format, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *format, ...) { char text[400]; va_list a; va_start(a, format); vsnprintf(text, sizeof(text), format, a); va_end(a); if (o.tell) o.tell(text); }
static int get(uint32_t at, void *to, size_t size) { return kernel_copyout(KERNEL_ADDRESS_DATA_BASE + (intptr_t)at, to, size) ? -1 : 0; }
#ifndef MORE_LOWEST
#define MORE_LOWEST 0xffff800000000000ull           /* (tests/more_test.c has another one) */
#endif
static int there(uint64_t p) { return p >= MORE_LOWEST && p < 0xffffffff00000000ull && !(p & 7); }
static int look(struct state *s) {                  /* 0: read, and nothing changed meanwhile */
    const struct layout *const l = o.as; uint64_t again = 0, about = 0; unsigned char b[0x158]; memset(s, 0, sizeof(*s));
    if (get(l->added, &s->added, 8) || get(l->most, &s->most, 8) || get(l->number, &s->number, 4) || get(l->profile, &s->profile, 4) || get(l->container, &s->container, 8)) return -1;
    if (!s->container) return 0;
    if (!there(s->container) || kernel_copyout((intptr_t)s->container, b, l->flags + 1u)) return -1;
    memcpy(&about, b + 8, 8); memcpy(&s->budget, b + 0x38, 8); memcpy(&s->reserved, b + 0x40, 8); memcpy(&s->available, b + 0x80, 8); memcpy(&s->category, b + l->category, 4); memcpy(&s->app, b + l->category + 4, 4); s->flags = b[l->flags];
    if (l->extra) memcpy(&s->extra, b + l->extra, 8); else s->extra = EXTRA;
    return !there(about) || kernel_copyout((intptr_t)(about + 0x58), &s->mode, 1) || get(l->backing, &s->backing, 8) || get(l->container, &again, 8) || again != s->container ? -1 : 0;
}
static uint64_t expected(const struct state *s) { return USUAL + s->extra + ADDED + 0x20000000ull; }      /* (the last half GiB: not every game gets it) */
/* everything as it is for a PS4 game on the Pro that has its place and is not started yet, and nobody has touched it; what it is not, or NULL */
static const char *unfit(const struct state *s) {
    if (!s->container || !s->app || s->category != GAME) return "its place was not found";
    if (s->mode != 2) return "it runs as on a PS4, not as on a PS4 Pro";
    if (s->added || s->most) return "another tool gives more memory already";
    if (s->flags & 0xc0 || s->budget || s->reserved) return "it has its memory already";
    if (s->number != 1 || s->profile != 1 || s->backing != 0x100000000ull || s->extra > 0x40000000ull || s->extra & 0x3fff) return "the console's numbers are not as they should be";
    return s->available < s->backing || s->available - s->backing < expected(s) ? "the console has no more" : NULL;
}
/* one byte: 0 or 0xc0. 0: it is so */
static int number(int on) { const uint8_t b = on ? 0xc0 : 0; uint64_t now = 1; kernel_copyin(&b, KERNEL_ADDRESS_DATA_BASE + (intptr_t)o.as->added + 3, 1); return get(o.as->added, &now, 8) || now != (on ? ADDED : 0) ? -1 : 0; }
static int note(size_t at, uint32_t v) { return hook_put(o.at.pid, o.notes + at, &v, 4); }
#define NOTE(what, v) note(offsetof(struct more_notes, what), v)
static void out(void) { if (o.stub && hook_put(o.at.pid, o.at.slot, &o.at.function, 8) != 0) say("the shell's pointer could not be put back"); o.state = OFF; }

/* a piece of ours that the pointer leads to */
static uint64_t ours(const struct more_place *at, uint64_t to) {
    unsigned char b[0x200]; uint64_t magic = 0; if (to < at->code.at || to + sizeof(b) > at->code.at + at->code.size || hook_get(at->pid, to, b, sizeof(b)) != 0) return 0;
    for (size_t i = 0; i + 8 <= sizeof(b); ++i) { uint64_t v; memcpy(&v, b + i, 8); if (v >= at->data.at && v < at->data.at + at->data.size && hook_get(at->pid, v, &magic, 8) == 0 && magic == MORE_MAGIC) return v; }
    return 0;
}
int more_back(const struct more_place *at, more_tell tell) {
    uint64_t to = 0, now = 0; struct more_notes n; if (o.state != OFF) return 1;
    o.tell = tell; o.as = layout_of(kernel_get_fw_version()); if (!o.as || !at->slot || !at->function || hook_get(at->pid, at->slot, &to, 8) != 0 || to == at->function) return 0;
    const uint64_t notes = ours(at, to); if (!notes || hook_get(at->pid, notes, &n, sizeof(n)) != 0) return 0;
    o.at = *at; o.stub = to; o.notes = notes; memcpy(o.title, n.title, sizeof(o.title)); o.title[9] = 0; o.age = o.look = 0; o.told = 1;
    if (!n.owned || get(o.as->added, &now, 8) || now != ADDED) { NOTE(armed, 0); NOTE(owned, 0); out(); return 0; }
    o.state = OWNS; say("%s still has more memory", o.title); return 1;
}
int more_start(const struct more_place *at, const char *title, more_tell tell) {
    const size_t size = (size_t)(__stop_vey_mount - __start_vey_mount); unsigned char code[0x300]; struct more_notes n; uint64_t to = 0, now = 1; int detail = 0, marks = 0;
    o.tell = tell; o.as = layout_of(kernel_get_fw_version()); if (!o.as) { say("more memory: this firmware is not known to it"); return 0; }
    if (o.state == OWNS) { say("more memory: %s still has it", o.title); return 0; }
    if (o.state == WAITS) out();
    if (strlen(title) != 9 || size > sizeof(code) || !at->slot || !at->function || !at->sleep || hook_get(at->pid, at->slot, &to, 8) != 0) { say("more memory: the shell's call was not found"); return 0; }
    if (get(o.as->added, &now, 8) || now) { say("more memory: another tool gives it already (%llx)", (unsigned long long)now); return 0; }
    if (to != at->function) { say("more memory: another tool has the shell's call (%llx)", (unsigned long long)to); return 0; }
    if (o.at.pid != at->pid || !o.stub) {
        struct hook_room code_room[HOOK_ROOMS] = { at->code }, data_room[HOOK_ROOMS] = { at->data };
        o.stub = hook_space(at->pid, code_room, PROT_EXEC, size, 1, &detail); o.notes = o.stub ? hook_space(at->pid, data_room, PROT_WRITE, sizeof(n), 0, &detail) : 0; if (!o.notes) { o.stub = 0; say("more memory: no room in the shell (%x)", (unsigned)detail); return 0; }
    }
    o.at = *at; snprintf(o.title, sizeof(o.title), "%s", title); memcpy(code, __start_vey_mount, size);
    for (size_t i = 0; i + 8 <= size; ++i) { uint64_t v; memcpy(&v, code + i, 8); if (v == PLACEHOLDER) { memcpy(code + i, &o.notes, 8); ++marks; } }
    memset(&n, 0, sizeof(n)); n.magic = MORE_MAGIC; n.original = at->function; n.fn_sleep = at->sleep; memcpy(n.title, title, 9); n.armed = 1; const uint64_t in = o.stub + ((uint64_t)(uintptr_t)shell_mount - (uint64_t)(uintptr_t)__start_vey_mount);
    if (marks != 1 || hook_put(at->pid, o.notes, &n, sizeof(n)) != 0 || hook_put(at->pid, o.stub, code, size) != 0) { o.stub = 0; say("more memory: the shell's memory cannot be written"); return 0; }
    if (hook_put(at->pid, at->slot, &in, 8) != 0) { out(); say("more memory: the shell's pointer cannot be written"); return 0; }
    o.state = WAITS; o.age = o.look = 0; o.told = 0; return 1;
}
static void give(void) {                            /* the game has its place, and waits */
    struct more_notes n; struct state s; if (NOTE(claim, 1) != 0) { out(); return; }
    for (int i = 0; i < 2000 && hook_get(o.at.pid, o.notes, &n, sizeof(n)) == 0 && n.state == MORE_MOUNTED; ++i) usleep(500);
    if (hook_get(o.at.pid, o.notes, &n, sizeof(n)) != 0 || n.state != MORE_HELD) { say("more memory: %s did not wait (%u)", o.title, n.state); out(); return; }
    const int e = look(&s); const char *const why = e ? "the console's numbers cannot be read" : unfit(&s);
    if (why) { NOTE(go, 1); say("more memory: not for %s: %s (mode %u, category %x, %llu MiB there)", o.title, why, s.mode, s.category, (unsigned long long)(s.available > s.backing ? s.available - s.backing : 0) >> 20); out(); return; }
    if (NOTE(owned, 1) != 0) { NOTE(go, 1); out(); return; }
    if (number(1) != 0) { const int back = number(0); if (!back) NOTE(owned, 0); NOTE(go, 1); say("more memory: it could not be written%s", back ? ". Start the console anew before the next game" : ""); if (back) { o.state = OWNS; o.app = 0; } else out(); return; }
    o.app = s.app; o.state = OWNS; o.look = 0; NOTE(go, 1); say("more memory: %s gets 3 GiB more", o.title);
}
int more_has(void) { return o.state == OWNS; }
int more_step(unsigned ms, int runs) {
    if (o.state == OFF) return 0;
    o.age += ms; if (!hook_alive(o.at.pid)) { o.state = OFF; o.stub = 0; return 0; }
    if (o.state == WAITS) {
        struct more_notes n; if (hook_get(o.at.pid, o.notes, &n, sizeof(n)) != 0) { out(); return 0; }
        if (n.state == MORE_MOUNTED) { give(); return 1; }
        if (n.state != MORE_IDLE || o.age > 30000) { say("more memory: %s", n.state == MORE_LATE ? "the game did not wait long enough" : "the game did not come by"); out(); return 0; }
        return 1;
    }
    if ((o.look += ms) < 250) return 0;
    o.look = 0; struct state s; if (look(&s) != 0) return 0;
    if (s.container && s.app == o.app && s.flags & 0x40 && !o.told) { o.told = 1; say("more memory: %s has %llu MiB now", o.title, (unsigned long long)s.budget >> 20); }
    if (s.container || s.number || runs) return 0;
    if (s.added == ADDED && number(0) != 0) { if (o.told < 2) say("more memory: the console's number could not be put back. Start the console anew before the next game"); o.told = 2; return 0; }
    NOTE(owned, 0); out(); say("more memory: as it was"); return 0;
}
#ifdef __linux__
void more_forget(void); void more_forget(void) { memset(&o, 0, sizeof(o)); }        /* (for the test: a helper that knows nothing) */
#endif
