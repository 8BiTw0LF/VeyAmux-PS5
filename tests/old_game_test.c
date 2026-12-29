/* A PS4 game on this PC, the whole way: a made-up one in a process of its own shows pictures in each of the ways PS4 games do, helper/hook.c goes in,
 * helper/director.c brings an old screen into it, and a model of that console says what would be seen. Then what can go wrong. SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <ps5/kernel.h>
#include "../helper/director.h"
#include "../helper/hook.h"
#include "../helper/fgng/gpu/ng_gpu.h"
#include "gcn.h"
enum { PAGE = 0x4000, W = 1920, H = 1080, BYTES = 0x900000 };
struct how { int look, neo, says, way, end, ten, rows, few, elsewhere, slow, flat, odd, constants, anew, empty, format; };     /* way: 0 submit, 1 workload, 2 video; end: how the last list ends */
static struct shared { volatile uint32_t turn, done, wrong, drawn, smalls, small_turn, seen, more, registers; char what[96]; struct how how; } *c;
static unsigned char *code, *data; static uint64_t *slots; static uint32_t *words[3], *screen[3]; static struct old_gpu chip; static int torn;
static void wrong(const char *what) { if (!c->wrong) { c->wrong = 1; snprintf(c->what, sizeof(c->what), "%s", what); } }
static uint32_t shade(uint32_t x, uint32_t y, uint32_t t) { const uint32_t r = 200 + x * 600 / W, g = 900 - y * 700 / H, b = 300 + (x + y) / 12 + t % 8; return c->how.flat ? 0xff202020u : c->how.ten ? 0xc0000000u | b << 20 | g << 10 | r : 0xff000000u | b >> 2 << 16 | g >> 2 << 8 | r >> 2; }
static struct gcn_image picture(uint32_t i) { const struct frames_old as = { W, H, W, !c->how.rows, c->how.neo, c->how.ten }; const struct gcn_image im = { (uint64_t)screen[i], W, H, (uint32_t)c->how.ten, as }; return im; }
static void work(struct old_gpu *g, uint64_t at, const uint32_t *t, uint32_t across, uint32_t down) {       /* the small picture for real; of the look only that it is the right one, and where it goes (old_test.c runs them) */
    for (int i = 0; i < FRAMES_LOOKS; ++i) {
        const struct ngs_header *const s = (const void *)frames_old_look[i]; if (memcmp((const void *)at, frames_old_look[i] + s->header_bytes, s->code_bytes)) continue;
        const struct gcn_image from = gcn_image(&g->chip, t + 4), to = gcn_image(&g->chip, t + 16), *const small = i ? &from : &to, *const whole = i ? &to : &from; if (g->chip.wrong) { g->wrong = g->chip.wrong; return; }
        if (whole->at != (uint64_t)screen[c->turn % 3] || whole->width != W || whole->height != H || (int)whole->ten != c->how.ten || whole->as.tiled != !c->how.rows || (whole->as.tiled && whole->as.neo != c->how.neo) || small->height != 480 || small->as.tiled || across != (to.width + 7) / 8 || down != (to.height + 7) / 8) { g->wrong = "not this picture"; return; }
        if (!i) { for (uint32_t y = 0; y < 480 && c->smalls < 170; ++y) for (uint32_t x = 0; x < small->width; ++x) *gcn_pixel(small, x, y) = c->how.odd ? 0xff000000u : *gcn_pixel(whole, x * W / small->width, y * H / 480 + 1); ++c->smalls; c->small_turn = c->turn; }
        else { if (i != c->how.look || c->small_turn != c->turn) g->wrong = "another look, or no small picture before it"; ++c->drawn; }
        return;
    }
    g->wrong = "an unknown shader";
}
static uint32_t ends(const uint32_t *w, uint32_t n) { const uint32_t back = c->how.end == 1 ? 64 + 5 : 64; return n >= back && w[n - back] == 0xc03e1000u && w[n - back + 1] == (c->how.end == 1 ? 0x68750778u : 0x68750777u); }
static uint64_t submit(uint32_t n, void *const *at, const uint32_t *size, void *const *constants, const uint32_t *constant_size, uint32_t h, uint32_t i, uint32_t m, int64_t a) {
    if (h != 5 || i != c->turn % 3 + 1 || m != 1 || a != 0x1122334455667788ll || !constants != !c->how.constants || !constant_size != !c->how.constants) wrong("a flip that is not as the game's");
    const uint32_t mine = c->how.empty ? 1 : 2; if (n != mine && n != mine + 1) wrong("a strange number of lists"); if (constants) for (uint32_t k = 0; k < n; ++k) if (constants[k] != (k < mine ? (void *)(uintptr_t)(k + 1) : NULL) || constant_size[k] != (k < mine ? k + 4 : 0)) wrong("the game's constants are mixed up");
    if (c->how.end != 2 && !ends(at[n - 1], size[n - 1] / 4)) wrong("the console's place is not at the end"); int before = 0; for (uint32_t k = 0; k < n; ++k) before += ends(at[k], size[k] / 4) != 0; if (c->how.end != 2 && before != 1) wrong("the console's place is there twice");
    chip.work = work; const int ours = n > mine || (c->how.empty && size[0] != 256); if (ours) ++c->more;
    if (!c->how.slow || !ours) { chip.flushed = chip.waited = chip.fresh = chip.settled = 0; if (ours) { old_run(&chip, at[n - 1], size[n - 1] / 4); if (chip.wrong) wrong(chip.wrong); if (!chip.wrong && !chip.fresh) wrong("shown before it is in memory"); } }
    if (!c->how.empty) for (uint32_t k = 0; k < size[1] / 4 - (ours ? 0 : 64); ++k) if (((const uint32_t *)at[1])[k] != words[1][k]) wrong("the game's own commands are changed"); ++c->seen; return 0x99;
}
static uint64_t workload(uint32_t w, uint32_t n, void *const *at, const uint32_t *size, void *const *k, const uint32_t *ks, uint32_t h, uint32_t i, uint32_t m, int64_t a) { if (w != 77) wrong("another piece of work"); return submit(n, at, size, k, ks, h, i, m, a); }
static uint64_t video(int32_t h, int32_t i, uint32_t m, int64_t a) { if (h != 5 || i != (int32_t)(c->turn % 3 + 1) || m != 1 || a != 0x1122334455667788ll) wrong("a flip that is not as the game's"); ++c->seen; return 0x99; }
static int32_t buffers(int32_t h, int32_t s, void *const *b, int32_t n, const uint32_t *a) { if (h != 5 || s != 1 || b[2] != screen[2] || n != 3 || a[3] != W) wrong("a registration that is not as the game's"); ++c->registers; return 3; }
static int64_t memory_size(void) { return 1ll << 33; }
static int32_t memory_free(int64_t from, int64_t to, uint64_t align, int64_t *at, uint64_t *size) { (void)from; (void)to; (void)align; *at = 0; *size = c->how.few ? 9 << 20 : 16 << 20; return 0; }
static int32_t memory_take(int64_t from, int64_t to, uint64_t size, uint64_t align, int32_t type, int64_t *at) { if (from || to != 1ll << 33 || size != FRAMES_CRT_BYTES || align != 0x20000 || type) wrong("strange memory"); *at = 0x4000000; return 0; }
static int32_t memory_map(void **at, uint64_t size, int32_t lock, int32_t flags, int64_t from, uint64_t align) { if (*at != (void *)0x280000000ull || lock != 0x33 || flags || from != 0x4000000 || align != 0x20000) wrong("strange place"); void *const p = mmap((void *)(c->how.elsewhere ? 0x340000000ull : 0x2a0000000ull), size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0); if (p == MAP_FAILED) return -6; *at = p; return 0; }
static int neo_mode(void) { return c->how.says == 2 ? !c->how.neo : c->how.neo; }

int kernel_dynlib_handle(pid_t p, const char *l, uint32_t *h) { (void)p; static const char *const n[] = { "libkernel.sprx", "libSceGnmDriver.sprx", "libSceVideoOut.sprx" }; for (uint32_t i = 0; i < 3; ++i) if (!strcmp(l, n[i])) { *h = i + 1; return 0; } return -1; }
intptr_t kernel_dynlib_dlsym(pid_t p, uint32_t h, const char *n) {
    static const struct { uint32_t h; const char *n; void *f; } t[] = { { 2, "sceGnmSubmitAndFlipCommandBuffers", submit }, { 2, "sceGnmSubmitAndFlipCommandBuffersForWorkload", workload }, { 3, "sceVideoOutSubmitFlip", video }, { 3, "sceVideoOutRegisterBuffers", buffers }, { 1, "sceKernelGetDirectMemorySize", memory_size },
        { 1, "sceKernelAvailableDirectMemorySize", memory_free }, { 1, "sceKernelAllocateDirectMemory", memory_take }, { 1, "sceKernelMapDirectMemory", memory_map }, { 1, "sceKernelIsNeoMode", neo_mode } };
    (void)p; for (size_t i = 0; i < sizeof(t) / sizeof(t[0]); ++i) if (t[i].h == h && !strcmp(n, t[i].n)) return c->how.says == 1 && t[i].f == (void *)neo_mode ? 0 : (intptr_t)t[i].f;
    return 0;
}
static int memory(pid_t p) { char path[64]; snprintf(path, sizeof(path), "/proc/%d/mem", (int)p); return open(path, O_RDWR); }
static int dead_at, writes;
int mdbg_copyout(pid_t, intptr_t, void *, size_t); int mdbg_copyout(pid_t p, intptr_t a, void *to, size_t n) { return kernel_proc_copyout(p, a, to, n); }
int kernel_mprotect(pid_t p, intptr_t a, size_t n, int may) { (void)p; (void)a; (void)n; (void)may; return -1; }
int kernel_proc_copyout(pid_t p, intptr_t a, void *to, size_t n) { const int f = memory(p); const ssize_t k = f < 0 ? -1 : pread(f, to, n, a); if (f >= 0) close(f); return k == (ssize_t)n ? 0 : -1; }
int kernel_proc_copyin(pid_t p, const void *from, intptr_t a, size_t n) { if (++writes == dead_at) return -1; if ((uint64_t)a >> 32 == 2 || (uint64_t)a >> 32 == 3) torn = 1; const int f = memory(p); const ssize_t k = f < 0 ? -1 : pwrite(f, from, n, a); if (f >= 0) close(f); return k == (ssize_t)n ? 0 : -1; }
int raw_get(pid_t p, uint64_t a, void *to, size_t n) { (void)p; (void)a; (void)to; (void)n; torn = 1; return -1; }
int raw_put(pid_t p, uint64_t a, const void *from, size_t n) { (void)p; (void)a; (void)from; (void)n; torn = 1; return -1; }
int kernel_get_vmem_protection(pid_t p, intptr_t a, size_t n) { (void)p; (void)n; return a >= (intptr_t)code && a < (intptr_t)code + PAGE ? 5 : 3; }

static void game(void) {
    typedef uint64_t (*s_fn)(uint64_t, void *const *, const uint32_t *, void *const *, const uint32_t *, uint64_t, uint64_t, uint64_t, uint64_t); typedef uint64_t (*w_fn)(uint64_t, uint64_t, void *const *, const uint32_t *, void *const *, const uint32_t *, uint64_t, uint64_t, uint64_t, uint64_t); typedef uint64_t (*v_fn)(uint64_t, uint64_t, uint64_t, uint64_t); typedef int32_t (*b_fn)(int, int, void *const *, int, const uint32_t *);
    volatile uint64_t *const at = slots; const uint32_t about[10] = { c->how.format ? 0x12345678u : c->how.ten ? 0x88060000u : 0x80000000u, (uint32_t)c->how.rows, 0, W, H, W };
    for (uint32_t i = 0; i < 3; ++i) { const struct gcn_image im = picture(i); for (uint32_t y = 0; y < H; ++y) for (uint32_t x = 0; x < W; ++x) *gcn_pixel(&im, x, y) = shade(x, y, i); }
    const uint32_t n = 1000; for (uint32_t i = 0; i < n; ++i) words[1][i] = 0x80000000u;       /* a list: something, then the console's place, then perhaps some settings */
    const uint32_t behind = c->how.end == 1 ? 5 : 0, place = c->how.empty ? 0 : n - 64 - behind; if (c->how.end != 2) { words[1][place] = 0xc03e1000u; words[1][place + 1] = c->how.end == 1 ? 0x68750778u : 0x68750777u; } if (behind) { words[1][n - 5] = 0xc0017900u; words[1][n - 4] = 0x242; words[1][n - 3] = 4; words[1][n - 2] = 0xc0002f00u; words[1][n - 1] = 1; }
    void *const lists[2] = { words[0], words[1] }, *const constants[2] = { (void *)1, (void *)2 }; const uint32_t sizes[2] = { 64, n * 4 }, constant_sizes[2] = { 4, 5 }, tail[1] = { 256 }; void *const only[1] = { words[1] };
    for (uint32_t t = 0;;) {
        while (c->turn == t) usleep(20);
        t = c->turn; if (t == 1 || (c->how.anew && t == (uint32_t)c->how.anew)) if (((b_fn)at[3])(5, 1, (void *const *)screen, 3, about) != 3) wrong("the game was told no");
        const uint64_t arg = 0x1122334455667788ull, i = t % 3 + 1; void *const *const k = c->how.constants ? constants : NULL; const uint32_t *const ks = c->how.constants ? constant_sizes : NULL; uint64_t said;
        if (c->how.empty) said = ((s_fn)at[0])(1, only, tail, k, ks, 5, i, 1, arg); else said = c->how.way == 0 ? ((s_fn)at[0])(2, lists, sizes, k, ks, 5, i, 1, arg) : c->how.way == 1 ? ((w_fn)at[1])(77, 2, lists, sizes, k, ks, 5, i, 1, arg) : ((v_fn)at[2])(5, i, 1, arg);
        if (said != 0x99) wrong("the game's flip was answered wrongly");
        c->done = t;
    }
}
static int bad; static void check(int ok, const char *what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
static char told[16384]; static void say(const char *text) { if (strlen(told) + strlen(text) + 2 < sizeof(told)) { strcat(told, text); strcat(told, "\n"); } }
static int ended;
static void play(const char *name, struct how how, uint32_t turns) {
    memset(c, 0, sizeof(*c)); c->how = how; told[0] = 0; ended = 0; torn = 0; const pid_t p = fork(); if (!p) game();
    const struct hook_place at = { HOOK_OLD, { { (uint64_t)&slots[0] }, { (uint64_t)&slots[1] }, { (uint64_t)&slots[2] }, { (uint64_t)&slots[3] } }, 0, 0, { { (uint64_t)code + 0x40, 0x3f00 } }, { { (uint64_t)data + 0x40, 0x3000 } }, { { 0, 0 } }, 0, 0, 0, 0 }; int detail; uint64_t where = 0;
    if (dead_at) {                                  /* every write fails once: the pointers are the console's own again */
        int total = 0, fine = 1; uint64_t now[4]; for (; dead_at < 30; ++dead_at) { writes = 0; if (hook_enter(p, &at, &where, &detail) == HOOK_IN) break; ++total; fine &= kernel_proc_copyout(p, (intptr_t)slots, now, 32) == 0 && !memcmp(now, slots, 32); const unsigned char none[0x3000] = { 0 }; const int m = memory(p); fine &= pwrite(m, none, 0x3000, (off_t)at.code[0].at) > 0 && pwrite(m, none, 0x3000, (off_t)at.data[0].at) > 0; close(m); }
        dead_at = 0; check(fine && total >= 6, "a PS4 game: whatever stops the way in, all its pointers are its own again"); if (hook_enter(p, &at, &where, &detail) != HOOK_FUNCTIONS) wrong("it goes in twice");
    } else { const int e = hook_enter(p, &at, &where, &detail); if (e != HOOK_IN) { printf("     %s: step %d %x\n", name, e, (unsigned)detail); wrong("it did not go in"); } }
    torn = 0; director_begin(p, where, how.look, say);
    for (uint32_t i = 0; i < turns && !c->wrong; ++i) {
        ++c->turn; int k = 0; for (; k < 250000 && c->done != c->turn; ++k) usleep(20);
        if (c->done != c->turn) { wrong("the game stands still"); break; }
        for (int n = 0; n < 2 && !ended; ++n) if (!director_step(8)) ended = 1;
    }
    kill(p, SIGKILL); waitpid(p, NULL, 0); if (c->wrong) printf("     %s: %s\n%s", name, c->what, told);
}
static int plain(const char *why) { const int ok = !c->wrong && !c->drawn && ended && !torn && strstr(told, why); if (!ok) printf("     (%s) drawn %u ended %d\n%s", why, c->drawn, ended, told); return ok; }
static int shown(void) { const int ok = !c->wrong && !ended && !torn && c->drawn > 100 && strstr(told, "costs"); if (!ok) printf("     drawn %u, small %u, more %u, ended %d\n%s", c->drawn, c->smalls, c->more, ended, told); return ok; }
int main(void) {
    const int f = MAP_PRIVATE | MAP_ANONYMOUS, rw = PROT_READ | PROT_WRITE; c = mmap(NULL, sizeof(*c), rw, MAP_SHARED | MAP_ANONYMOUS, -1, 0); setvbuf(stdout, NULL, _IOLBF, 0);
    unsigned char *const all = mmap(NULL, 5 * PAGE, rw, f, -1, 0); code = (unsigned char *)(((uintptr_t)all + PAGE - 1) & ~(uintptr_t)(PAGE - 1)); data = code + PAGE; slots = (uint64_t *)(void *)(code + 2 * PAGE);
    for (int i = 0; i < 2; ++i) words[i] = mmap(NULL, PAGE, rw, f, -1, 0); for (int i = 0; i < 3; ++i) screen[i] = mmap((void *)(0x300000000ull + (uint64_t)i * 0x1000000), BYTES, rw, f | MAP_FIXED_NOREPLACE, -1, 0);
    slots[0] = (uint64_t)submit; slots[1] = (uint64_t)workload; slots[2] = (uint64_t)video; slots[3] = (uint64_t)buffers; mprotect(code, PAGE, PROT_READ | PROT_EXEC);
    dead_at = 1; play("as it should be", (struct how){ .look = 2 }, 1500); check(shown() && c->registers == 1, "CRT-Lottes in a PS4 game: one list more, in front of the console's place; every picture drawn anew");
    play("Pro", (struct how){ .look = 1, .neo = 1, .way = 1, .ten = 1, .constants = 1 }, 1500); check(shown() && strstr(told, "PS4 Pro ("), "the same as a PS4 Pro lays its pictures out, 10 bits a colour, and by the other call");
    play("trailing", (struct how){ .look = 5, .end = 1, .says = 1 }, 1500); check(shown(), "a game that puts settings behind the console's place");
    play("empty", (struct how){ .look = 3, .empty = 1 }, 1500); check(shown(), "a last list with nothing but the console's place in it");
    play("rows", (struct how){ .look = 4, .rows = 1, .anew = 900 }, 2200); check(shown() && c->registers == 2 && strstr(told, "anew"), "pictures row by row; and the game sets them up anew");
    play("other end", (struct how){ .look = 1, .end = 2 }, 2500); check(plain("was not found") && !c->more, "commands that end in a way that is not known: the game's own go through as they are, and the log has them");
    play("video", (struct how){ .look = 1, .way = 2 }, 400); check(plain("without the chip's help") && !c->more, "a game that shows its pictures by itself: left alone");
    play("console says otherwise", (struct how){ .look = 1, .says = 2 }, 1200); check(shown() && strstr(told, "says otherwise"), "the pictures lie otherwise than the console says (SEGA Mega Drive Classics): looked at again, then what is seen counts");
    play("flat", (struct how){ .look = 1, .flat = 1 }, 1500); if (!strstr(told, "shown by") || c->more || c->wrong) { check(0, "a picture that tells nothing"); printf("%s", told); } else check(1, "a picture that tells nothing: it waits");
    play("small one wrong", (struct how){ .look = 1, .odd = 1 }, 13000); check(plain("not the game's"), "a small picture that is not the game's: nothing is drawn");
    play("format", (struct how){ .look = 1, .format = 1 }, 400); check(plain("another kind"), "a format it does not know"); play("few", (struct how){ .look = 1, .few = 1 }, 400); check(plain("too little memory"), "a game that needs its memory keeps it"); play("elsewhere", (struct how){ .look = 1, .elsewhere = 1 }, 1200); check(plain("laid out"), "memory in a place the shaders cannot use");
    play("slow", (struct how){ .look = 1, .slow = 1 }, 5000); check(plain("keep up") && c->more <= 8, "a chip that does not answer: no more work is given to it");
    return bad != 0;
}
