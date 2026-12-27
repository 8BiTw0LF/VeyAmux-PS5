/* A graphics chip for the tests: reads commands as the PS5's does, keeps count of what is written before a barrier, and hands every piece of
 * compute work to the test. Whatever would hang or go wrong on the console is an error here. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <string.h>
struct job { uint64_t code, table; uint32_t across, down, wave32, flush, rsrc[3], threads[3]; };
struct gpu { const char *wrong; uint32_t reg[0x400]; uint64_t clock; int jobs, barriers, open; void (*work)(struct gpu *, const struct job *); void (*barrier)(struct gpu *); void *user; };
#define REG(a) (((a) - 0xb000u) / 4u)
static void gpu_run(struct gpu *g, const uint32_t *w, uint32_t n) {
    struct job j; int waiting = 0;                   /* a job whose flush may follow */
    for (uint32_t at = 0; at < n && !g->wrong;) {
        const uint32_t h = w[at]; if (h == 0xffff1000u) { ++at; continue; }
        if (h >> 30 != 3) { g->wrong = "not a command"; return; }
        const uint32_t op = h >> 8 & 0xff, size = (h >> 16 & 0x3fff) + 2; const uint32_t *const b = w + at + 1; if (at + size > n) { g->wrong = "a command that is cut off"; return; }
        if (waiting && op != 0x46) { waiting = 0; j.flush = 0; g->work(g, &j); }
        if (op == 0x76) { for (uint32_t i = 0; i + 2 < size; ++i) if (b[0] + i < 0x400) g->reg[b[0] + i] = b[1 + i]; else g->wrong = "a register out of place"; }
        else if (op == 0x15) {
            memset(&j, 0, sizeof(j)); j.code = (uint64_t)g->reg[REG(0xb830)] << 8 | (uint64_t)g->reg[REG(0xb834)] << 40; j.across = b[0]; j.down = b[1]; j.wave32 = b[3] >> 15 & 1; j.table = 2ull << 32 | g->reg[REG(0xb908)]; if (b[2] != 1 || !(b[3] & 1)) g->wrong = "work of a strange size";
            j.rsrc[0] = g->reg[REG(0xb848)]; j.rsrc[1] = g->reg[REG(0xb84c)]; j.rsrc[2] = g->reg[REG(0xb8a0)]; for (int i = 0; i < 3; ++i) j.threads[i] = g->reg[REG(0xb81c) + (uint32_t)i]; ++g->jobs; waiting = 1; g->open = 1;
        } else if (op == 0x46) { if (waiting) { waiting = 0; j.flush = 1; g->work(g, &j); } }
        else if (op == 0x49) {
            const uint64_t to = b[2] | (uint64_t)b[3] << 32; if (to & 7) g->wrong = "a note out of place";
            else if (b[1] >> 29 == 1) { if ((int32_t)(b[4] - *(volatile uint32_t *)to) <= 0) g->wrong = "a counter that does not rise"; *(volatile uint32_t *)to = b[4]; } else if (b[1] >> 29 == 3) *(volatile uint64_t *)to = g->clock += 50000; else g->wrong = "a strange note";
        } else if (op == 0x93) {
            if ((int32_t)(*(volatile uint32_t *)(b[1] | (uint64_t)b[2] << 32) - b[3]) < 0) g->wrong = "a wait that never ends";
            ++g->barriers; g->open = 0; if (g->barrier) g->barrier(g);
        } else if (op != 0x10) g->wrong = "an unknown command";
        at += size;
    }
    if (waiting) g->work(g, &j);
}
