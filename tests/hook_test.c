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
#include <ps5/mdbg.h>
#include "../helper/hook.h"
#include "../helper/raw.h"

enum { PAGE = 0x4000 };
#define PLACE(f, r, c, cn, d, dn, k) { k, { { f }, { r } }, 0, 0, { { c, cn } }, { { d, dn } }, { { 0, 0 } }, 0, 0, 0, 0, { 0 } }
static struct shared { volatile uint32_t turn, done, flips, registers, wrong, refuse; volatile uint64_t args[6], work; } *c;
static unsigned char *code, *data, *module; static uint64_t *slots;     /* slots[3]: flip, slots[700]: register */
static uint64_t game_flip(uint64_t a, uint64_t b, uint64_t d, uint64_t e, uint64_t f, uint64_t g) { const uint64_t v[6] = { a, b, d, e, f, g }; for (int i = 0; i < 6; ++i) c->args[i] = v[i]; ++c->flips; return 0x1122334455667788ull; }
static int32_t game_register(int32_t h, int32_t s, int32_t st, const uint64_t *b, int32_t n, const uint64_t *a, int32_t x, void *y) { (void)st; (void)n; if (h != 5 || s != 1 || !b || !a || x != 77 || y != (void *)88) c->wrong = 2; ++c->registers; return c->refuse ? -5 : 3; }
static int64_t memory_size(void) { return 1ll << 33; }
static int32_t memory_free(int64_t from, int64_t to, uint64_t align, int64_t *at, uint64_t *size) { if (from || to != 1ll << 33 || align != 0x10000) c->wrong = 3; *at = 4096; *size = 77 << 20; return 0; }

static int lost, dead_at, dumb; static intptr_t away;                     /* what the made-up console does wrong */
int kernel_dynlib_handle(pid_t p, const char *l, uint32_t *h) { (void)p; if (!strcmp(l, "libkernel.sprx")) { *h = 1; return 0; } if (!strcmp(l, "libSceAgc.sprx")) { *h = 2; return 0; } if (!strcmp(l, "libSceVideoOut.sprx")) { *h = 3; return 0; } return -1; }
intptr_t kernel_dynlib_dlsym(pid_t p, uint32_t h, const char *n) {
    static const struct { uint32_t h; const char *n; void *f; } t[] = { { 2, "sceAgcDcbSetFlip", game_flip }, { 3, "sceVideoOutRegisterBuffers2", game_register }, { 1, "sceKernelGetDirectMemorySize", memory_size }, { 1, "sceKernelAvailableDirectMemorySize", memory_free } };
    (void)p; if (h == (uint32_t)lost) return 0;
    for (size_t i = 0; i < 4; ++i) if (t[i].h == h && !strcmp(n, t[i].n)) return (intptr_t)t[i].f;
    return 0;
}
static int memory(pid_t p) { char path[64]; snprintf(path, sizeof(path), "/proc/%d/mem", (int)p); return open(path, O_RDWR); }
static int store, reset, opened, closed; static intptr_t ran;      /* store: the code is locked by the hypervisor, 1: a read says yes and brings nothing, 2: it is refused. Touched by its physical address, it resets the console */
static int in_locked(intptr_t a, size_t n) { return store && a < (intptr_t)code + PAGE && a + (intptr_t)n > (intptr_t)code; }
int kernel_proc_copyout(pid_t p, intptr_t a, void *to, size_t n) { if (mdbg_copyout(p, a, to, n) == 0) return 0; if (in_locked(a, n)) reset = 1; return -1; }
int kernel_mprotect(pid_t p, intptr_t a, size_t n, int may) { (void)p; if (closed) return -1; if (a & (PAGE - 1) || n != PAGE || !(may & 1)) reset = 2; ran = a; opened = may & PROT_EXEC; return 0; }
int mdbg_copyout(pid_t p, intptr_t a, void *to, size_t n) { if (in_locked(a, n)) return store == 2 ? -1 : 0; if (dumb) return 0; if (away && a < away + 0x1000 && a + (intptr_t)n > away) return 0; const int f = memory(p); const ssize_t k = f < 0 ? -1 : pread(f, to, n, a); if (f >= 0) close(f); return k == (ssize_t)n ? 0 : -1; }
static int writes, absent, raws, loose;
static char state(pid_t p) { char path[64], t[256] = { 0 }; snprintf(path, sizeof(path), "/proc/%d/stat", (int)p); FILE *f = fopen(path, "r"); if (!f) return 0; if (!fread(t, 1, 255, f)) t[0] = 0; fclose(f); const char *e = strrchr(t, ')'); return e ? e[2] : 0; }
int raw_get(pid_t p, uint64_t a, void *to, size_t n) { ++raws; if (state(p) != 'T') loose = 1; if (absent) return -1; const int f = memory(p); const ssize_t k = pread(f, to, n, (off_t)a); close(f); return k == (ssize_t)n ? 0 : -1; }
int raw_put(pid_t p, uint64_t a, const void *from, size_t n) { ++raws; if (state(p) != 'T') loose = 1; if (absent || dead_at) return -1; const int f = memory(p); const ssize_t k = pwrite(f, from, n, (off_t)a); close(f); return k == (ssize_t)n ? 0 : -1; }
int kernel_proc_copyin(pid_t p, const void *from, intptr_t a, size_t n) { if (in_locked(a, n)) reset = 1; if (++writes == dead_at) return -1; if (away && a < away + 0x1000 && a + (intptr_t)n > away) return 0; const int f = memory(p); const ssize_t k = f < 0 ? -1 : pwrite(f, from, n, a); if (f >= 0) close(f); return k == (ssize_t)n ? 0 : -1; }
int kernel_get_vmem_protection(pid_t p, intptr_t a, size_t n) {
    char path[64], line[512]; int found = -1; snprintf(path, sizeof(path), "/proc/%d/maps", (int)p); FILE *f = fopen(path, "r"); if (!f) return -1;
    while (fgets(line, sizeof(line), f)) { unsigned long lo, hi; char m[8]; if (sscanf(line, "%lx-%lx %7s", &lo, &hi, m) == 3 && (unsigned long)a >= lo && (unsigned long)a + n <= hi) found = (m[0] == 'r') | (m[1] == 'w') << 1 | (m[2] == 'x') << 2; }
    fclose(f); if (found >= 0 && a >= (intptr_t)data && a < (intptr_t)data + PAGE) found = (found & 3) | (opened && a >= ran && a < ran + PAGE ? 4 : 0);        /* (laid out open, so that it can be opened from here) */
    return found;
}

static uint64_t about[8], records[40]; static int first = 2, count = 2;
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
static void picture(pid_t p, unsigned char to[3][PAGE]) { dumb = absent = 0; kernel_proc_copyout(p, (intptr_t)code, to[0], PAGE); kernel_proc_copyout(p, (intptr_t)data, to[1], PAGE); kernel_proc_copyout(p, (intptr_t)slots, to[2], PAGE); }

int main(int argc, char **argv) {
    const int plain = argc > 1 && !strcmp(argv[1], "plain");
    setvbuf(stdout, NULL, _IOLBF, 0); const int f = MAP_PRIVATE | MAP_ANONYMOUS, rw = PROT_READ | PROT_WRITE;
    c = mmap(NULL, sizeof(*c), rw, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    unsigned char *const all = mmap(NULL, PAGE * 10, rw, f, -1, 0), *const base = (unsigned char *)(((uintptr_t)all + PAGE - 1) & ~(uintptr_t)(PAGE - 1));
    code = base; data = base + 2 * PAGE; slots = (uint64_t *)(void *)(base + 4 * PAGE); module = base + 6 * PAGE; memset(module, 0x90, 0x2000); mprotect(module, PAGE, PROT_READ | PROT_EXEC); memset(code, 0xc3, 0x1000); memset(data, 7, 0x800);
    slots[3] = (uint64_t)game_flip; slots[700] = (uint64_t)game_register; mprotect(code, PAGE, PROT_READ | PROT_EXEC); mprotect(slots, PAGE, PROT_READ);
    records[0] = 0x210000000; records[1] = 0xaaa; records[4] = 0x220000000; about[0] = 0; about[1] = 3840ull << 32; about[2] = 2160; about[4] = 0x80ull << 56; about[6] = 3;
    const pid_t p = fork(); if (p == 0) game();
    /* (across a border of 4 KiB, where a write has to be cut in two) */
    const struct hook_place at = PLACE((uint64_t)&slots[3], (uint64_t)&slots[700], (uint64_t)code + 0x1540, 0x2200, (uint64_t)data + 0x1980, 0x1000, 0); int detail, st; uint64_t where = 0; struct hook h; usleep(50000); picture(p, before);
    int same = 1; const char *failed = "";
#define KEEPS(want, what) do { const int e = hook_enter(p, &use, &where, &detail); picture(p, after); usleep(20000); const uint64_t w = c->work; usleep(20000); if (e != (want) || memcmp(before, after, sizeof(before)) || c->work == w) { same = 0; failed = what; printf("     %s: step %d %x\n", what, e, (unsigned)detail); } } while (0)
    struct hook_place use = at;
    use.code[0].size = 16; KEEPS(HOOK_CODE, "too little room for the code"); use = at; use.data[0].size = 16; KEEPS(HOOK_DATA, "too little room for the data"); use = at;
    lost = 2; KEEPS(HOOK_FUNCTIONS, "not the console's flip"); lost = 3; KEEPS(HOOK_FUNCTIONS, "not the console's registration"); lost = 0;
    use.code[0].at = (uint64_t)code + 0x100; use.code[0].size = 0xf00; KEEPS(HOOK_CODE, "code in the way"); use = at; use.code[0].at = at.data[0].at; KEEPS(HOOK_CODE, "a place that cannot run"); use = at; use.data[0].at = (uint64_t)data; use.data[0].size = 0x880; KEEPS(HOOK_DATA, "data in the way"); use = at; use.data[0].at = at.code[0].at; KEEPS(HOOK_DATA, "a place that cannot be written"); use = at;
    dumb = absent = 1; KEEPS(HOOK_READ, "reads that bring nothing"); check(same, same ? "whatever stops it before the first write, the game is as it was, and runs on" : failed);
    away = (intptr_t)code + 0x1000; /* the page all of its room is on */
    use.code[0].at = (uint64_t)code + 0x1100; use.code[0].size = 0xf00; { absent = 1; const int e = hook_enter(p, &use, &where, &detail); absent = 0; away = 0; picture(p, after); same = e == HOOK_WAIT && !memcmp(before, after, sizeof(before)) && strstr(hook_seen(), "code 0: 3840 bytes unread") != NULL; }
    use = at; check(same, "a page that is not there yet: it waits, and the game is not touched"); if (!same) puts(hook_seen());
    same = 1; int total = 0;                          /* every single write fails once */
    for (dead_at = 1; dead_at < 20; ++dead_at) { writes = 0; const int e = hook_enter(p, &at, &where, &detail); if (e == HOOK_IN) break; ++total; picture(p, after); same &= !memcmp(before[2], after[2], PAGE); const unsigned char none[0x2200] = { 0 }; const int f1 = memory(p); same &= pwrite(f1, none, 0x2200, (off_t)at.code[0].at) == 0x2200 && pwrite(f1, none, 0x1000, (off_t)at.data[0].at) == 0x1000; close(f1); }
    dead_at = 0; if (total != 6 && total != 7) printf("     %d writes\n", total); check(same && (total == 6 || total == 7), "a write that fails: both pointers are the game's own again");
    check(hook_look(p, where, &h) && h.magic == HOOK_MAGIC && !h.flips, "then it goes in");
    picture(p, after); check(!memcmp(before[0], after[0], 0x1540) && !memcmp(before[1], after[1], 0x1980) && where >= at.data[0].at && where < at.data[0].at + at.data[0].size && kernel_get_vmem_protection(p, (intptr_t)slots, 8) == 1 && kernel_get_vmem_protection(p, (intptr_t)code, 8) == 5, "what was there is untouched, and so are the pages' locks");
    check(step() && c->registers == 1 && hook_look(p, where, &h) && h.entered == 1 && h.registers == 1 && h.register_said == 3 && h.start == 2 && h.count == 2 && h.handle == 5 && h.set == 1 && h.data[0] == 0x210000000 && h.meta[0] == 0xaaa && h.data[1] == 0x220000000 && h.attribute[1] >> 32 == 3840 && h.attribute[2] == 2160 && h.attribute[6] == 3 && !h.data[2] && h.free == 77 << 20, "the buffers are noted, the game's call goes through whole");
    int fine = 1; for (int i = 0; i < 98; ++i) fine &= step(); check(fine && c->flips == 98 && hook_look(p, where, &h) && h.flips == 98 && h.index == (uint32_t)-1, "98 pictures, each passed on exactly as it was");
    fine = step(); c->refuse = 1; fine &= step(); check(fine && hook_look(p, where, &h) && h.register_said == (uint32_t)-5 && h.registers == 2 && h.data[0] == 0x210000000, "a refused registration changes nothing");
    const int e = hook_enter(p, &at, &where, &detail); check(e == HOOK_FUNCTIONS && step() && hook_look(p, where, &h) && h.flips == 100, "it does not go in twice");
    check(waitpid(p, &st, WNOHANG) == 0, "the game still runs"); kill(p, SIGKILL); usleep(50000); check(!hook_alive(p) && !hook_look(p, where, &h) && hook_enter(p, &at, &where, &detail) == HOOK_STOP, "a game that has ended is not touched");
    /* GTA VI with every piece of Leonida's in its room (its caves.map for 01.003.001): what frame generation notes does not fit beside them, so
     * nothing goes in, and none of it is touched. Alone, it goes in */
    waitpid(p, &st, 0); static const unsigned text[][2] = { { 0x12e0, 0x1380 }, { 0x2220, 0x226c }, { 0x2270, 0x239e }, { 0x2400, 0x24f0 }, { 0x2500, 0x2580 }, { 0x2b60, 0x2bba }, { 0x3700, 0x3744 }, { 0x3780, 0x3880 }, { 0x3f00, 0x3f5a }, { 0x3fa8, 0x3ff8 } },
        notes[][2] = { { 0x1e00, 0x1e18 }, { 0x1f00, 0x1fd0 }, { 0x2000, 0x2b00 }, { 0x2cc0, 0x2f60 }, { 0x3010, 0x3014 }, { 0x3020, 0x30f0 }, { 0x3180, 0x3200 }, { 0x3200, 0x32c0 }, { 0x3380, 0x3450 }, { 0x3500, 0x3be8 }, { 0x3d00, 0x3ec0 }, { 0x3f20, 0x3f30 }, { 0x3f80, 0x3f90 } };
    fine = 1;
    for (int with = 0; with < 2; ++with) {
        memset(c, 0, sizeof(*c)); turn = 0; mprotect(code, PAGE, rw); memset(code, 0, PAGE); memset(data, 0, PAGE); memset(code, 0xc3, 0x12f1);
        if (with) { for (size_t i = 0; i < sizeof(text) / sizeof(text[0]); ++i) memset(code + text[i][0], 0x90, text[i][1] - text[i][0]); for (size_t i = 0; i < sizeof(notes) / sizeof(notes[0]); ++i) memset(data + notes[i][0], 1, notes[i][1] - notes[i][0]); }
        mprotect(code, PAGE, PROT_READ | PROT_EXEC); const pid_t q = fork(); if (q == 0) game(); usleep(50000);
        const struct hook_place gta = PLACE(at.slot[0][0], at.slot[1][0], (uint64_t)code + 0x1340, 0x2cc0, (uint64_t)data + 0x1e00, 0x2200, 0); const int k = hook_enter(q, &gta, &where, &detail); if (!with) fine &= k == HOOK_IN && step() && step();
        else { static unsigned char now[2][PAGE]; kernel_proc_copyout(q, (intptr_t)code, now[0], PAGE); kernel_proc_copyout(q, (intptr_t)data, now[1], PAGE); fine &= (k == HOOK_DATA || k == HOOK_CODE) && !memcmp(now[0], code, PAGE) && !memcmp(now[1], data, PAGE) && step() && step(); }
        if (!fine) printf("     with %d: step %d, %x: %s\n", with, k, (unsigned)detail, hook_seen());
        if (!with) { kill(q, SIGSTOP); usleep(20000); check(hook_enter(q, &gta, &where, &detail) == HOOK_BUSY, "a game another tool holds is left to it"); }
        kill(q, SIGKILL); waitpid(q, &st, 0);
    }
    check(fine, "GTA VI beside Leonida: there is no room for both, so the game is left as Leonida has it");
    /* GTA VI's code on the console: it can be run, the console's own way brings nothing and says yes, only the page tables lead there */
    memset(c, 0, sizeof(*c)); turn = 0; raws = 0; mprotect(code, PAGE, rw); memset(code, 0, PAGE); mprotect(code, PAGE, PROT_READ | PROT_EXEC); memset(data, 0, PAGE); { const pid_t g = fork(); if (g == 0) game(); usleep(50000);
        const struct hook_place dark = PLACE(at.slot[0][0], at.slot[1][0], (uint64_t)code + 0x1040, 0x2b80, at.data[0].at, at.data[0].size, 0); away = (intptr_t)code + 0x1000; const int k = hook_enter(g, &dark, &where, &detail); away = 0;
        if (plain) { static unsigned char now[2][PAGE]; int clean = 1; kernel_proc_copyout(g, (intptr_t)code, now[0], PAGE); kernel_proc_copyout(g, (intptr_t)data, now[1], PAGE); for (int i = 0; i < PAGE; ++i) clean &= !now[0][i] && !now[1][i];
            check(k == HOOK_WAIT && !raws && clean && step() && step() && c->flips == 1 && c->registers == 1, "code that cannot be read (GTA VI): on the console nothing goes in, nothing is changed, the tables are never used"); }
        if (!plain) check(k == HOOK_IN && raws >= 3 && !loose && step() && step() && c->flips == 1 && c->registers == 1 && hook_look(g, where, &h) && h.flips == 1, "code that cannot be read (GTA VI): it goes in by the page tables, only while the game is held");
        if (plain) {                                /* the same game with a module of its own that can be read: in there, without the tables, and its own code stays as it is */
            struct hook_place more = dark; more.code[1] = (struct hook_room){ (uint64_t)module + 0x2040, 0x1fc0 }; more.data[1] = (struct hook_room){ at.data[0].at, at.data[0].size }; more.data[0].size = 16; away = (intptr_t)code + 0x1000; const int k2 = hook_enter(g, &more, &where, &detail); away = 0; static unsigned char now[PAGE]; int clean = 1; kernel_proc_copyout(g, (intptr_t)code, now, PAGE); for (int i = 0; i < PAGE; ++i) clean &= !now[i]; kernel_proc_copyout(g, (intptr_t)module, now, PAGE); clean &= !memcmp(now, module, 0x2000);
            check(k2 == HOOK_IN && detail >> 16 == 1 && !raws && clean && strstr(hook_seen(), "code 1:") && step() && step() && hook_look(g, where, &h) && h.flips == 2 && c->flips == 3, "GTA VI with a module of its own: in by the room behind that one's code, nothing by the tables"); }
        kill(g, SIGKILL); waitpid(g, &st, 0); }
    memset(c, 0, sizeof(*c)); turn = 0; count = 9; memset(records, 0x11, sizeof(records)); mprotect(code, PAGE, rw); memset(code, 0, PAGE); mprotect(code, PAGE, PROT_READ | PROT_EXEC); memset(data, 0, PAGE); const pid_t q = fork(); if (q == 0) game(); usleep(50000);
    check(hook_enter(q, &at, &where, &detail) == HOOK_IN && step() && hook_look(q, where, &h) && h.count == 9 && h.data[5] && h.magic == HOOK_MAGIC && step(), "more buffers than there is room to note"); kill(q, SIGKILL);
    /* a game from the store on 14.42: its code is locked. Ours goes behind its data */
    count = 2; memset(records, 0, sizeof(records)); records[0] = 0x210000000; records[4] = 0x220000000;
    for (int how = 0; how < 4 && plain; ++how) {    /* the read that brings nothing, the refused one; no leave to run there; too little room */
        waitpid(q, &st, 0); memset(c, 0, sizeof(*c)); turn = 0; opened = 0; closed = how == 2; mprotect(data, PAGE, rw | PROT_EXEC); memset(data, 0, PAGE); memset(data, 7, 0x700); const pid_t g = fork(); if (g == 0) game(); usleep(50000); picture(g, before); store = how == 0 ? 1 : 2;
        struct hook_place shop = at; shop.data[0] = (struct hook_room){ (uint64_t)data + 0x740, 0x4000 - 0x740 }; shop.open[0] = (struct hook_room){ (uint64_t)data + 0x740, how == 3 ? 0xc00 : 0x4000 - 0x740 };
        const int k = hook_enter(g, &shop, &where, &detail); store = 0; picture(g, after); const int kept = !memcmp(before[0], after[0], PAGE) && !memcmp(before[1], after[1], 0x740);
        if (how < 2) check(k == HOOK_IN && !reset && opened && kept && step() && step() && c->flips == 1 && c->registers == 1 && hook_look(g, where, &h) && h.flips == 1, how ? "the same, where reading it is refused" : "a game from the store, its code locked: in behind its data, and the code is never touched");
        else check(k != HOOK_IN && !reset && !opened && kept && !memcmp(before, after, sizeof(before)) && step() && step(), how == 2 ? "no leave to run there: the game is left as it was" : "too little room: the same");
        if (how < 2 && k != HOOK_IN) printf("     step %d, %x: %s\n", k, (unsigned)detail, hook_seen());
        kill(g, SIGKILL); waitpid(g, &st, 0); closed = 0;
    }
    if (plain) check(!reset, "nothing was ever read or written by force where code is locked");
    if (plain) check(!raws, "and in none of the other tests by the tables");
    return bad != 0;
}
