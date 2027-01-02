/* helper/imports.c on this PC, against made-up kernel tables: slots are found in different places in different "games", in either
 * table, in a module beside the main program, and broken tables are left alone. */
#include <stdio.h>
#include <string.h>
#include <ps5/kernel.h>
#include <ps5/mdbg.h>
#include "../helper/imports.h"

struct sym { uint32_t name; uint8_t info, other; uint16_t section; uint64_t value, size; };
struct rel { uint64_t at, info; int64_t add; };
static struct fake { uint64_t object[64], tables[64]; struct sym symbols[8]; struct rel calls[4], others[5000]; char names[256], path[64]; uint64_t image[512]; } f[3];
static uint64_t process[256], head; static int bad;
intptr_t kernel_get_proc(pid_t p) { return p == 7 ? (intptr_t)process : 0; }
static int inside(uint64_t at, size_t n) {
#define IN(x) if (at >= (uint64_t)(uintptr_t)&(x) && at + n <= (uint64_t)(uintptr_t)&(x) + sizeof(x)) return 1
    IN(f); IN(process); IN(head); return 0;
}
int32_t kernel_copyout(intptr_t a, void *to, size_t n) { if (!inside((uint64_t)a, n)) return -1; memcpy(to, (void *)a, n); return 0; }
int kernel_get_vmem_protection(pid_t p, intptr_t a, size_t n) { (void)p; (void)a; (void)n; return 3; }
int mdbg_copyout(pid_t p, intptr_t a, void *to, size_t n) { (void)p; return kernel_copyout(a, to, n); }
int kernel_proc_copyout(pid_t p, intptr_t a, void *to, size_t n) { (void)p; return kernel_copyout(a, to, n); }
#define P(x) (uint64_t)(uintptr_t)(x)
static void make(int i, const char *path, const char *const *names, int n_names) {
    struct fake *g = &f[i]; memset(g, 0, sizeof(*g)); strcpy(g->path, path); size_t at = 1;
    for (int k = 0; k < n_names; ++k) { g->symbols[k + 1].name = (uint32_t)at; strcpy(g->names + at, names[k]); at += strlen(names[k]) + 1; }
    g->object[1] = P(g->path); g->object[5] = (uint64_t)i; g->object[6] = P(g->image); g->object[7] = sizeof(g->image); g->object[0x148 / 8] = P(g->tables);
    uint64_t *t = g->tables; t[5] = P(g->symbols); t[6] = sizeof(g->symbols); t[7] = P(g->names); t[8] = at; t[9] = P(g->calls); t[10] = sizeof(g->calls); t[11] = P(g->others); t[12] = sizeof(g->others);
}
static void chain(int n) { process[0x3e8 / 8] = P(&head); head = n ? P(f[0].object) : 0; for (int i = 0; i < n; ++i) f[i].object[0] = i + 1 < n ? P(f[i + 1].object) : 0; }
static void check(int ok, const char *what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
static const struct import *of(const struct import *a, int n, int kind) { for (int i = 0; i < n; ++i) if (a[i].kind == kind) return &a[i]; return NULL; }

int main(void) {
    struct import a[8]; int n, m; const struct import *x;
    const char *const agc[] = { "LtTouSCZjHM#A#B", "YUeqkyT7mEQ#C#D", "YndgXqQVV7c#E#F" }, *const video[] = { "U46NwOiJpys#A#B" }, *const none[] = { "LtTouSCZjHM#A#B", "YUeqkyT7mEX#C#D" };
    make(0, "/app0/eboot.bin", agc, 3); f[0].calls[0] = (struct rel){ 64, 1ull << 32 | 7, 0 }; f[0].calls[2] = (struct rel){ 128, 2ull << 32 | 7, 0 }; f[0].image[16] = 0x812345678; f[0].image[8] = 5;
    f[0].others[4321] = (struct rel){ 256, 3ull << 32 | 6, 0 }; f[0].image[32] = P(&f[0].image[3]); chain(1);
    n = imports_find(7, a, 8, &m, IMPORTS_ALL); x = of(a, n, FLIP_AGC);
    check(n == 2 && m == 1 && x && x->slot == P(&f[0].image[16]) && x->target == 0x812345678 && x->linked && !x->system && !strcmp(x->module, "eboot.bin"), "a game's flip, by name alone");
    x = of(a, n, FLIP_PAD); check(x && x->slot == P(&f[0].image[32]) && !x->linked, "one far into the other table, not linked yet");
    f[0].calls[2].at = 320; f[0].image[40] = 0x9000; n = imports_find(7, a, 8, &m, IMPORTS_ALL); x = of(a, n, FLIP_AGC); check(x && x->slot == P(&f[0].image[40]) && x->target == 0x9000, "another version of the game, another place");
    make(0, "/app0/eboot.bin", none, 2); make(1, "/app0/Media/Modules/engine.prx", video, 1); f[1].calls[3] = (struct rel){ 8, 1ull << 32 | 7, 0 }; f[1].image[1] = 0x77;
    make(2, "/system/common/lib/libSceAgc.sprx", video, 1); f[2].calls[0] = (struct rel){ 16, 1ull << 32 | 7, 0 }; chain(3);
    n = imports_find(7, a, 8, &m, IMPORTS_ALL); check(n == 2 && m == 3 && a[0].kind == FLIP_VIDEO && !strcmp(a[0].module, "engine.prx") && !a[0].system && a[1].system, "a game whose engine is a module of its own; the console's own marked");
    check(imports_find(7, a, 8, &m, IMPORTS_PROGRAM) == 0 && m == 1, "asked for the program alone, the other modules are not touched");
    struct own o[4]; n = imports_find(7, a, 8, &m, IMPORTS_OWN); check(n == 1 && m == 2 && !strcmp(a[0].module, "engine.prx") && a[0].base == P(f[1].image), "the game and what it brought along: the console's modules are not looked into");
    check(imports_own(7, o, 4) == 2 && o[0].base == P(f[0].image) && !strcmp(o[0].path, "eboot.bin") && o[1].base == P(f[1].image) && !strcmp(o[1].path, "Media/Modules/engine.prx") && imports_own(7, o, 0) == 0 && imports_own(8, o, 4) == 0, "a module of the game's own: where it is, and its file");
    strcpy(f[1].path, "/x/app0/../../secret.prx"); check(imports_own(7, o, 4) == 1, "a path that leaves the game's folder is not followed"); strcpy(f[1].path, "/app0/Media/Modules/engine.prx");
    f[1].symbols[1].value = 99; n = imports_find(7, a, 8, &m, IMPORTS_ALL); check(n == 1 && a[0].system, "a function a module has itself is not an import"); f[1].symbols[1].value = 0;
    f[1].calls[3].at = sizeof(f[1].image) + 8; n = imports_find(7, a, 8, &m, IMPORTS_ALL); check(n == 2 && a[0].slot == 0, "a slot outside the module is not believed");
    f[1].tables[5] = 0x1234; f[2].tables[8] = 1ull << 60; n = imports_find(7, a, 8, &m, IMPORTS_ALL); check(n == 0, "broken tables are left alone");
    {   /* an older PS4 game (Watch Dogs): made for one place, so its table counts from 0, and one function named twice, of which the second is used */
        const char *const old[] = { "xbxNatawohc#A#B", "w3BY+tAEiQY#C#D", "w3BY+tAEiQY#E#F" }; const uint64_t wants = 0x400000; make(0, "/app0/eboot.bin", old, 3); chain(1);
        f[0].calls[0] = (struct rel){ wants + 64, 1ull << 32 | 7, 0 }; f[0].calls[1] = (struct rel){ wants + 72, 3ull << 32 | 7, 0 }; f[0].image[8] = 0x812345678; f[0].image[9] = 0x912345678;
        n = imports_find(7, a, 8, &m, IMPORTS_PROGRAM); x = of(a, n, FLIP_GNM); check(n == 2 && x && !x->slot && x->raw == wants + 64, "a program made for one place, taken for one that is not: nothing is believed");
        imports_lowest(wants); n = imports_find(7, a, 8, &m, IMPORTS_PROGRAM); x = of(a, n, FLIP_GNM); const struct import *const y = of(a, n, FLIP_BUFFERS); imports_lowest(0);
        check(n == 2 && x && x->slot == P(&f[0].image[8]) && x->linked && y && y->slot == P(&f[0].image[9]) && y->target == 0x912345678, "... and with its place known; a function that is named twice");
    }
    {   /* the pointers themselves, whatever the tables say: in the written part of the game's own modules, never in the console's; a twin counts as the same */
        uint64_t want[FLIP_KINDS][IMPORTS_TWINS] = { { 0 } }; unsigned read, dark; const char *const old[] = { "xbxNatawohc#A#B" }; make(0, "/app0/eboot.bin", old, 1); make(1, "/app0/engine.prx", video, 1); make(2, "/system/common/lib/libSceAgc.sprx", video, 1); chain(3);
        want[FLIP_GNM][0] = 0x812345678; want[FLIP_GNM][1] = 0x812349999; want[FLIP_BUFFERS][0] = 0x912345678;
        for (int i = 0; i < 3; ++i) { f[i].image[3] = 0x812345678; f[i].image[200] = 0x912345678; f[i].image[300] = 0x812349999; f[i].object[9] = P(&f[i].image[100]); f[i].object[10] = 1608; }
        n = imports_search(7, want, a, 8, &read, &dark); check(n == 4 && a[0].kind == FLIP_BUFFERS && a[0].slot == P(&f[0].image[200]) && a[1].kind == FLIP_GNM && a[1].slot == P(&f[0].image[300]) && a[1].linked && a[2].base == P(f[1].image) && !strcmp(a[2].module, "engine.prx") && !dark, "the pointers looked for themselves: only what is written, only the game's own");
        f[0].object[10] = 1ull << 40; n = imports_search(7, want, a, 8, &read, &dark); check(n == 5 && a[0].slot == P(&f[0].image[3]) && a[0].raw == 24, "a module that does not say where its data is: all of it");
        memcpy((char *)&f[0].image[50] + 4, &(uint64_t){ 0x912345678 }, 8); n = imports_search(7, want, a, 8, &read, &dark); check(n == 5, "a number across two places is no pointer"); check(imports_search(7, want, a, 2, &read, &dark) == 2, "no more than there is room for");
        f[0].object[7] = 1ull << 63; f[0].object[6] = 1ull << 63; check(imports_search(7, want, a, 8, &read, &dark) == 2, "a module that cannot be: left out"); memset(want, 0, sizeof(want)); check(imports_search(7, want, a, 8, &read, &dark) == 0 && imports_search(8, want, a, 8, &read, &dark) == -1, "nothing wanted: nothing is found, not even empty places");
    }
    {   /* what the console's own modules have, whatever they are called */
        const char *const theirs[] = { "xbxNatawohc#A#B", "U46NwOiJpys#A#B" }; char module[64], text[64]; const char *const words[] = { "Gnm", "kernel", NULL };
        make(0, "/app0/eboot.bin", theirs, 2); make(1, "/system/common/lib/libkernel.sprx", none, 1); make(2, "/system/common/lib/libSceGnmDriverOld.sprx", theirs, 2); chain(3); f[0].symbols[1].value = 0x40; f[2].symbols[1].value = 0x50; const uint64_t there = P(f[2].image);
        check(imports_function(7, "sceGnmSubmitAndFlipCommandBuffers", module) == there + 0x50 && !strcmp(module, "libSceGnmDriverOld.sprx"), "a function found in a library with another name, never in the game itself");
        check(!imports_function(7, "sceVideoOutSubmitFlip", module) && !imports_function(7, "sceSomethingElse", module) && !imports_function(8, "sceGnmSubmitAndFlipCommandBuffers", module), "one that is only asked for there, and one nobody knows: not found");
        check(imports_console(7, there + 0x50, "sceGnmSubmitAndFlipCommandBuffers", module) == 2 && !strcmp(module, "libSceGnmDriverOld.sprx") && imports_console(7, there + 0x60, "sceGnmSubmitAndFlipCommandBuffers", module) == 1, "a pointer that leads to it, and one that leads beside it");
        check(!imports_console(7, P(f[0].image) + 0x40, "sceGnmSubmitAndFlipCommandBuffers", module) && !imports_console(7, 0x812345678, "sceGnmSubmitAndFlipCommandBuffers", module), "one that is not linked yet, or leads nowhere");
        imports_consoles(7, words, text, sizeof(text)); check(!strcmp(text, " libkernel.sprx libSceGnmDriverOld.sprx"), "the names, for the log"); imports_consoles(7, words, text, 12); check(strlen(text) == 11, "no more of them than there is room for");
        f[2].tables[8] = 1ull << 60; check(!imports_function(7, "sceGnmSubmitAndFlipCommandBuffers", module), "a broken table: not found");
    }
    {   /* the console notes no place at all for a program made for one (0; Watch Dogs, Another World on 14.42): it lies where it wants to */
        const char *const old[] = { "xbxNatawohc#A#B" }; make(0, "/app0/eboot.bin", old, 1); chain(1); const uint64_t at = f[0].object[6]; f[0].object[6] = 0; f[0].calls[0] = (struct rel){ at + 64, 1ull << 32 | 7, 0 }; f[0].image[8] = 0x812345678; imports_lowest(at);
        uint64_t want[FLIP_KINDS][IMPORTS_TWINS] = { { 0 } }; unsigned read, dark; want[FLIP_GNM][0] = 0x812345678; n = imports_find(7, a, 8, &m, IMPORTS_PROGRAM); x = of(a, n, FLIP_GNM); struct own own[2]; const int mine = imports_own(7, own, 2);
        check(n == 1 && x && x->slot == P(&f[0].image[8]) && x->linked && mine == 1 && own[0].base == at && imports_search(7, want, a, 8, &read, &dark) == 1 && a[0].slot == P(&f[0].image[8]), "a program the console notes no place for"); imports_lowest(0);
    }
    {   /* the first thing a program calls (hook.h: the guard) */
        const char *const begins[] = { "bzQExy189ZI#A#B", "8G2LB+A3rzg#A#B" }; make(0, "/app0/eboot.bin", begins, 2); chain(1); f[0].calls[0] = (struct rel){ 64, 1ull << 32 | 7, 0 }; f[0].calls[1] = (struct rel){ 72, 2ull << 32 | 7, 0 }; f[0].image[8] = 0x812345678;
        n = imports_find(7, a, 8, &m, IMPORTS_PROGRAM); x = of(a, n, FLIP_FIRST); const struct import *const y = of(a, n, FLIP_FIRST + 1); check(n == 2 && x && x->slot == P(&f[0].image[8]) && x->linked && y && y->slot == P(&f[0].image[9]) && !y->linked && !strcmp(import_names[FLIP_FIRST], "_init_env"), "the first two things a program calls, filled in or not yet");
    }
    chain(0); check(imports_find(7, a, 8, &m, IMPORTS_ALL) == 0 && imports_find(8, a, 8, &m, IMPORTS_ALL) == -1, "no modules; no such process");
    return bad != 0;
}
