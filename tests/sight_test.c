/* helper/hook.c's look at a PS4 game, on this PC: a made-up game in a process of its own shows pictures in each of the three ways PS4 games do. Every call
 * must go through exactly as it was, whatever is noted; and whatever stops the way in must leave the game as it was. SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <ps5/kernel.h>
#include "../helper/hook.h"
enum { PAGE = 0x4000 };
static struct { volatile uint32_t turn, done, wrong, calls[4]; } *c;
static unsigned char *code, *data; static uint64_t *slots; static uint32_t *words; static int lost, dead_at, writes;
static uint64_t submit(uint64_t n, uint64_t d, uint64_t z, uint64_t k, uint64_t kz, uint64_t h, uint64_t i, uint64_t m, uint64_t a) { if (n != 2 || !d || !z || k != 7 || kz != 8 || h != 5 || i != c->turn % 3 || m != 1 || a != 0x1122334455667788ull) c->wrong = 1; ++c->calls[0]; return 0x99; }
static uint64_t workload(uint64_t w, uint64_t n, uint64_t d, uint64_t z, uint64_t k, uint64_t kz, uint64_t h, uint64_t i, uint64_t m, uint64_t a) { if (w != 77) c->wrong = 2; ++c->calls[1]; --c->calls[0]; return submit(n, d, z, k, kz, h, i, m, a); }
static uint64_t video(uint64_t h, uint64_t i, uint64_t m, uint64_t a) { if (h != 5 || i != c->turn % 3 || m != 1 || a != 0x1122334455667788ull) c->wrong = 3; ++c->calls[2]; return 0x99; }
static int32_t buffers(int32_t h, int32_t s, void *const *b, int32_t n, const uint32_t *a) { if (h != 5 || s || b[1] != (void *)0x220000000ull || n != 3 || a[3] != 1920) c->wrong = 4; ++c->calls[3]; return 3; }
int kernel_dynlib_handle(pid_t p, const char *l, uint32_t *h) { (void)p; if (!strcmp(l, "libSceGnmDriver.sprx")) { *h = 2; return 0; } if (!strcmp(l, "libSceVideoOut.sprx")) { *h = 3; return 0; } return -1; }
intptr_t kernel_dynlib_dlsym(pid_t p, uint32_t h, const char *n) { (void)p; if (h == (uint32_t)lost) return 0; return !strcmp(n, "sceGnmSubmitAndFlipCommandBuffers") ? (intptr_t)submit : !strcmp(n, "sceGnmSubmitAndFlipCommandBuffersForWorkload") ? (intptr_t)workload : !strcmp(n, "sceVideoOutSubmitFlip") ? (intptr_t)video : !strcmp(n, "sceVideoOutRegisterBuffers") ? (intptr_t)buffers : 0; }
static int memory(pid_t p) { char path[64]; snprintf(path, sizeof(path), "/proc/%d/mem", (int)p); return open(path, O_RDWR); }
int kernel_proc_copyout(pid_t p, intptr_t a, void *to, size_t n) { const int f = memory(p); const ssize_t k = f < 0 ? -1 : pread(f, to, n, a); if (f >= 0) close(f); return k == (ssize_t)n ? 0 : -1; }
int kernel_proc_copyin(pid_t p, const void *from, intptr_t a, size_t n) { if (++writes == dead_at) return -1; const int f = memory(p); const ssize_t k = f < 0 ? -1 : pwrite(f, from, n, a); if (f >= 0) close(f); return k == (ssize_t)n ? 0 : -1; }
int raw_get(pid_t p, uint64_t a, void *to, size_t n) { (void)p; (void)a; (void)to; (void)n; return -1; }
int raw_put(pid_t p, uint64_t a, const void *from, size_t n) { (void)p; (void)a; (void)from; (void)n; return -1; }
int kernel_get_vmem_protection(pid_t p, intptr_t a, size_t n) { (void)p; (void)n; return a >= (intptr_t)code && a < (intptr_t)code + PAGE ? 5 : 3; }
static void game(void) {
    typedef uint64_t (*s_fn)(uint64_t, const uint64_t *, const uint32_t *, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t); typedef uint64_t (*w_fn)(uint64_t, uint64_t, const uint64_t *, const uint32_t *, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t); typedef uint64_t (*v_fn)(uint64_t, uint64_t, uint64_t, uint64_t); typedef int32_t (*b_fn)(int, int, void *const *, int, const uint32_t *);
    volatile uint64_t *const at = slots; void *const three[3] = { (void *)0x210000000ull, (void *)0x220000000ull, (void *)0x230000000ull }; const uint32_t about[10] = { 0x80000000, 1, 0, 1920, 1080, 1920 };
    const uint64_t lists[2] = { (uint64_t)words, (uint64_t)words }; const uint32_t sizes[2] = { 64, 4096 }; uint64_t said = 0x99;
    for (uint32_t t = 0;;) {
        while (c->turn == t) usleep(50);
        t = c->turn; if (t == 1) { if (((b_fn)at[3])(5, 0, three, 3, about) != 3) c->wrong = 5; }
        else said = t % 3 == 0 ? ((s_fn)at[0])(2, lists, sizes, 7, 8, 5, t % 3, 1, 0x1122334455667788ull) : t % 3 == 1 ? ((w_fn)at[1])(77, 2, lists, sizes, 7, 8, 5, t % 3, 1, 0x1122334455667788ull) : ((v_fn)at[2])(5, t % 3, 1, 0x1122334455667788ull);
        if (said != 0x99) c->wrong = 6;
        c->done = t;
    }
}
static int bad; static void check(int ok, const char *what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
static int step(void) { const uint32_t t = ++c->turn; for (int i = 0; i < 40000 && c->done != t; ++i) usleep(50); return c->done == t && !c->wrong; }
int main(void) {
    const int f = MAP_PRIVATE | MAP_ANONYMOUS, rw = PROT_READ | PROT_WRITE; c = mmap(NULL, 4096, rw, MAP_SHARED | MAP_ANONYMOUS, -1, 0); setvbuf(stdout, NULL, _IOLBF, 0);
    code = mmap(NULL, PAGE, rw, f, -1, 0); data = mmap(NULL, PAGE, rw, f, -1, 0); slots = mmap(NULL, PAGE, rw, f, -1, 0); words = mmap(NULL, PAGE, rw, f, -1, 0); for (uint32_t i = 0; i < 1024; ++i) words[i] = 1024 - i;
    slots[0] = (uint64_t)submit; slots[1] = (uint64_t)workload; slots[2] = (uint64_t)video; slots[3] = (uint64_t)buffers; mprotect(code, PAGE, PROT_READ | PROT_EXEC);
    const pid_t p = fork(); if (!p) game();
    const struct sight_place at = { { (uint64_t)&slots[0], (uint64_t)&slots[1], (uint64_t)&slots[2], (uint64_t)&slots[3] }, (uint64_t)code + 0x40, 0x3000, (uint64_t)data + 0x40, 0x1000 }; uint64_t where = 0, now[4]; int detail, fine; struct sight s;
    lost = 2; fine = sight_enter(p, &at, &where, &detail) == HOOK_FUNCTIONS && detail == 3; lost = 0;
    int total = 0; for (dead_at = 1; dead_at < 20; ++dead_at) { writes = 0; if (sight_enter(p, &at, &where, &detail) == HOOK_IN) break; ++total; fine &= kernel_proc_copyout(p, (intptr_t)slots, now, 32) == 0 && !memcmp(now, slots, 32); const unsigned char none[0x1000] = { 0 }; const int m = memory(p); fine &= pwrite(m, none, 0x1000, (off_t)at.code) > 0 && pwrite(m, none, 0x1000, (off_t)at.data) > 0; close(m); }
    dead_at = 0; check(fine && total >= 6, "a PS4 game: whatever stops the way in, all its pointers are its own again");
    fine = step(); for (int i = 0; i < 300; ++i) fine &= step();
    check(fine && c->calls[0] == 100 && c->calls[1] == 100 && c->calls[2] == 100, "301 calls of four kinds go through exactly as they were"); if (!fine) printf("     %u\n", c->wrong);
    check(sight_look(p, where, &s) && s.calls[0] == 100 && s.calls[1] == 100 && s.calls[2] == 100 && s.calls[3] == 1 && s.count == 3 && s.data[2] == 0x230000000 && s.about[3] == 1920 && s.lists == 2 && s.bytes == 4096 && s.tail[0] == 64 && s.tail[7] == 57 && s.tail[8] == 8 && s.tail[15] == 1, "what it does is noted: the buffers, the lists, how the last one ends");
    check(sight_enter(p, &at, &where, &detail) == HOOK_FUNCTIONS && step(), "it does not go in twice"); kill(p, SIGKILL); waitpid(p, NULL, 0); return bad != 0;
}
