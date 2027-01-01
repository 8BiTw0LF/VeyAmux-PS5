/* helper/more.c on this PC: a made-up shell in a process of its own lays out the place for games, and a made-up kernel says how much they get. Only the game that was named gets more, only while
 * everything is as it should be, and afterwards all is as it was. SPDX-License-Identifier: GPL-3.0-only */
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
#include <ps5/mdbg.h>
#include "../helper/more.h"
static int bad; static void check(int ok, const char *what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
enum { PAGE = 0x4000, WORLD = 0x3000000 };
static struct shared { volatile uint32_t turn, done, calls; volatile uint64_t got, seen; volatile int refuse, no_place; uint32_t category; char title[12]; } *c;      /* seen: the number when the game is started */
static unsigned char *code, *data, *kernel; static uint64_t *slot; static int dead_at, writes, loose;
intptr_t base_of(void); intptr_t base_of(void) { return (intptr_t)kernel; }
static uint32_t firmware = 0x14420001; uint32_t kernel_get_fw_version(void) { return firmware; }
static int memory(pid_t p) { char path[64]; snprintf(path, sizeof(path), "/proc/%d/mem", (int)p); return open(path, O_RDWR); }
int mdbg_copyout(pid_t p, intptr_t a, void *to, size_t n) { const int f = memory(p); const ssize_t k = pread(f, to, n, a); close(f); return k == (ssize_t)n ? 0 : -1; }
int kernel_proc_copyout(pid_t p, intptr_t a, void *to, size_t n) { return mdbg_copyout(p, a, to, n); }
int kernel_proc_copyin(pid_t p, const void *from, intptr_t a, size_t n) { if (++writes == dead_at) return -1; const int f = memory(p); const ssize_t k = pwrite(f, from, n, a); close(f); return k == (ssize_t)n ? 0 : -1; }
int kernel_get_vmem_protection(pid_t p, intptr_t a, size_t n) { (void)p; (void)n; return (unsigned char *)a >= code && (unsigned char *)a < code + PAGE ? PROT_READ | PROT_EXEC : PROT_READ | PROT_WRITE; }
int kernel_mprotect(pid_t p, intptr_t a, size_t n, int r) { (void)p; (void)a; (void)n; (void)r; return -1; }
int kernel_dynlib_handle(pid_t p, const char *l, uint32_t *h) { (void)p; (void)l; (void)h; return -1; }
intptr_t kernel_dynlib_dlsym(pid_t p, uint32_t h, const char *n) { (void)p; (void)h; (void)n; return 0; }
int raw_get(pid_t p, uint64_t a, void *to, size_t n) { (void)p; (void)a; (void)to; (void)n; return -1; }
int raw_put(pid_t p, uint64_t a, const void *from, size_t n) { (void)p; (void)a; (void)from; (void)n; return -1; }
static int in(intptr_t a, size_t n) { return (unsigned char *)a >= kernel && (unsigned char *)a + n <= kernel + WORLD; }
int32_t kernel_copyout(intptr_t a, void *to, size_t n) { if (!in(a, n)) return -1; memcpy(to, (void *)a, n); return 0; }
static int stuck; int32_t kernel_copyin(const void *from, intptr_t a, size_t n) { if (!in(a, n) || n != 1 || a != (intptr_t)kernel + 0x2f040b8 + 3) { loose = 1; return -1; } if (!stuck) memcpy((void *)a, from, n); return 0; }
#define AT(off, type) (*(volatile type *)(kernel + (off)))
enum { ADDED = 0x2f040b8, PLACE = 0x2efe000, BACKING = 0x2efe008, NUMBER = 0x2f04110, PROFILE = 0x2f05400, MOST = 0x2f05418, BOX = 0x1000, ABOUT = 0x2000 };
/* the game's place: nobody in it, or laid out and not started yet */
static void place(int is, int pro) {
    AT(NUMBER, uint32_t) = is ? 1 : 0; AT(PROFILE, uint32_t) = 1; AT(BACKING, uint64_t) = 0x100000000ull; AT(PLACE, uint64_t) = is ? (uint64_t)(uintptr_t)kernel + BOX : 0; memset(kernel + BOX, 0, 0x200);
    AT(BOX + 8, uint64_t) = (uint64_t)(uintptr_t)kernel + ABOUT; AT(ABOUT + 0x58, uint8_t) = (uint8_t)(pro ? 2 : 1); AT(BOX + 0x80, uint64_t) = 0x400000000ull; AT(BOX + 0x128, uint32_t) = 0xf000; AT(BOX + 0x12c, uint32_t) = 77;
}
struct wish { uint32_t category; char title[10]; };
static uint64_t mount(const struct wish *w, uint64_t b, uint64_t d) { if (b != 2 || d != 3) c->calls = 99; ++c->calls; if (c->refuse) return 0x80020016u; if (w->category == 0xf000 && !c->no_place) place(1, c->no_place != 2); return 5; }
static void rest(uint32_t us) { usleep(us / 10); }
static void shell(void) { for (uint32_t at = 0;;) { while (c->turn == at) usleep(50); at = c->turn; struct wish w; w.category = c->category; memcpy(w.title, c->title, 10); const uint64_t was = AT(ADDED, uint64_t); (void)was;
    c->got = ((uint64_t (*)(const struct wish *, uint64_t, uint64_t))*(volatile uint64_t *)slot)(&w, 2, 3); c->seen = AT(ADDED, uint64_t); if (AT(PLACE, uint64_t)) { AT(BOX + 0x38, uint64_t) = 0x150000000ull + 0x1c000000 + c->seen; AT(BOX + 0x150, uint8_t) = 0x40; } c->done = at; } }
static char told[4096]; static void tell(const char *t) { if (strlen(told) + strlen(t) + 2 < sizeof(told)) { strcat(told, t); strcat(told, "\n"); } }
static uint32_t turn; static int runs;
static void ask(const char *title, uint32_t category) { snprintf(c->title, sizeof(c->title), "%s", title); c->category = category; c->turn = ++turn; }
static int ends(int steps) { for (int i = 0; i < 20000 && c->done != turn; ++i) { if (steps) more_step(5, 0); usleep(100); } return c->done == turn; }
static pid_t p; static struct more_place at;
static void go(void) { if (p > 0) { kill(p, SIGKILL); waitpid(p, NULL, 0); more_step(1, 0); } memset(c, 0, sizeof(*c)); turn = 0; told[0] = 0; memset(data, 0, PAGE); memset(data, 7, 0x100); *slot = (uint64_t)(uintptr_t)mount; AT(ADDED, uint64_t) = AT(MOST, uint64_t) = 0; place(0, 0); if ((p = fork()) == 0) shell(); at.pid = p; usleep(20000); }
static uint64_t pointer(void) { uint64_t v = 0; mdbg_copyout(p, (intptr_t)slot, &v, 8); return v; }
static int usual(void) { return pointer() == (uint64_t)(uintptr_t)mount && !AT(ADDED, uint64_t) && !loose; }
#define OK(x, what) do { const int is = (x); check(is, what); if (!is) printf("     calls %u, got %llx, seen %llx, pointer %d, number %llx\n%s", c->calls, (unsigned long long)c->got, (unsigned long long)c->seen, pointer() == (uint64_t)(uintptr_t)mount, (unsigned long long)AT(ADDED, uint64_t), told); } while (0)
int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0); const int f = MAP_PRIVATE | MAP_ANONYMOUS, rw = PROT_READ | PROT_WRITE; c = mmap(NULL, sizeof(*c), rw, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    unsigned char *all = mmap(NULL, 4 * PAGE, rw, f, -1, 0); all = (unsigned char *)(((uintptr_t)all + PAGE - 1) & ~(uintptr_t)(PAGE - 1)); code = all; data = all + PAGE; slot = (uint64_t *)(void *)(all + 2 * PAGE); memset(code, 0xc3, 0x800); mprotect(code, PAGE, PROT_READ | PROT_EXEC);
    kernel = mmap(NULL, WORLD, rw, MAP_SHARED | MAP_ANONYMOUS, -1, 0); at = (struct more_place){ 0, { (uint64_t)(uintptr_t)code + 0x840, 0x1a40 }, { (uint64_t)(uintptr_t)data + 0x140, 0x1600 }, (uint64_t)(uintptr_t)slot, (uint64_t)(uintptr_t)mount, (uint64_t)(uintptr_t)rest };
    go(); ask("CUSA00001", 0xf000); OK(ends(0) && c->calls == 1 && c->got == 5 && !c->seen, "a game without us");
    go(); int ok = more_start(&at, "CUSA00002", tell) && more_step(5, 0) == 1; ask("", 0x10); ok &= ends(1); ask("CUSA00003", 0xf000); ok &= ends(1) && !c->seen && c->got == 5; place(0, 0); ask("CUSA00002", 0xf000); ok &= ends(1) && c->seen == 0xc0000000ull && c->got == 5 && more_has();
    OK(ok && strstr(told, "gets 3 GiB more"), "the game that was named, as on a PS4 Pro: 3 GiB more when it is started; another one before it, and a dialog, get what they always got");
    more_step(300, 1); more_step(300, 1); OK(more_has() && AT(ADDED, uint64_t) == 0xc0000000ull && strstr(told, "has 8896 MiB now"), "... it has them for as long as it runs");
    ask("CUSA00003", 0xf000); usleep(30000); ok = c->done != turn && c->calls == 3; ask("", 0x10); OK(ok, "... and no other game may start before the number is the console's again");
    place(0, 0); more_step(300, 0); OK(ends(0) && !more_has() && usual() && !c->seen, "the game has ended: all is as it was, and the next one starts");
    go(); ok = more_start(&at, "CUSA00002", tell); c->no_place = 0; ask("CUSA00002", 0xf000); for (int i = 0; i < 2000 && AT(PLACE, uint64_t) == 0; ++i) usleep(50);
    AT(ABOUT + 0x58, uint8_t) = 1; ok &= ends(1); OK(ok && !c->seen && !more_has() && usual() && strstr(told, "not as on a PS4 Pro"), "a game that runs as on a PS4: nothing is changed");
    static const struct { uint32_t at; uint64_t v; const char *what; } odd[] = { { MOST, 1, "another tool" }, { BOX + 0x80, 0x180000000ull, "has no more" }, { BACKING, 0, "not as they should" }, { BOX + 0x38, 9, "has its memory" }, { PLACE, 0x123, "cannot be read" } };
    for (size_t i = 0; i < sizeof(odd) / sizeof(odd[0]); ++i) { go(); ok = more_start(&at, "CUSA00002", tell); ask("CUSA00002", 0xf000); for (int k = 0; k < 2000 && AT(PLACE, uint64_t) == 0; ++k) usleep(50);
        usleep(2000); AT(odd[i].at, uint64_t) = odd[i].v; for (int k = 0; k < 200 && !strstr(told, "not for"); ++k) { more_step(5, 0); usleep(100); } if (odd[i].at == PLACE) place(0, 0); ok &= ends(1); OK(ok && !c->seen && !more_has() && usual() && strstr(told, odd[i].what), odd[i].what); }
    go(); AT(ADDED, uint64_t) = 0xc0000000ull; OK(!more_start(&at, "CUSA00002", tell) && pointer() == (uint64_t)(uintptr_t)mount && strstr(told, "another tool"), "another tool gives it already: it is left to it");
    go(); ok = more_start(&at, "CUSA00002", tell); ask("CUSA00002", 0xf000); ok &= ends(0); more_step(5, 0); OK(ok && c->got == 5 && !c->seen && usual() && strstr(told, "long enough"), "nobody comes: the game goes on after a second");
    go(); ok = more_start(&at, "CUSA00002", tell); c->refuse = 1; ask("CUSA00002", 0xf000); ok &= ends(1) && c->got == 0x80020016u; c->refuse = 0; for (int i = 0; i < 400; ++i) more_step(100, 0); OK(ok && usual() && !more_has() && strstr(told, "did not come by"), "a place that is refused, and a game that never comes");
    go(); stuck = 1; ok = more_start(&at, "CUSA00002", tell); ask("CUSA00002", 0xf000); ok &= ends(1); stuck = 0; OK(ok && !c->seen && usual() && !more_has() && strstr(told, "could not be written"), "a number that cannot be written: as it was");
    go(); firmware = 0x14000001; OK(!more_known(firmware) && !more_start(&at, "CUSA00002", tell) && usual(), "a firmware that is not known: nothing at all"); firmware = 0x14420001;
    int total = 0; ok = 1; for (dead_at = 1; dead_at < 12; ++dead_at) { go(); writes = 0; const int e = more_start(&at, "CUSA00002", tell); ask("CUSA00002", 0xf000); ok &= ends(1); place(0, 0); more_step(300, 0); more_step(300, 0); const int n = writes < dead_at; dead_at += 100; if (!n) { ++total; ask("CUSA00003", 0xf000); ok &= ends(1); place(0, 0); } dead_at -= 100; ok &= !AT(ADDED, uint64_t); (void)e; if (n) break; }
    dead_at = 0; OK(ok && total >= 6, "a write into the shell that fails: no number is left behind, and games start");
    /* the helper is started anew while the game runs */
    go(); ok = more_start(&at, "CUSA00002", tell); ask("CUSA00002", 0xf000); ok &= ends(1) && more_has(); fflush(stdout); const pid_t q = fork(); if (!q) { extern void more_forget(void); more_forget(); told[0] = 0; int fine = more_back(&at, tell) == 1 && more_has() && !strcmp(told, "CUSA00002 still has more memory\n"); more_step(300, 1); fine &= more_has(); place(0, 0); more_step(300, 0); _exit(fine && !more_has() && usual() ? 0 : 1); }
    int st; waitpid(q, &st, 0); check(ok && st == 0, "the helper started anew: it knows what the one before it did, and puts it back"); (void)runs; kill(p, SIGKILL); check(!loose, "and nothing else in the kernel was written"); return bad != 0;
}
