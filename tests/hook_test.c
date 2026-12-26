/* helper/hook.c on this PC: a made-up game in a process of its own, laid out as on the console (code that cannot be written, pointers on a
 * locked page), gets the hook while its threads work. Whatever stops it on the way must leave the game exactly as it was. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <ps5/kernel.h>
#include "../helper/hook.h"

enum { PAGE = 0x4000 };
static struct shared { volatile uint32_t turn, done, flips, registers, wrong, refuse; volatile uint64_t args[6], work; } *c;
static unsigned char *code, *data; static uint64_t *slots;     /* slots[3]: flip, slots[700]: register */
static uint64_t game_flip(uint64_t a, uint64_t b, uint64_t d, uint64_t e, uint64_t f, uint64_t g) { const uint64_t v[6] = { a, b, d, e, f, g }; for (int i = 0; i < 6; ++i) c->args[i] = v[i]; ++c->flips; return 0x1122334455667788ull; }
static int32_t game_register(int32_t h, int32_t s, int32_t st, const uint64_t *b, int32_t n, const uint64_t *a, int32_t x, void *y) { (void)st; (void)n; if (h != 5 || s != 1 || !b || !a || x != 77 || y != (void *)88) c->wrong = 2; ++c->registers; return c->refuse ? -5 : 3; }
static int64_t memory_size(void) { return 1ll << 33; }
static int32_t memory_free(int64_t from, int64_t to, uint64_t align, int64_t *at, uint64_t *size) { if (from || to != 1ll << 33 || align != 0x10000) c->wrong = 3; *at = 4096; *size = 77 << 20; return 0; }

static int lost, dead_at, dumb;                     /* what the made-up console does wrong */
int kernel_dynlib_handle(pid_t p, const char *l, uint32_t *h) { (void)p; if (!strcmp(l, "libkernel.sprx")) { *h = 1; return 0; } if (!strcmp(l, "libSceAgc.sprx")) { *h = 2; return 0; } if (!strcmp(l, "libSceVideoOut.sprx")) { *h = 3; return 0; } return -1; }
intptr_t kernel_dynlib_dlsym(pid_t p, uint32_t h, const char *n) {
    static const struct { uint32_t h; const char *n; void *f; } t[] = { { 2, "sceAgcDcbSetFlip", game_flip }, { 3, "sceVideoOutRegisterBuffers2", game_register }, { 1, "sceKernelGetDirectMemorySize", memory_size }, { 1, "sceKernelAvailableDirectMemorySize", memory_free } };
    (void)p; if (h == (uint32_t)lost) return 0;
    for (size_t i = 0; i < 4; ++i) if (t[i].h == h && !strcmp(n, t[i].n)) return (intptr_t)t[i].f;
    return 0;
}
static int memory(pid_t p) { char path[64]; snprintf(path, sizeof(path), "/proc/%d/mem", (int)p); return open(path, O_RDWR); }
int kernel_proc_copyout(pid_t p, intptr_t a, void *to, size_t n) { if (dumb) return 0; const int f = memory(p); const ssize_t k = f < 0 ? -1 : pread(f, to, n, a); if (f >= 0) close(f); return k == (ssize_t)n ? 0 : -1; }
static int writes;
int kernel_proc_copyin(pid_t p, const void *from, intptr_t a, size_t n) { if (++writes == dead_at) return -1; const int f = memory(p); const ssize_t k = f < 0 ? -1 : pwrite(f, from, n, a); if (f >= 0) close(f); return k == (ssize_t)n ? 0 : -1; }
int kernel_get_vmem_protection(pid_t p, intptr_t a, size_t n) {
    char path[64], line[512]; int found = -1; snprintf(path, sizeof(path), "/proc/%d/maps", (int)p); FILE *f = fopen(path, "r"); if (!f) return -1;
    while (fgets(line, sizeof(line), f)) { unsigned long lo, hi; char m[8]; if (sscanf(line, "%lx-%lx %7s", &lo, &hi, m) == 3 && (unsigned long)a >= lo && (unsigned long)a + n <= hi) found = (m[0] == 'r') | (m[1] == 'w') << 1 | (m[2] == 'x') << 2; }
    fclose(f); return found;
}

static uint64_t about[8], records[16]; static int first = 2, count = 2;
static void *busy(void *u) { while (!u) { ++c->work; usleep(100); } return u; }
static void game(void) {                            /* does one thing each time the test raises `turn` */
    typedef uint64_t (*flip)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t); typedef int32_t (*set)(int, int, int, void *, int, void *, int, void *); pthread_t t;
    for (int i = 0; i < 3; ++i) pthread_create(&t, NULL, busy, NULL);
    for (uint32_t at = 0;;) {
        while (c->turn == at) usleep(100);
        at = c->turn;
        if (at % 100 == 1) { if (((set)((volatile uint64_t *)slots)[700])(5, 1, first, records, count, about, 77, (void *)88) != (c->refuse ? -5 : 3)) c->wrong = 5; }
        else if (((flip)((volatile uint64_t *)slots)[3])(0xa1, 5, at & 1 ? (uint64_t)-1 : 2, 1, 0x123456789abcull, 9) != 0x1122334455667788ull || c->args[0] != 0xa1 || c->args[1] != 5 || c->args[2] != (at & 1 ? (uint64_t)-1 : 2) || c->args[3] != 1 || c->args[4] != 0x123456789abcull || c->args[5] != 9) c->wrong = 6;
        c->done = at;
    }
}
static int bad; static void check(int ok, const char *what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
static uint32_t turn; static int step(void) { c->turn = ++turn; for (int i = 0; i < 20000 && c->done != turn; ++i) usleep(100); return c->done == turn && !c->wrong; }
static unsigned char before[3][PAGE], after[3][PAGE];
static void picture(pid_t p, unsigned char to[3][PAGE]) { dumb = 0; kernel_proc_copyout(p, (intptr_t)code, to[0], PAGE); kernel_proc_copyout(p, (intptr_t)data, to[1], PAGE); kernel_proc_copyout(p, (intptr_t)slots, to[2], PAGE); }

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0); const int f = MAP_PRIVATE | MAP_ANONYMOUS, rw = PROT_READ | PROT_WRITE;
    c = mmap(NULL, sizeof(*c), rw, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    unsigned char *const all = mmap(NULL, PAGE * 8, rw, f, -1, 0), *const base = (unsigned char *)(((uintptr_t)all + PAGE - 1) & ~(uintptr_t)(PAGE - 1));
    code = base; data = base + 2 * PAGE; slots = (uint64_t *)(void *)(base + 4 * PAGE); memset(code, 0xc3, 0x1000); memset(data, 7, 0x800);
    slots[3] = (uint64_t)game_flip; slots[700] = (uint64_t)game_register; mprotect(code, PAGE, PROT_READ | PROT_EXEC); mprotect(slots, PAGE, PROT_READ);
    records[0] = 0x210000000; records[1] = 0xaaa; records[4] = 0x220000000; about[0] = 0; about[1] = 3840ull << 32; about[2] = 2160; about[4] = 0x80ull << 56; about[6] = 3;
    const pid_t p = fork(); if (p == 0) game();
    /* (across a border of 4 KiB, where a write has to be cut in two) */
    const struct hook_place at = { (uint64_t)&slots[3], (uint64_t)&slots[700], (uint64_t)code + 0x1f00, 0x1000, (uint64_t)data + 0x1ec0, 0x1000 }; int detail, st; struct hook h; usleep(50000); picture(p, before);
    int same = 1; const char *failed = "";
#define KEEPS(want, what) do { const int e = hook_enter(p, &use, &detail); picture(p, after); usleep(20000); const uint64_t w = c->work; usleep(20000); if (e != (want) || memcmp(before, after, sizeof(before)) || c->work == w) { same = 0; failed = what; printf("     %s: step %d %x\n", what, e, (unsigned)detail); } } while (0)
    struct hook_place use = at;
    use.code_room = 16; KEEPS(HOOK_BIG, "too little room for the code"); use = at; use.data_room = 16; KEEPS(HOOK_BIG, "too little room for the data"); use = at;
    lost = 2; KEEPS(HOOK_FUNCTIONS, "not the console's flip"); lost = 3; KEEPS(HOOK_FUNCTIONS, "not the console's registration"); lost = 0;
    use.code = (uint64_t)code + 0xf80; KEEPS(HOOK_CODE, "code in the way"); use.code = at.data; KEEPS(HOOK_CODE, "a place that cannot run"); use = at; use.data = (uint64_t)data + 0x7c0; KEEPS(HOOK_DATA, "data in the way"); use.data = at.code; KEEPS(HOOK_DATA, "a place that cannot be written"); use = at;
    dumb = 1; KEEPS(HOOK_READ, "reads that bring nothing"); check(same, same ? "whatever stops it before the first write, the game is as it was, and runs on" : failed);
    same = 1; int total = 0;                          /* every single write fails once */
    for (dead_at = 1; dead_at < 20; ++dead_at) { writes = 0; const int e = hook_enter(p, &at, &detail); if (e == HOOK_IN) break; ++total; picture(p, after); same &= !memcmp(before[2], after[2], PAGE); const unsigned char none[0x1000] = { 0 }; const int f1 = memory(p); same &= pwrite(f1, none, 0x1000, (off_t)at.code) == 0x1000 && pwrite(f1, none, 0x1000, (off_t)at.data) == 0x1000; close(f1); }
    dead_at = 0; check(same && total == 6, "a write that fails: both pointers are the game's own again");
    check(hook_look(p, at.data, &h) && h.magic == HOOK_MAGIC && !h.flips, "then it goes in");
    picture(p, after); check(!memcmp(before[0], after[0], 0x1f00) && !memcmp(before[1], after[1], 0x1ec0) && kernel_get_vmem_protection(p, (intptr_t)slots, 8) == 1 && kernel_get_vmem_protection(p, (intptr_t)code, 8) == 5, "what was there is untouched, and so are the pages' locks");
    check(step() && c->registers == 1 && hook_look(p, at.data, &h) && h.entered == 1 && h.registers == 1 && h.register_said == 3 && h.buffers[2].data == 0x210000000 && h.buffers[2].meta == 0xaaa && h.buffers[3].data == 0x220000000 && h.buffers[3].width == 3840 && h.buffers[3].height == 2160 && h.buffers[3].dcc == 3 && !h.buffers[1].data && !h.buffers[4].data && h.free == 77 << 20, "the buffers are noted, the game's call goes through whole");
    int fine = 1; for (int i = 0; i < 98; ++i) fine &= step(); check(fine && c->flips == 98 && hook_look(p, at.data, &h) && h.flips == 98 && h.index == (uint32_t)-1, "98 pictures, each passed on exactly as it was");
    fine = step(); c->refuse = 1; fine &= step(); check(fine && hook_look(p, at.data, &h) && h.register_said == (uint32_t)-5 && h.registers == 2 && h.buffers[2].data == 0x210000000, "a refused registration changes nothing");
    const int e = hook_enter(p, &at, &detail); check(e == HOOK_FUNCTIONS && step() && hook_look(p, at.data, &h) && h.flips == 100, "it does not go in twice");
    check(waitpid(p, &st, WNOHANG) == 0, "the game still runs"); kill(p, SIGKILL); usleep(50000); check(!hook_alive(p) && !hook_look(p, at.data, &h) && hook_enter(p, &at, &detail) == HOOK_STOP, "a game that has ended is not touched");
    /* a registration with more buffers than we note, in a game of its own */
    waitpid(p, &st, 0); memset(c, 0, sizeof(*c)); turn = 0; first = 11; count = 4; const pid_t q = fork(); if (q == 0) game(); usleep(50000);
    check(hook_enter(q, &at, &detail) == HOOK_IN && step() && hook_look(q, at.data, &h) && h.buffers[11].data == 0x210000000 && !h.buffers[0].data && step(), "more buffers than there is room to note: the rest are left out"); kill(q, SIGKILL);
    return bad != 0;
}
