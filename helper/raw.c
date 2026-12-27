/* See raw.h. The walk is that of ps5-payload-dev/sdk, crt/kernel_procio.c (John Tornblom, GPL-3.0). */
#include <ps5/kernel.h>
#include "raw.h"

#define FRAME 0x000ffffffffff000ull
#define HERE 1u                                     /* the entry leads somewhere */
#define USERS 4u                                    /* ... and the program itself may go there */
#define BIG 0x80u                                   /* it is a whole large page, not a further table */
#define MOST (1ull << 40)                           /* no console has memory beyond */
#ifndef RAW_LOWEST
#define RAW_LOWEST 0xffff800000000000ull            /* the kernel's half */
#endif

struct tables { uint64_t map, top; };               /* map: where the kernel sees physical address 0 */
static int fetch(uint64_t at, void *to, size_t size) { return at >= RAW_LOWEST ? kernel_copyout((intptr_t)at, to, size) : -1; }
static int tables_of(pid_t pid, struct tables *t) {
    const intptr_t process = kernel_get_proc(pid); uint64_t space = 0, two[2] = { 0, 0 };    /* the top table as the kernel sees it, and its physical address */
    if (!process || !KERNEL_OFFSET_VMSPACE_VM_PMAP || fetch((uint64_t)process + (uint64_t)KERNEL_OFFSET_PROC_P_VMSPACE, &space, 8) != 0) return -1;
    if (fetch(space + (uint64_t)KERNEL_OFFSET_VMSPACE_VM_PMAP + 0x20, two, sizeof(two)) != 0 || !two[1] || two[1] >= MOST || two[0] < RAW_LOWEST + two[1]) return -1;
    t->map = two[0] - two[1]; t->top = two[1] & FRAME; return 0;
}
static int find(const struct tables *t, uint64_t at, uint64_t *physical, size_t *left) {     /* left: bytes to the end of its page */
    uint64_t entry = t->top;
    if (at >> 47) return -1;
    for (int shift = 39; shift >= 12; shift -= 9) {
        if (fetch(t->map + (entry & FRAME) + ((at >> shift) & 511) * 8, &entry, 8) != 0 || (entry & (HERE | USERS)) != (HERE | USERS)) return -1;
        if (shift > 12 && !((entry & BIG) && shift <= 30)) continue;
        const uint64_t page = 1ull << shift; *physical = (entry & FRAME & ~(page - 1)) | (at & (page - 1)); *left = (size_t)(page - (at & (page - 1)));
        return *physical < MOST ? 0 : -1;
    }
    return -1;
}
static int move(pid_t pid, uint64_t at, unsigned char *get, const unsigned char *put, size_t size) {
    struct tables t; if (!size || tables_of(pid, &t) != 0) return -1;
    for (int go = put ? 0 : 1; go < 2; ++go)        /* (a write looks first) */
        for (size_t done = 0; done < size;) {
            uint64_t physical; size_t n; if (find(&t, at + done, &physical, &n) != 0) return -1;
            if (n > size - done) n = size - done;
            if (go && (put ? kernel_copyin(put + done, (intptr_t)(t.map + physical), n) : kernel_copyout((intptr_t)(t.map + physical), get + done, n)) != 0) return -1;
            done += n;
        }
    return 0;
}
int raw_get(pid_t pid, uint64_t at, void *to, size_t size) { return move(pid, at, to, NULL, size); }
int raw_put(pid_t pid, uint64_t at, const void *from, size_t size) { return move(pid, at, NULL, from, size); }
