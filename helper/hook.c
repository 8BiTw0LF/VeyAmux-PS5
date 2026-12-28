/* See hook.h. The first half runs inside the game, on its own threads: it is copied there as it is, so it may use nothing outside
 * itself (no text, no tables, no calls the compiler makes up; the builds check). The game's code can be run but not read. The second
 * half puts it there. */
#include <signal.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#ifndef __linux__
#include <sys/sysctl.h>
#include <sys/user.h>
#include <sys/proc.h>
#endif
#include <ps5/kernel.h>
#include "hook.h"
#include "raw.h"

#define THERE __attribute__((section("vey_hook"), noinline, used))
extern const unsigned char __start_vey_hook[], __stop_vey_hook[];
#define PLACEHOLDER 0x5a48594556484f5aull           /* replaced by the address of struct hook */
static inline __attribute__((always_inline)) struct hook *ours(void) { uint64_t p; __asm__ volatile("movabsq %1, %0" : "=r"(p) : "i"(PLACEHOLDER)); return (struct hook *)p; }

typedef uint64_t (*flip_fn)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
typedef uint64_t (*register_fn)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
typedef int64_t (*size_fn)(void);
typedef int32_t (*free_fn)(int64_t, int64_t, uint64_t, int64_t *, uint64_t *);
typedef int32_t (*take_fn)(int64_t, int64_t, uint64_t, uint64_t, int32_t, int64_t *);
typedef int32_t (*map_fn)(void **, uint64_t, int32_t, int32_t, int64_t, uint64_t);
typedef int32_t (*output_fn)(int32_t, uint32_t, const void *, const void *, const void *);
typedef int32_t (*rate_fn)(int32_t, int32_t);
struct commands { uint32_t *bottom, *top, *up, *down; };       /* the head of the game's list of commands: it grows from up towards down */
typedef uint32_t *(*room_fn)(struct commands *, uint32_t);

static inline __attribute__((always_inline)) void fresh(volatile const void *at, uint32_t size) {    /* what the processor has of it goes to memory, or is forgotten */
    __asm__ volatile("mfence" ::: "memory");
    for (uint64_t p = (uint64_t)at & ~63ull; p < (uint64_t)at + size; p += 64) __asm__ volatile("clflush (%0)" :: "r"(p) : "memory");
    __asm__ volatile("mfence" ::: "memory");
}

THERE static void hook_door(struct door *d) {
    volatile unsigned char *const there = (volatile unsigned char *)d->at; const uint32_t n = d->size;
    if (d->kind == DOOR_CALL) d->said = ((flip_fn)d->at)(d->value[0], d->value[1], d->value[2], d->value[3], d->value[4], 0);
    else if (n <= HOOK_CHUNK) {
        if (d->kind == DOOR_GET) { fresh(there, n); for (uint32_t i = 0; i < n; ++i) d->bytes[i] = there[i]; }
        if (d->kind == DOOR_PUT) { for (uint32_t i = 0; i < n; ++i) there[i] = d->bytes[i]; fresh(there, n); }
    }
    __asm__ volatile("" ::: "memory"); d->answered = d->ask;
}

/* our commands in front of the picture in the game's buffer `now`; 1: the picture before it is to be shown first */
THERE static int hook_work(struct hook *s, struct commands *to, uint32_t now) {
    const uint32_t last = s->last; const int pair = s->crt ? s->run == 2 : last == (now ^ 1u); struct frames_run *const p = &s->program[now]; volatile uint32_t *const done = (volatile uint32_t *)(s->block + FRAMES_DONE);
    const uint32_t n = pair ? p->words_all : p->words_first, marks = pair ? p->marks_all : p->marks_first, from = s->value;
    s->last = 2; fresh(done, 4);
    if ((int32_t)(from - *done) > (int32_t)(p->raise * (s->crt ? 8 : 3))) { ++s->late; return 0; }
    if (to->bottom > to->up || to->up > to->down) { ++s->full; s->run = 0; return 0; }
    uint32_t *const at = ((room_fn)s->fn_room)(to, n); const int64_t got = at ? to->up - at : 0;
    if (got != n && got != (int64_t)n + 1) { ++s->full; s->run = 0; return 0; }      /* (what it gave stays: it does nothing) */
    const volatile uint32_t *const words = (const volatile uint32_t *)p->words, *const mark = (const volatile uint32_t *)p->marks; volatile uint32_t *const out = at;
    for (uint32_t i = 0; i < n; ++i) out[i] = words[i];
    if (got != n) out[n] = 0xffff1000u;             /* one word that does nothing */
    for (uint32_t i = 0; i < marks; ++i) out[mark[i] & 0xffff] = from + (mark[i] >> 16);
    s->value = from + p->raise; s->last = now; ++s->made;
    return pair && !s->crt;
}

THERE static uint64_t hook_flip(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    struct hook *const s = ours();
    s->index = (uint32_t)c; s->mode = (uint32_t)d; ++s->flips;
    if (s->door.ask != s->door.answered) hook_door(&s->door);
    const uint32_t run = s->run, now = (uint32_t)c - s->start;
    if (run && s->first && now < (s->crt ? s->count : 2)) { if (hook_work(s, (struct commands *)a, now) && run == 2) { ++s->shown; ((flip_fn)s->fn_flip)(a, b, s->first + now, d, e, f); } } else s->last = 2;
    return ((flip_fn)s->fn_flip)(a, b, c, d, e, f);
}

/* are these pictures of the kind it can work on? BLOCK_TAKEN: yes */
THERE static uint32_t hook_kind(const struct hook *s, const volatile uint64_t *all, uint32_t count, const volatile uint64_t *about) {
    const uint32_t width = (uint32_t)(about[1] >> 32), height = (uint32_t)about[2], format = (uint32_t)(about[4] >> 56); uint64_t meta = about[6];
    if ((s->crt ? !count || count > HOOK_BUFFERS : count != 2) || about[0] >> 32 || width < 1280 || width > 3840 || height < 720 || height > 2160 || (format != 0x80 && format != 0x81)) return BLOCK_KIND;
    for (uint32_t i = 0; i < count; ++i) meta |= all[i * 4 + 1];
    return meta ? BLOCK_COMPRESSED : BLOCK_TAKEN;
}
/* the first registration: can this game have it, and is there memory for it? */
THERE static uint32_t hook_take(struct hook *s, const volatile uint64_t *all, uint32_t count, const volatile uint64_t *about) {
    const uint32_t kind = hook_kind(s, all, count, about); int64_t at = 0; void *there = 0;
    if (!s->fn_take || !s->fn_map || !s->fn_room) return BLOCK_NOT_ASKED;
    if (kind != BLOCK_TAKEN) return kind;
    if (s->free_said || s->free < s->bytes + HOOK_RESERVE) return BLOCK_FEW;
    s->block_said = ((take_fn)s->fn_take)(0, ((size_fn)s->fn_size)(), s->bytes, 0x20000, 12, &at); if (s->block_said) return BLOCK_REFUSED;
    s->block_said = ((map_fn)s->fn_map)(&there, s->bytes, 0x33, 0, at, 0x20000); if (s->block_said || !there) return BLOCK_PLACE;
    volatile uint64_t *const head = there; for (uint32_t i = 0; i < 64; ++i) head[i] = 0;
    fresh(head, 512); s->block = (uint64_t)there;
    return BLOCK_TAKEN;
}

THERE static uint64_t hook_register(uint64_t handle, uint64_t set, uint64_t start, uint64_t buffers, uint64_t count, uint64_t attribute, uint64_t a7, uint64_t a8) {
    struct hook *const s = ours(); const volatile uint64_t *const all = (const volatile uint64_t *)buffers, *const about = (const volatile uint64_t *)attribute; volatile uint64_t list[16]; uint64_t said = 0; int ours_too = 0;
    s->run = 0; s->first = 0; s->last = 2;
    if (++s->entered == 1 && s->fn_size && s->fn_free) {
        int64_t at = 0; uint64_t most = 0; s->free_said = ((free_fn)s->fn_free)(0, ((size_fn)s->fn_size)(), 0x10000, &at, &most); s->free = most;
        if (buffers && attribute) s->block_why = hook_take(s, all, (uint32_t)count, about);
        if (s->block && s->fn_offers && s->fn_configure && s->fn_rate) {     /* 120 Hz, with the game kept at a picture for every second one until ours are there */
            s->offers = ((output_fn)s->fn_offers)((int32_t)handle, 15, 0, 0, 0);
            if (s->offers > 0) { s->configured = ((output_fn)s->fn_configure)((int32_t)handle, 15, 0, 0, 0); if (!s->configured) ((rate_fn)s->fn_rate)((int32_t)handle, 1); }
        }
    }
    const int fits = s->block && buffers && attribute && hook_kind(s, all, (uint32_t)count, about) == BLOCK_TAKEN;
    if (fits && !s->crt) {      /* with our two behind the game's: its first one's record, at our places */
        for (uint32_t i = 0; i < 16; ++i) list[i] = i < 8 ? all[i] : i & 3 ? all[i & 3] : s->block + FRAMES_HEAD + (i >> 3 & 1) * (i >> 2 & 1) * (uint64_t)FRAMES_PICTURE;
        said = ((register_fn)s->fn_register)(handle, set, start, (uint64_t)list, 4, attribute, a7, a8); s->joined = (int32_t)said; ours_too = (int32_t)said >= 0;
    }
    if (!ours_too) said = ((register_fn)s->fn_register)(handle, set, start, buffers, count, attribute, a7, a8);
    s->register_said = (uint32_t)said;
    if ((int32_t)said >= 0 && buffers && attribute) {
        s->count = 0; s->handle = (uint32_t)handle; s->set = (uint32_t)set; s->start = (uint32_t)start;
        for (uint32_t i = 0; i < 7; ++i) s->attribute[i] = about[i];
        for (uint32_t i = 0; i < HOOK_BUFFERS; ++i) { const int there = i < (uint32_t)count; s->data[i] = there ? all[i * 4] : 0; s->meta[i] = there ? all[i * 4 + 1] : 0; }
        s->count = (uint32_t)count; if (ours_too) s->first = (uint32_t)start + 2; else if (fits && s->crt) s->first = 1; ++s->sets;
    }
    ++s->registers;
    return said;
}

/* ---- a PS4 game: only looked at (hook.h) */
#define THERE4 __attribute__((section("vey_sight"), noinline, used))
extern const unsigned char __start_vey_sight[], __stop_vey_sight[];
typedef uint64_t (*submit_fn)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
typedef uint64_t (*workload_fn)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
static inline __attribute__((always_inline)) struct sight *noted(void) { return (struct sight *)(void *)ours(); }
THERE4 static void sight_lists(struct sight *s, uint32_t count, const uint64_t *lists, const uint32_t *sizes, uint32_t index, uint32_t mode) {
    s->index = index; s->mode = mode; s->lists = count;
    if (!count || count > 256 || !lists || !sizes) return;
    const uint32_t bytes = sizes[count - 1], n = bytes / 4; const volatile uint32_t *const w = (const volatile uint32_t *)lists[count - 1]; s->bytes = bytes;
    if (w && n >= 64 && bytes < (64u << 20)) for (uint32_t i = 0; i < 16; ++i) s->tail[i] = w[i < 8 ? n - 64 + i : n - 16 + i];
}
THERE4 static uint64_t sight_submit(uint64_t count, uint64_t lists, uint64_t sizes, uint64_t constants, uint64_t constant_sizes, uint64_t handle, uint64_t index, uint64_t mode, uint64_t arg) {
    struct sight *const s = noted(); if (!(s->calls[SIGHT_SUBMIT]++ & 63)) sight_lists(s, (uint32_t)count, (const uint64_t *)lists, (const uint32_t *)sizes, (uint32_t)index, (uint32_t)mode);
    return ((submit_fn)s->fn[SIGHT_SUBMIT])(count, lists, sizes, constants, constant_sizes, handle, index, mode, arg);
}
THERE4 static uint64_t sight_workload(uint64_t work, uint64_t count, uint64_t lists, uint64_t sizes, uint64_t constants, uint64_t constant_sizes, uint64_t handle, uint64_t index, uint64_t mode, uint64_t arg) {
    struct sight *const s = noted(); if (!(s->calls[SIGHT_WORKLOAD]++ & 63)) sight_lists(s, (uint32_t)count, (const uint64_t *)lists, (const uint32_t *)sizes, (uint32_t)index, (uint32_t)mode);
    return ((workload_fn)s->fn[SIGHT_WORKLOAD])(work, count, lists, sizes, constants, constant_sizes, handle, index, mode, arg);
}
THERE4 static uint64_t sight_video(uint64_t handle, uint64_t index, uint64_t mode, uint64_t arg, uint64_t e, uint64_t f) {
    struct sight *const s = noted(); ++s->calls[SIGHT_VIDEO]; s->index = (uint32_t)index; s->mode = (uint32_t)mode;
    return ((flip_fn)s->fn[SIGHT_VIDEO])(handle, index, mode, arg, e, f);
}
THERE4 static uint64_t sight_buffers(uint64_t handle, uint64_t start, uint64_t buffers, uint64_t count, uint64_t about, uint64_t f) {
    struct sight *const s = noted(); const uint64_t said = ((flip_fn)s->fn[SIGHT_BUFFERS])(handle, start, buffers, count, about, f); s->registers_said = (uint32_t)said;
    if ((int32_t)said >= 0 && buffers && about) {
        s->handle = (uint32_t)handle; s->start = (uint32_t)start; s->count = (uint32_t)count;
        for (uint32_t i = 0; i < 10; ++i) s->about[i] = ((const volatile uint32_t *)about)[i];
        for (uint32_t i = 0; i < HOOK_BUFFERS; ++i) s->data[i] = i < (uint32_t)count ? ((const volatile uint64_t *)buffers)[i] : 0;
    }
    ++s->calls[SIGHT_BUFFERS]; return said;
}

/* ---- this side */
#ifdef __linux__                                    /* (tests/hook_test.c) */
static char state_of(pid_t p) { char path[64], text[256], *end; FILE *f; size_t n; snprintf(path, sizeof(path), "/proc/%d/stat", (int)p); if (!(f = fopen(path, "r"))) return 0; n = fread(text, 1, sizeof(text) - 1, f); fclose(f); text[n] = 0; end = strrchr(text, ')'); return end && end[1] ? end[2] : 0; }
int hook_alive(pid_t p) { const char s = state_of(p); return s && s != 'Z' && s != 'X'; }
static int stands(pid_t p) { return state_of(p) == 'T'; }
#else
static int record_of(pid_t pid, struct kinfo_proc *out) {
    static union { struct kinfo_proc one; unsigned char room[8192]; } b; int name[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, pid }; size_t size = sizeof(b);
    if (pid <= 0 || sysctl(name, 4, &b, &size, NULL, 0) != 0 || size < sizeof(b.one) || b.one.ki_pid != pid) return 0;
    *out = b.one; return 1;
}
int hook_alive(pid_t p) {
    struct kinfo_proc k; if (!record_of(p, &k) || k.ki_stat == SZOMB || (k.ki_flag & P_WEXIT)) return 0;
    /* the SDK remembers where the kernel keeps a process and never looks again: a number used anew must not lead to the old one */
    int32_t pid = 0; const intptr_t at = kernel_get_proc(p); return at && kernel_copyout(at + KERNEL_OFFSET_PROC_P_PID, &pid, sizeof(pid)) == 0 && pid == p;
}
static int stands(pid_t p) { struct kinfo_proc k; return record_of(p, &k) && k.ki_stat == SSTOP; }
#endif

static int stop(pid_t game) {
    if (!hook_alive(game)) return -1;
    if (stands(game)) return 1;                     /* (another tool is at work in it) */
    if (kill(game, SIGSTOP) != 0) return -1;
    for (int i = 0; i < 250; ++i) { usleep(2000); if (stands(game)) { usleep(10000); return hook_alive(game) ? 0 : -1; } }   /* (then a moment for its other threads) */
    kill(game, SIGCONT); return -1;
}
/* Off on the console: a PS5 Pro (14.42) had a kernel panic with GTA VI on 27 December 2026, in the first version that reached a game's pages
 * by its page tables (raw.h). Not to be turned on before the cause is known. The tests define it. */
#ifndef HOOK_BY_TABLES
#define HOOK_BY_TABLES 0
#endif
static pid_t held;                                  /* the game we hold still right now: only then may its pages be reached past the console's own way */
static int by_tables(pid_t game) { return HOOK_BY_TABLES && held == game && stands(game) && hook_alive(game); }
static int get(pid_t game, uint64_t at, void *to, size_t size) {    /* a read that brought nothing also says yes: the last byte tells */
    unsigned char *const b = to; const size_t last = size - 1;
    b[last] = 0xa5; if (kernel_proc_copyout(game, (intptr_t)at, to, size) == 0) {
        if (b[last] != 0xa5) return 0;
        b[last] = 0x5a; if (kernel_proc_copyout(game, (intptr_t)at, to, size) == 0 && b[last] != 0x5a) return 0;
    }
    return by_tables(game) ? raw_get(game, at, to, size) : -1;
}
static int put(pid_t game, uint64_t at, const void *from, size_t size) {   /* within a page at a time, and read back */
    const unsigned char *b = from; unsigned char back[0x1000];
    while (size) {
        size_t n = 0x1000 - (size_t)(at & 0xfff); if (n > size) n = size;
        int same = kernel_proc_copyin(game, b, (intptr_t)at, n) == 0 && get(game, at, back, n) == 0 && memcmp(back, b, n) == 0;
        if (!same && by_tables(game)) same = raw_put(game, at, b, n) == 0 && get(game, at, back, n) == 0 && memcmp(back, b, n) == 0;
        if (!same) return -1;
        at += n; b += n; size -= n;
    }
    return 0;
}
/* A stretch of the room that nobody uses, with 64 bytes free around it, as near as possible to `wish`. Other tools for a game put their
 * pieces there too, most from the start on, and some of them only later: neither the start nor the end is a good place. What cannot be
 * read counts as used. 0: none */
struct look { unsigned unread, used, longest, first; unsigned char bytes[16]; };
static struct look looks[2];                        /* the code's room, and the notes' */
static uint64_t stretch(pid_t game, uint64_t room, uint64_t size, size_t need, uint64_t wish, struct look *l) {
    static unsigned char b[0x4000]; enum { MARGIN = 64 }; uint64_t best = 0, far = ~0ull;
    memset(l, 0, sizeof(*l)); if (size > sizeof(b) || !size) return 0;
    for (size_t at = 0; at < size; ) {
        size_t n = 0x1000 - (size_t)((room + at) & 0xfff); if (n > size - at) n = size - at;
        if (get(game, room + at, b + at, n) != 0) { memset(b + at, 1, n); l->unread += (unsigned)n; } else for (size_t i = at; i < at + n; ++i) if (b[i]) { if (!l->used++) { l->first = (unsigned)i; memcpy(l->bytes, b + i, size - i < 16 ? size - i : 16); } }
        at += n;
    }
    for (size_t at = 0, clear = 0; at < size; ++at) {               /* clear: how many zeros end here */
        clear = b[at] ? 0 : clear + 1; if (clear > l->longest) l->longest = (unsigned)clear;
        if (clear < need + 2 * MARGIN) continue;
        const uint64_t first = room + at + 1 - MARGIN - need, away = first > room + wish ? first - (room + wish) : room + wish - first;
        if (!(first & 15) && away < far) { far = away; best = first; }
    }
    return best;
}
const char *hook_seen(void) {
    static char text[320]; size_t at = 0;
    for (int i = 0; i < 2; ++i) {
        const struct look *const l = &looks[i]; at += (size_t)snprintf(text + at, sizeof(text) - at, "%s: %u bytes unread, %u used, longest free %u", i ? "; notes" : "code", l->unread, l->used, l->longest);
        if (l->used) { at += (size_t)snprintf(text + at, sizeof(text) - at, ", first at +%x:", l->first); for (int k = 0; k < 16; ++k) at += (size_t)snprintf(text + at, sizeof(text) - at, " %02x", l->bytes[k]); }
    }
    return text;
}
static uint64_t function(pid_t game, const char *const *libraries, const char *name) {
    for (; *libraries; ++libraries) { uint32_t h = 0; if (kernel_dynlib_handle(game, *libraries, &h) != 0) continue; const intptr_t a = kernel_dynlib_dlsym(game, h, name); if (a > 0) return (uint64_t)a; }
    return 0;
}

int hook_enter(pid_t game, const struct hook_place *at, uint64_t *data, int *detail) {
    static const char *const kernel[] = { "libkernel.sprx", "libkernel_sys.sprx", "libkernel_web.sprx", NULL }, *const agc[] = { "libSceAgc.sprx", NULL }, *const video[] = { "libSceVideoOut.sprx", NULL };
    unsigned char code[0x1000]; const size_t size = (size_t)(__stop_vey_hook - __start_vey_hook); struct hook s; int marks = 0, step;
    *detail = (int)size; memset(&s, 0, sizeof(s)); s.magic = HOOK_MAGIC; s.last = 2; s.crt = at->frames == 2; s.bytes = s.crt ? FRAMES_CRT_BYTES : FRAMES_BYTES;
    if (size > sizeof(code)) return HOOK_BIG;
    *detail = 0;
#define CODE_AT() stretch(game, at->code, at->code_room, size, at->code_room * 2 / 3, &looks[0])
#define NOTES_AT() stretch(game, at->data, at->data_room, sizeof(s), at->data_room * 2 / 5, &looks[1])
    if (!hook_alive(game)) return HOOK_STOP;
    step = stop(game); if (step) return step > 0 ? HOOK_BUSY : HOOK_STOP;
    held = game;
    do {
        step = HOOK_READ; if (get(game, at->flip, &s.fn_flip, 8) != 0 || get(game, at->set, &s.fn_register, 8) != 0) break;
        /* only the console's own functions: anything else is not linked yet, or another tool's hook */
        step = HOOK_FUNCTIONS; *detail = (function(game, agc, "sceAgcDcbSetFlip") != s.fn_flip || !s.fn_flip ? 1 : 0) | (function(game, video, "sceVideoOutRegisterBuffers2") != s.fn_register || !s.fn_register ? 2 : 0); if (*detail) break;
        s.fn_size = function(game, kernel, "sceKernelGetDirectMemorySize"); s.fn_free = function(game, kernel, "sceKernelAvailableDirectMemorySize");     /* (only to know; it goes without) */
        if (at->frames && s.fn_size && s.fn_free) {
            s.fn_take = function(game, kernel, "sceKernelAllocateDirectMemory"); s.fn_map = function(game, kernel, "sceKernelMapDirectMemory"); s.fn_room = function(game, agc, "sceAgcCbNop");
            if (!s.crt) { s.fn_offers = function(game, video, "sceVideoOutIsOutputSupported"); s.fn_configure = function(game, video, "sceVideoOutConfigureOutput"); s.fn_rate = function(game, video, "sceVideoOutSetFlipRate"); }
        }
        step = HOOK_CODE; *detail = kernel_get_vmem_protection(game, (intptr_t)at->code, 16); if (*detail < 0 || !(*detail & PROT_EXEC)) break;
        const uint64_t there = CODE_AT(); if (!there) { if (looks[0].unread) step = HOOK_WAIT; break; }
        step = HOOK_DATA; *detail = kernel_get_vmem_protection(game, (intptr_t)at->data, 16); if (*detail < 0 || !(*detail & PROT_WRITE)) break;
        const uint64_t notes = NOTES_AT(); if (!notes) { if (looks[1].unread) step = HOOK_WAIT; break; }
        memcpy(code, __start_vey_hook, size);
        for (size_t i = 0; i + 8 <= size; ++i) { uint64_t v; memcpy(&v, code + i, 8); if (v == PLACEHOLDER) { memcpy(code + i, &notes, 8); ++marks; } }
        const uint64_t moved = there - (uint64_t)(uintptr_t)__start_vey_hook, flip = moved + (uint64_t)(uintptr_t)hook_flip, set = moved + (uint64_t)(uintptr_t)hook_register;
        step = HOOK_BIG; *detail = marks; if (marks != 2) break;
        step = HOOK_WRITE; *detail = 0; if (put(game, notes, &s, sizeof(s)) != 0 || put(game, there, code, size) != 0) break;
        step = HOOK_SET; if (put(game, at->set, &set, 8) != 0) { *detail = put(game, at->set, &s.fn_register, 8); break; }
        step = HOOK_FLIP; if (put(game, at->flip, &flip, 8) != 0) { *detail = put(game, at->flip, &s.fn_flip, 8) | put(game, at->set, &s.fn_register, 8); break; }
        step = HOOK_IN; *data = notes; *detail = (int)(there - at->code) << 16 | (int)(notes - at->data);
    } while (0);
    held = 0; kill(game, SIGCONT);
    return step;
}
int hook_look(pid_t game, uint64_t data, struct hook *out) { return hook_alive(game) && get(game, data, out, sizeof(*out)) == 0 && out->magic == HOOK_MAGIC; }
int hook_send(pid_t game, uint64_t data, size_t at, const void *from, size_t size) {
    struct hook h; return at + size <= sizeof(h) && hook_look(game, data, &h) ? put(game, data + at, from, size) : -1;
}

int sight_enter(pid_t game, const struct sight_place *at, uint64_t *data, int *detail) {
    static const char *const gnm[] = { "libSceGnmDriver.sprx", "libSceGnmDriverForNeoMode.sprx", NULL }, *const video[] = { "libSceVideoOut.sprx", NULL };
    static const struct { const char *name; const char *const *libraries; } calls[SIGHT_CALLS] = { { "sceGnmSubmitAndFlipCommandBuffers", gnm }, { "sceGnmSubmitAndFlipCommandBuffersForWorkload", gnm }, { "sceVideoOutSubmitFlip", video }, { "sceVideoOutRegisterBuffers", video } };
    const uint64_t mine[SIGHT_CALLS] = { (uint64_t)(uintptr_t)sight_submit, (uint64_t)(uintptr_t)sight_workload, (uint64_t)(uintptr_t)sight_video, (uint64_t)(uintptr_t)sight_buffers };
    unsigned char code[0x1000]; const size_t size = (size_t)(__stop_vey_sight - __start_vey_sight); struct sight s; int marks = 0, step, k;
    *detail = (int)size; memset(&s, 0, sizeof(s)); s.magic = SIGHT_MAGIC; if (size > sizeof(code)) return HOOK_BIG;
    *detail = 0; if (!hook_alive(game)) return HOOK_STOP;
    step = stop(game); if (step) return step > 0 ? HOOK_BUSY : HOOK_STOP;
    held = game;
    do {
        step = HOOK_READ; for (k = 0; k < SIGHT_CALLS; ++k) if (at->slot[k] && get(game, at->slot[k], &s.fn[k], 8) != 0) break;
        if (k < SIGHT_CALLS) break;
        step = HOOK_FUNCTIONS; for (k = 0; k < SIGHT_CALLS; ++k) if (at->slot[k] && (!s.fn[k] || function(game, calls[k].libraries, calls[k].name) != s.fn[k])) *detail |= 1 << k;
        if (*detail) break;
        step = HOOK_CODE; *detail = kernel_get_vmem_protection(game, (intptr_t)at->code, 16); if (*detail < 0 || !(*detail & PROT_EXEC)) break;
        const uint64_t there = CODE_AT(); if (!there) { if (looks[0].unread) step = HOOK_WAIT; break; }
        step = HOOK_DATA; *detail = kernel_get_vmem_protection(game, (intptr_t)at->data, 16); if (*detail < 0 || !(*detail & PROT_WRITE)) break;
        const uint64_t notes = NOTES_AT(); if (!notes) { if (looks[1].unread) step = HOOK_WAIT; break; }
        memcpy(code, __start_vey_sight, size);
        for (size_t i = 0; i + 8 <= size; ++i) { uint64_t v; memcpy(&v, code + i, 8); if (v == PLACEHOLDER) { memcpy(code + i, &notes, 8); ++marks; } }
        step = HOOK_BIG; *detail = marks; if (marks != SIGHT_CALLS) break;
        step = HOOK_WRITE; *detail = 0; if (put(game, notes, &s, sizeof(s)) != 0 || put(game, there, code, size) != 0) break;
        step = HOOK_SET; for (k = 0; k < SIGHT_CALLS; ++k) if (at->slot[k]) { const uint64_t to = there + (mine[k] - (uint64_t)(uintptr_t)__start_vey_sight); if (put(game, at->slot[k], &to, 8) != 0) break; }
        if (k < SIGHT_CALLS) { for (; k >= 0; --k) if (at->slot[k]) *detail |= put(game, at->slot[k], &s.fn[k], 8); break; }      /* (all of them back) */
        step = HOOK_IN; *data = notes;
    } while (0);
    held = 0; kill(game, SIGCONT);
    return step;
}
int sight_look(pid_t game, uint64_t data, struct sight *out) { return hook_alive(game) && get(game, data, out, sizeof(*out)) == 0 && out->magic == SIGHT_MAGIC; }
