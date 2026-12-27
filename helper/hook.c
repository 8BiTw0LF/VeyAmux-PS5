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

THERE static uint64_t hook_flip(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    struct hook *const s = ours();
    s->index = (uint32_t)c; s->mode = (uint32_t)d; ++s->flips;
    return ((flip_fn)s->fn_flip)(a, b, c, d, e, f);
}

THERE static uint64_t hook_register(uint64_t handle, uint64_t set, uint64_t start, uint64_t buffers, uint64_t count, uint64_t attribute, uint64_t a7, uint64_t a8) {
    struct hook *const s = ours();
    if (++s->entered == 1 && s->fn_size && s->fn_free) {
        int64_t at = 0; uint64_t most = 0; s->free_said = ((free_fn)s->fn_free)(0, ((size_fn)s->fn_size)(), 0x10000, &at, &most); s->free = most;
    }
    const uint64_t said = ((register_fn)s->fn_register)(handle, set, start, buffers, count, attribute, a7, a8);
    s->register_said = (uint32_t)said;
    if ((int32_t)said >= 0 && buffers && attribute) {
        const volatile uint64_t *const all = (const volatile uint64_t *)buffers, *const about = (const volatile uint64_t *)attribute;
        s->count = 0; s->handle = (uint32_t)handle; s->set = (uint32_t)set; s->start = (uint32_t)start;
        for (uint32_t i = 0; i < 7; ++i) s->attribute[i] = about[i];
        for (uint32_t i = 0; i < HOOK_BUFFERS; ++i) { const int there = i < (uint32_t)count; s->data[i] = there ? all[i * 4] : 0; s->meta[i] = there ? all[i * 4 + 1] : 0; }
        s->count = (uint32_t)count;
    }
    ++s->registers;
    return said;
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
    *detail = (int)size; memset(&s, 0, sizeof(s)); s.magic = HOOK_MAGIC;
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
