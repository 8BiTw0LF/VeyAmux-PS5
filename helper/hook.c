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
    s->index = (uint32_t)c; s->mode = (uint32_t)d; s->handle = (uint32_t)b; ++s->flips;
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
        for (uint32_t i = 0; i < 8; ++i) s->attribute[i] = about[i];
        for (uint32_t i = 0; i < (uint32_t)count && i < HOOK_BUFFERS && (uint32_t)start < HOOK_BUFFERS - i; ++i) {
            volatile struct hook_buffer *const g = &s->buffers[(uint32_t)start + i];
            g->data = 0; g->meta = all[i * 4 + 1]; g->format = about[4]; g->handle = (uint32_t)handle; g->width = (uint32_t)(about[1] >> 32); g->height = (uint32_t)about[2];
            g->tiling = (uint32_t)(about[0] >> 32); g->dcc = (uint32_t)about[6]; g->set = (uint32_t)set; g->data = all[i * 4];
        }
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
    if (!hook_alive(game) || kill(game, SIGSTOP) != 0) return -1;
    for (int i = 0; i < 250; ++i) { usleep(2000); if (stands(game)) { usleep(10000); return hook_alive(game) ? 0 : -1; } }   /* (then a moment for its other threads) */
    kill(game, SIGCONT); return -1;
}
static int get(pid_t game, uint64_t at, void *to, size_t size) {    /* a read that brought nothing also says yes: the last byte tells */
    unsigned char *const b = to; const size_t last = size - 1;
    b[last] = 0xa5; if (kernel_proc_copyout(game, (intptr_t)at, to, size) != 0) return -1;
    if (b[last] != 0xa5) return 0;
    b[last] = 0x5a; return kernel_proc_copyout(game, (intptr_t)at, to, size) == 0 && b[last] != 0x5a ? 0 : -1;
}
static int put(pid_t game, uint64_t at, const void *from, size_t size) {   /* within a page at a time, and read back */
    const unsigned char *b = from; unsigned char back[0x1000];
    while (size) {
        size_t n = 0x1000 - (size_t)(at & 0xfff); if (n > size) n = size;
        if (kernel_proc_copyin(game, b, (intptr_t)at, n) != 0 || get(game, at, back, n) != 0 || memcmp(back, b, n) != 0) return -1;
        at += n; b += n; size -= n;
    }
    return 0;
}
static int empty(pid_t game, uint64_t at, size_t size) {
    unsigned char b[0x1000];
    while (size) { size_t n = 0x1000 - (size_t)(at & 0xfff); if (n > size) n = size; if (get(game, at, b, n) != 0) return 0; for (size_t i = 0; i < n; ++i) if (b[i]) return 0; at += n; size -= n; }
    return 1;
}
static uint64_t function(pid_t game, const char *const *libraries, const char *name) {
    for (; *libraries; ++libraries) { uint32_t h = 0; if (kernel_dynlib_handle(game, *libraries, &h) != 0) continue; const intptr_t a = kernel_dynlib_dlsym(game, h, name); if (a > 0) return (uint64_t)a; }
    return 0;
}

int hook_enter(pid_t game, const struct hook_place *at, int *detail) {
    static const char *const kernel[] = { "libkernel.sprx", "libkernel_sys.sprx", "libkernel_web.sprx", NULL }, *const agc[] = { "libSceAgc.sprx", NULL }, *const video[] = { "libSceVideoOut.sprx", NULL };
    unsigned char code[0x1000]; const size_t size = (size_t)(__stop_vey_hook - __start_vey_hook); struct hook s; int marks = 0, step;
    *detail = (int)size; memset(&s, 0, sizeof(s)); s.magic = HOOK_MAGIC;
    if (size > sizeof(code) || size > at->code_room || sizeof(s) > at->data_room) return HOOK_BIG;
    memcpy(code, __start_vey_hook, size);
    for (size_t i = 0; i + 8 <= size; ++i) { uint64_t v; memcpy(&v, code + i, 8); if (v == PLACEHOLDER) { memcpy(code + i, &at->data, 8); ++marks; } }
    if (marks != 2) return HOOK_BIG;
    const uint64_t moved = at->code - (uint64_t)(uintptr_t)__start_vey_hook, flip = moved + (uint64_t)(uintptr_t)hook_flip, set = moved + (uint64_t)(uintptr_t)hook_register;
    *detail = 0; if (stop(game) != 0) return HOOK_STOP;
    do {
        step = HOOK_READ; if (get(game, at->flip, &s.fn_flip, 8) != 0 || get(game, at->set, &s.fn_register, 8) != 0) break;
        /* only the console's own functions: anything else is not linked yet, or another tool's hook */
        step = HOOK_FUNCTIONS; *detail = (function(game, agc, "sceAgcDcbSetFlip") != s.fn_flip || !s.fn_flip ? 1 : 0) | (function(game, video, "sceVideoOutRegisterBuffers2") != s.fn_register || !s.fn_register ? 2 : 0); if (*detail) break;
        s.fn_size = function(game, kernel, "sceKernelGetDirectMemorySize"); s.fn_free = function(game, kernel, "sceKernelAvailableDirectMemorySize");     /* (only to know; it goes without) */
        step = HOOK_CODE; *detail = kernel_get_vmem_protection(game, (intptr_t)at->code, size); if (*detail < 0 || !(*detail & PROT_EXEC) || !empty(game, at->code, size)) break;
        step = HOOK_DATA; *detail = kernel_get_vmem_protection(game, (intptr_t)at->data, sizeof(s)); if (*detail < 0 || !(*detail & PROT_WRITE) || !empty(game, at->data, sizeof(s))) break;
        step = HOOK_WRITE; *detail = 0; if (put(game, at->data, &s, sizeof(s)) != 0 || put(game, at->code, code, size) != 0) break;
        step = HOOK_SET; if (put(game, at->set, &set, 8) != 0) { *detail = put(game, at->set, &s.fn_register, 8); break; }
        step = HOOK_FLIP; if (put(game, at->flip, &flip, 8) != 0) { *detail = put(game, at->flip, &s.fn_flip, 8) | put(game, at->set, &s.fn_register, 8); break; }
        step = HOOK_IN;
    } while (0);
    kill(game, SIGCONT);
    return step;
}
int hook_look(pid_t game, uint64_t data, struct hook *out) { return hook_alive(game) && get(game, data, out, sizeof(*out)) == 0 && out->magic == HOOK_MAGIC; }
