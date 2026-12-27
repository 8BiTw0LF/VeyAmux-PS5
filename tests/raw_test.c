/* helper/raw.c against page tables made by hand in a made-up physical memory. */
#include <stdio.h>
#include <string.h>
#include <ps5/kernel.h>
#include "../helper/raw.h"
enum { SIZE = 8 << 20 };
static _Alignas(4096) unsigned char ram[SIZE]; static uint64_t process[16], space[64]; static int bad, writes;
const long KERNEL_OFFSET_VMSPACE_VM_PMAP = 64, KERNEL_OFFSET_PROC_P_VMSPACE = 16;
#define A(x) ((uint64_t)(uintptr_t)(x))
static int in(uint64_t a, size_t n) { return (a >= A(ram) && a + n <= A(ram) + SIZE) || (a >= A(process) && a + n <= A(process) + sizeof(process)) || (a >= A(space) && a + n <= A(space) + sizeof(space)); }
intptr_t kernel_get_proc(pid_t p) { return p == 7 ? (intptr_t)process : 0; }
int32_t kernel_copyout(intptr_t a, void *to, size_t n) { if (!in((uint64_t)a, n)) return -1; memcpy(to, (void *)a, n); return 0; }
int32_t kernel_copyin(const void *from, intptr_t a, size_t n) { ++writes; if (!in((uint64_t)a, n)) return -1; memcpy((void *)a, from, n); return 0; }
static uint64_t *entry(uint64_t table, uint64_t at, int shift) { return (uint64_t *)(void *)(ram + table) + ((at >> shift) & 511); }
static void check(int ok, const char *what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
int main(void) {
    const uint64_t at = 0x296bb7000ull, none = 1ull << 63; unsigned char b[0x3000], c[0x3000];
    process[2] = A(space); space[8 + 4] = A(ram) + 0x1000; space[8 + 5] = 0x1000;
    *entry(0x1000, at, 39) = 0x2000 | 7; *entry(0x2000, at, 30) = 0x3000 | 7; *entry(0x3000, at, 21) = 0x4000 | 7;
    *entry(0x4000, at, 12) = none | 0x9000 | 5; *entry(0x4000, at + 0x1000, 12) = 0x7000 | 5; *entry(0x4000, at + 0x2000, 12) = 0x8000 | 5;      /* neighbours here, apart in memory; with a flag in the top bit */
    *entry(0x3000, 0x400000, 21) = 0; for (size_t i = 0; i < SIZE - 0x5000; ++i) ram[0x5000 + i] = (unsigned char)(i * 7 + (i >> 9));
    check(raw_get(7, at + 0xff0, b, 0x1020) == 0 && !memcmp(b, ram + 0x9ff0, 16) && !memcmp(b + 16, ram + 0x7000, 0x1000) && !memcmp(b + 0x1010, ram + 0x8000, 16), "three pages, each somewhere else");
    memset(c, 0xee, sizeof(c)); check(raw_put(7, at + 0xffc, c, 8) == 0 && ram[0x9ffb] != 0xee && !memcmp(ram + 0x9ffc, c, 4) && !memcmp(ram + 0x7000, c, 4) && raw_get(7, at + 0xffc, b, 8) == 0 && !memcmp(b, c, 8), "a write over the border of two pages, and nothing beside it");
    writes = 0; memcpy(b, ram + 0x8000, 0x1000); check(raw_put(7, at + 0x2ff0, c, 32) == -1 && !writes && !memcmp(b, ram + 0x8000, 0x1000), "the second page is not there: not a byte is written");
    *entry(0x4000, at, 12) = 0x9000 | 1; check(raw_get(7, at, b, 8) == -1, "a page the program itself may not use"); *entry(0x4000, at, 12) = 0x9000 | 4; check(raw_get(7, at, b, 8) == -1, "an entry that leads nowhere"); *entry(0x4000, at, 12) = 1ull << 41 | 5; check(raw_get(7, at, b, 8) == -1, "a place beyond all memory");
    *entry(0x3000, at, 21) = 0x400000 | 0x87; check(raw_get(7, at + 0x1234, b, 64) == 0 && !memcmp(b, ram + 0x400000 + ((at + 0x1234) & 0x1fffff), 64), "a large page of 2 MiB");
    check(raw_get(8, at, b, 8) == -1 && raw_get(7, 1ull << 50, b, 8) == -1 && raw_get(7, at, b, 0) == -1, "no such process, no such address, nothing to do"); space[8 + 5] = 0; check(raw_get(7, at, b, 8) == -1, "a process without tables");
    return bad != 0;
}
