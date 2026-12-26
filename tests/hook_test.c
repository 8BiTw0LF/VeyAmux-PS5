/* helper/hook.c on this PC: a made-up game in a process of its own gets the hook while it runs, with its pointers on a locked page as
 * on the console. Then every command that would go to the GPU is read back and carried out on made-up screen buffers. */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/ptrace.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <unistd.h>
#include <machine/reg.h>
#include <ps5/kernel.h>
#include "../helper/hook.h"
#include "../helper/pt/pt.h"
#include "pt_linux.h"

enum { ROOM = 4096, SIZE = 30 * 17 * 0x10000 };
struct commands { uint32_t *bottom, *top, *up, *down; };
static struct shared { volatile uint32_t turn, done, flips, wrong, registers, odd, refuse, words_used; volatile uint64_t args[6]; uint32_t words[ROOM]; uint64_t fence[32]; } *c;
static unsigned char *screen[2]; static uint64_t *slots;       /* slots[0]: flip, slots[1]: register */
static struct commands list;
static uint64_t game_flip(uint64_t a, uint64_t b, uint64_t d, uint64_t e, uint64_t f, uint64_t g) { if (a != (uint64_t)&list) c->wrong = 1; c->args[1] = b; c->args[2] = d; c->args[3] = e; c->args[4] = f; c->args[5] = g; ++c->flips; return 0x1122334455667788ull; }
static int32_t game_register(int32_t h, int32_t s, int32_t st, const uint64_t *b, int32_t n, const uint64_t *a, int32_t x, void *y) { if (h != 5 || s != 1 || st != 2 || n != 2 || !b || !a || x != 77 || y != (void *)88) c->wrong = 2; ++c->registers; return 3; }
static uint32_t *nop(struct commands *l, uint32_t n) { if (c->refuse) return NULL; if (c->odd) ++n; uint32_t *const at = l->up; l->up += n; for (uint32_t i = 0; i < n; ++i) at[i] = 0xffff1000u; return at; }
static int64_t memory_size(void) { return 1ll << 33; }
static int32_t alloc(int64_t from, int64_t to, uint64_t n, uint64_t align, int32_t type, int64_t *out) { if (from || to != 1ll << 33 || n != 0x10000 || align != 0x10000 || type != 12) c->wrong = 3; *out = 0x4440000; return 0; }
static int32_t map(void **at, uint64_t n, int32_t prot, int32_t flags, int64_t phys, uint64_t align) { if (*at || n != 0x10000 || prot != 0x33 || flags || phys != 0x4440000 || align != 0x10000) c->wrong = 4; *at = c->fence; return 0; }
int kernel_dynlib_handle(pid_t p, const char *l, uint32_t *h) { (void)p; if (!strcmp(l, "libkernel.sprx")) { *h = 1; return 0; } if (!strcmp(l, "libSceAgc.sprx")) { *h = 2; return 0; } if (!strcmp(l, "libSceVideoOut.sprx")) { *h = 3; return 0; } return -1; }
static int lost;
intptr_t kernel_dynlib_dlsym(pid_t p, uint32_t h, const char *n) {
    static const struct { const char *n; void *f; } t[] = { { "sceAgcCbNop", nop }, { "sceAgcDcbSetFlip", game_flip }, { "sceVideoOutRegisterBuffers2", game_register }, { "sceKernelGetDirectMemorySize", memory_size }, { "sceKernelAllocateDirectMemory", alloc }, { "sceKernelMapDirectMemory", map } };
    (void)p; if (lost == 1 && !strcmp(n, "sceAgcCbNop")) return 0; if (lost == 2 && h == 3) return 4096;
    for (size_t i = 0; i < 6; ++i) if (!strcmp(n, t[i].n)) return (intptr_t)t[i].f;
    return 0;
}
int kernel_get_vmem_protection(pid_t p, intptr_t a, size_t n) { (void)p; (void)a; (void)n; return PROT_READ; }

static uint64_t about[8]; static uint64_t records[8];
static void game(void) {                            /* does one thing each time the test raises `turn` */
    typedef uint64_t (*flip)(void *, int, int, int, uint64_t, int); typedef int32_t (*set)(int, int, int, void *, int, void *, int, void *);
    for (uint32_t at = 0;;) {
        while (c->turn == at) usleep(200);
        at = c->turn;
        if (at == 1) { if (((set)((volatile uint64_t *)slots)[1])(5, 1, 2, records, 2, about, 77, (void *)88) != 3) c->wrong = 5; }
        else { list.bottom = list.up = c->words; list.top = list.down = c->words + ROOM; if (((flip)((volatile uint64_t *)slots)[0])(&list, 5, 2 + (int)(at & 1), 1, 0x123456789abcull, 9) != 0x1122334455667788ull) c->wrong = 6; c->words_used = (uint32_t)(list.up - c->words); }
        c->done = at;
    }
}
static int bad; static void check(int ok, const char *what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
static uint32_t turn; static int step(void) { c->turn = ++turn; for (int i = 0; i < 5000 && c->done != turn; ++i) usleep(200); return c->done == turn; }
/* the GPU: understands exactly the commands we send. 0: something else, or a wait that would never end */
static int gpu(int *fills, uint32_t *marker) {
    const uint32_t *w = c->words, *const end = c->words + c->words_used; *fills = 0; int waited = 0; unsigned char *const lo[2] = { screen[0], screen[1] };
    while (w < end) {
        if (*w == 0xffff1000u) { ++w; continue; }
        if (*w >> 30 != 3) return 0;
        const uint32_t n = (*w >> 16 & 0x3fff) + 1, op = *w >> 8 & 0xff; const uint32_t *const d = w + 1; if (w + 1 + n > end) return 0;
        if (op == 0x49) { *(volatile uint32_t *)((uint64_t)d[3] << 32 | d[2]) = d[4]; if (*fills) *marker = d[4]; }
        else if (op == 0x93) { if (*(volatile uint64_t *)((uint64_t)d[2] << 32 | d[1]) < d[3]) return 0; waited = 1; }
        else if (op == 0x50) {
            unsigned char *const to = (unsigned char *)((uint64_t)d[4] << 32 | d[3]); const uint32_t bytes = d[5]; if (!waited) return 0;
            if (!(to >= lo[0] && to + bytes <= lo[0] + SIZE) && !(to >= lo[1] && to + bytes <= lo[1] + SIZE)) return 0;
            for (uint32_t i = 0; i < bytes; i += 4) memcpy(to + i, &d[1], 4);
            ++*fills;
        } else return 0;
        w += 1 + n;
    }
    return 1;
}
static uint32_t tile(int s, int x, int y) { uint32_t v; memcpy(&v, screen[s] + (y * 30 + x) * 0x10000 + 0x1234 * 4, 4); return v; }

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0); const int f = MAP_SHARED | MAP_ANONYMOUS, rw = PROT_READ | PROT_WRITE;
    c = mmap(NULL, sizeof(*c), rw, f, -1, 0);
    for (int i = 0; i < 2; ++i) { unsigned char *const m = mmap(NULL, SIZE + 0x10000, rw, f, -1, 0); screen[i] = (unsigned char *)(((uintptr_t)m + 0xffff) & ~(uintptr_t)0xffff); }
    slots = mmap(NULL, 0x4000 * 2, rw, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); slots = (uint64_t *)(((uintptr_t)slots + 0x3fff) & ~(uintptr_t)0x3fff); slots[0] = (uint64_t)game_flip; slots[1] = (uint64_t)game_register; mprotect(slots, 0x4000, PROT_READ);
    records[0] = (uint64_t)screen[0]; records[1] = 0xaaa; records[4] = (uint64_t)screen[1]; about[1] = 3840ull << 32; about[2] = 2160; about[4] = 0x80ull << 56;
    const pid_t p = fork(); if (p == 0) game();
    const struct hook_place at = { (uint64_t)&slots[0], (uint64_t)&slots[1] }; uint64_t page = 0, now[2]; int detail = 0, n; uint32_t marker = 0; struct hook h;
    lost = 1; check(hook_enter(p, &at, &page, &detail) == 4 && detail == 1 && kernel_proc_copyout(p, (intptr_t)slots, now, 16) == 0 && now[0] == (uint64_t)game_flip && now[1] == (uint64_t)game_register, "a function is missing: the game's pointers are as they were");
    lost = 2; check(hook_enter(p, &at, &page, &detail) == 4 && detail == 32 && kernel_proc_copyout(p, (intptr_t)slots, now, 16) == 0 && now[0] == (uint64_t)game_flip, "a pointer that leads somewhere else is left alone"); lost = 0;
    int e = hook_enter(p, &at, &page, &detail); check(e == 0 && page, "it goes into the running game"); if (e) { printf("step %d %d\n", e, detail); kill(p, SIGKILL); return 1; }
    check(step() && c->registers == 1 && !c->wrong && hook_look(p, page, &h) && h.buffers[3].data == (uint64_t)screen[1] && h.buffers[2].width == 3840 && h.buffers[2].meta == 0xaaa && !h.buffers[1].data && h.memory, "the game's buffers are noted, its call goes through whole");
    check(step() && c->flips == 1 && !c->words_used && !c->wrong && c->args[4] == 0x123456789abcull && c->args[5] == 9, "window off: the flip goes through untouched, nothing is added");
    check(hook_show(p, page, 1) == 0 && step() && c->words_used == 17 + 8 * 7 + 8 && !c->wrong && gpu(&n, &marker) && n == 8 && marker == 1, "window on: the GPU gets a wait, 8 fills and an end, and nothing else");
    check(tile(1, 7, 4) == 0xfff55c8b && tile(1, 21, 4) == 0xfff55c8b && tile(1, 7, 5) == 0xff201818 && tile(1, 21, 11) == 0xff201818 && !tile(1, 6, 5) && !tile(1, 22, 5) && !tile(1, 10, 3) && !tile(1, 10, 12) && !tile(0, 10, 5), "a window in the middle of the right buffer, nothing outside it");
    c->odd = 1; check(step() && gpu(&n, &marker) && n == 8 && marker == 2 && tile(0, 10, 5) && step() && hook_look(p, page, &h) && h.done == 2, "the other buffer, with one word too much room; what is done is seen"); c->odd = 0;
    c->refuse = 1; check(step() && !c->words_used && hook_look(p, page, &h) && h.no_room == 1 && !c->wrong, "no room for commands: the game's flip alone"); c->refuse = 0;
    int fine = 1; for (int i = 0; i < 200; ++i) fine &= step() && gpu(&n, &marker) && n == 8; check(fine && !c->wrong, "200 frames in a row");
    check(hook_show(p, page, 0) == 0 && step() && !c->words_used, "window off again");
    kernel_proc_copyin(p, &(uint64_t){ 0xc0ull << 56 }, (intptr_t)(page + __builtin_offsetof(struct hook, buffers[2].format)), 8); kernel_proc_copyin(p, &(uint64_t){ 0xc0ull << 56 }, (intptr_t)(page + __builtin_offsetof(struct hook, buffers[3].format)), 8);
    check(hook_show(p, page, 1) == 0 && step() && !c->words_used && hook_look(p, page, &h) && h.unfit == 1, "a kind of picture we do not know is left alone");
    int st; check(waitpid(p, &st, WNOHANG) == 0, "the game still runs"); kill(p, SIGKILL); return bad != 0;
}
