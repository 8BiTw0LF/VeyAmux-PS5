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
enum { PAGE = 0x4000, BYTES = 0x900000 }; static uint32_t W = 1920, H = 1080;
struct how { int look, neo, says, way, end, ten, rows, few, elsewhere, slow, flat, odd, constants, anew, empty, format, want, refuse, hz, wish, falls, rises, tight, panel, no_give, vrr, renamed, stuck, small, lags, crawls, alone, odd_rows, no_lane, guard; };     /* way: 0 submit, 1 workload, 2 video; end: how the last list ends; want: frame generation (1), large pictures (2); hz: the console offers 120; falls, rises: from which picture on it makes 30, and 60 again; vrr: a refresh lasts 18 ms when nothing new comes, not 8; renamed: the library for the graphics chip has another name; stuck: after so many works the chip is never done; small: its code has little room; lags: the chip has the next picture already when one is asked for, and that waits for this one to be shown; no_lane: no queue beside the drawing is to be had */
static struct shared { volatile uint32_t turn, done, wrong, drawn, smalls, small_turn, seen, more, registers, second, between, large, larges, filled, pairs, alone, own, total, leaves, configured, looked, joined, panels, refreshed, counted, waits, slept_for, calls, gave, waits_for, sent, comes, began, firsts; volatile uint64_t room; volatile double us, next, turned_at; volatile int32_t rate, screen_now, waiting; char what[96]; struct how how; } *c;
static unsigned char *code, *data; static uint64_t *slots; static uint32_t *words[3], *screen[3]; static struct old_gpu chip; static int torn;
static void wrong(const char *what) { if (!c->wrong) { c->wrong = 1; snprintf(c->what, sizeof(c->what), "%s", what); } }
static uint32_t shade(uint32_t x, uint32_t y, uint32_t t) { const uint32_t r = 200 + x * 600 / W, g = 900 - y * 700 / H, b = 300 + (x + y) / 12 + t % 8; return c->how.flat ? 0xff202020u : c->how.ten ? 0xc0000000u | b << 20 | g << 10 | r : 0xff000000u | b >> 2 << 16 | g >> 2 << 8 | r >> 2; }
static struct gcn_image picture(uint32_t i) { const struct frames_old as = { W, H, (W + 127) & ~127u, !c->how.rows, c->how.neo, c->how.ten, 0 }; const struct gcn_image im = { (uint64_t)screen[i], W, H, (uint32_t)c->how.ten, 0, as }; return im; }
/* frame generation: what the passes work out is old_fg_test.c's; here only that the right ones run on the right pictures, and what is shown is what they made */
/* a shader as it was made, but for the one word that says in which 4 GiB its table is */
static int is_shader(uint64_t at, const unsigned char *file) {
    const struct ngs_header *const s = (const void *)file; const uint32_t *const a = (const void *)at, *const b = (const void *)(file + s->header_bytes); int other = 0;
    for (uint32_t i = 0; i < s->code_bytes / 4; ++i) if (a[i] != b[i] && (other++ || (b[i] & 0xff80ffffu) != 0xbe800382u || a[i] != (b[i] & ~0xffu) + 0x80u + (uint32_t)(at >> 32))) return 0;
    return 1;
}
static uint64_t ours_at(uint32_t i) { return c->joined ? ((const volatile uint64_t *)(slots + 16))[i] : 0; }
static int over(struct old_gpu *g, uint64_t at, const uint32_t *t, uint32_t across, uint32_t down) {
    if (!is_shader(at, frames_old_shader[FG_SHADERS + 1])) return 0;
    const struct gcn_image to = gcn_image(&g->chip, t + 4); if (g->chip.wrong) g->wrong = g->chip.wrong; const uint32_t scale = to.height < 1080 ? 2 : to.height / 540;
    if (across != 16 * scale || down != 4 * scale || (to.at != (uint64_t)screen[c->turn % 3] && !(!c->how.look && (to.at == ours_at(c->turn % 3) || (c->joined == 4 && to.at == ours_at(3 + c->turn % 3)))))) g->wrong = "a panel over something else";
    ++c->panels; return 1;
}
static void passes(struct old_gpu *g, uint64_t at, const uint32_t *t) {
    const uint32_t now = c->turn % 3; int k = 0; for (; k <= FG_SHADERS; ++k) if (is_shader(at, frames_old_shader[k])) break;
    if (k == FG_SHADERS) {
        const struct gcn_image from = gcn_image(&g->chip, t + 4), to = gcn_image(&g->chip, t + 16); if (g->chip.wrong) { g->wrong = g->chip.wrong; return; } const int own = from.at == (uint64_t)screen[now];
        if (to.at != ours_at(own ? 3 + now : now) || to.width != 3840 || to.height != 2160 || from.width != W || from.height != H || (int)to.ten != c->how.ten || to.as.neo != c->how.neo || (!own && c->between != c->turn)) { g->wrong = "a large picture of something else"; return; }
        const uint32_t bit = own ? 3 + now : now; if (!(c->filled >> bit & 1)) { c->filled |= 1u << bit; for (uint32_t y = 0; y < 2160; ++y) for (uint32_t x = 0; x < 3840; ++x) *gcn_pixel(&to, x, y) = c->how.odd ? 0xff000000u : *gcn_pixel(&from, x / 2, y / 2); }
        if (own) c->large = c->turn; else c->larges = c->turn;
    } else if (k == FG_BETWEEN) {
        const struct gcn_image a = gcn_image(&g->chip, t + 4), b = gcn_image(&g->chip, t + 16), to = gcn_image(&g->chip, t + (((const struct ngs_header *)(const void *)frames_old_shader[k])->table_bytes - 32) / 4); if (g->chip.wrong) { g->wrong = g->chip.wrong; return; }
        if (a.at != (uint64_t)screen[now] || b.at != (uint64_t)screen[(now + 2) % 3] || to.width != W || (!(c->how.want & 2) && to.at != ours_at(now))) { g->wrong = "between other pictures"; return; }
        const uint32_t bit = 8 + now; if (c->how.want & 2 || !(c->filled >> bit & 1)) { c->filled |= 1u << bit; if (!(c->how.want & 2) || !(c->filled >> now & 1)) for (uint32_t y = 0; y < H; ++y) for (uint32_t x = 0; x < W; ++x) *gcn_pixel(&to, x, y) = c->how.odd ? 0xff000000u : *gcn_pixel(&a, x, y); }
        c->between = c->turn;
    } else if (k > FG_SHADERS) g->wrong = "an unknown shader";
}
static void work(struct old_gpu *g, uint64_t at, const uint32_t *t, uint32_t across, uint32_t down) {       /* the small picture for real; of the look only that it is the right one, and where it goes (old_test.c runs them) */
    if (over(g, at, t, across, down)) return;
    if (!c->how.look) { passes(g, at, t); return; }
    for (int i = 0; i < FRAMES_LOOKS; ++i) {
        if (!is_shader(at, frames_old_look[i])) continue;
        const struct gcn_image from = gcn_image(&g->chip, t + 4), to = gcn_image(&g->chip, t + 16), *const small = i ? &from : &to, *const whole = i ? &to : &from; if (g->chip.wrong) { g->wrong = g->chip.wrong; return; }
        if (whole->at != (uint64_t)screen[c->turn % 3] || whole->width != W || whole->height != H || (int)whole->ten != c->how.ten || whole->as.tiled != !c->how.rows || (whole->as.tiled && whole->as.neo != c->how.neo) || small->height != 480 || small->as.tiled || across != (to.width + 7) / 8 || down != (to.height + 7) / 8) { g->wrong = "not this picture"; return; }
        if (!i) { for (uint32_t y = 0; y < 480 && c->smalls < 170; ++y) for (uint32_t x = 0; x < small->width; ++x) *gcn_pixel(small, x, y) = c->how.odd ? 0xff000000u : *gcn_pixel(whole, x * W / small->width, y * H / 480 + 1); ++c->smalls; c->small_turn = c->turn; }
        else { if (i != c->how.look || c->small_turn != c->turn) g->wrong = "another look, or no small picture before it"; ++c->drawn; }
        return;
    }
    g->wrong = "an unknown shader";
}
static uint32_t ends(const uint32_t *w, uint32_t n) { const uint32_t back = c->how.end == 1 ? 64 + 5 : 64; return n >= back && w[n - back] == 0xc03e1000u && w[n - back + 1] == (c->how.end == 1 ? 0x68750778u : 0x68750777u); }
/* with frame generation: ours, then the game's own by a list of its own */
static uint64_t pictures(uint32_t n, void *const *at, const uint32_t *size, void *const *constants, uint32_t h, uint32_t i, uint32_t m, int64_t a) {
    const uint32_t now = c->turn % 3, many = c->joined == 4 ? 6 : 3; const int self = c->how.way == 2; if (h != 5 || (m != 1 && !(self && m == 3)) || a != 0x1122334455667788ll) wrong("a flip that is not as the game's");
    if (!ends(at[n - 1], size[n - 1] / 4)) wrong("the console's place is not at the end"); ++c->total; c->screen_now = (int32_t)i;
    if (c->second) { if (n != 1 || constants || size[0] != 256 || (i != now + 1 && !(many == 6 && i == 13 + now))) wrong("the second change of picture is not the game's own"); if (c->joined == 4 && i == 13 + now && c->large != c->turn) wrong("a large picture that was not made"); c->second = 0; ++c->pairs; ++c->own; return 0x99; }
    const int more = self || n == 3; if (self ? n != 1 || size[0] <= 256 : n != 2 && n != 3) wrong("a strange number of lists");
    if (more) { ++c->more; chip.work = work; chip.flushed = chip.waited = chip.fresh = chip.settled = 0; chip.wrong = chip.chip.wrong = NULL; old_run(&chip, at[n - 1], size[n - 1] / 4); if (chip.wrong) wrong(chip.wrong); else if (!chip.fresh) wrong("shown before it is in memory"); }
    for (uint32_t k = 0; !self && k < size[1] / 4 - (n == 3 ? 0 : 64); ++k) if (((const uint32_t *)at[1])[k] != words[1][k]) wrong("the game's own commands are changed");
    if (i >= 16 - many && i < 19 - many) { if (i != 16 - many + now || !more || m != 1 || (many == 6 ? c->larges : c->between) != c->turn) wrong("ours is not what was made for this picture"); c->second = 1; return 0x99; }
    if (many == 6 && i >= 13) { if (i != 13 + now || c->large != c->turn) wrong("a large picture that was not made"); ++c->alone; } else if (i != now + 1) wrong("another picture than the game's");
    ++c->own; return 0x99;
}
static int32_t pace(int32_t h, int32_t w) { if (h != 5) wrong("a pace for another screen"); if (w < 0 || w > 2) return -5; c->rate = w; return 0; }      /* (a PS4 library knows no more) */
static int32_t status(int32_t h, uint64_t *to) {      /* sometimes ours is still on the screen and the game's own waits */
    memset(to, 0, 64); if (h != 5) wrong("a question about another screen");
    to[0] = c->total; ((int32_t *)to)[13] = c->waiting; ((int32_t *)to)[14] = c->screen_now; return 0;
}
static int32_t pending(int32_t h) { return h == 5 ? c->waiting : -1; }
/* the screen has 60 Hz, or 120 once it was asked for them */
static double period(void) { return !c->configured ? 1e6 / 60 : c->how.vrr ? 18000 : 1e6 / 120; }
static void clock_on(double us) { for (c->us += us; c->us >= c->next; c->next += period()) ++c->refreshed; }
static int32_t refresh(int32_t h) { if (h != 5) wrong("a wait for another screen"); ++c->calls; clock_on(c->next > c->us ? c->next - c->us : 0); return 0; }
static uint64_t since(void) { return (uint64_t)c->us; }
static int32_t refreshes(int32_t h, uint64_t *to) { if (h != 5) wrong("a question about another screen"); to[0] = 1000 + c->refreshed; return 0; }
static int32_t leave(int32_t h, int32_t set) { if (h != 5 || set != (int32_t)c->joined) wrong("another registration is taken back"); ++c->leaves; c->joined = 0; return 0; }
static void line_on(void);
static int32_t rest(uint32_t us) { if (us > (c->how.small ? 1000 : 500)) wrong("a long sleep"); line_on(); if (us == 1000) usleep(us); clock_on(us + 60); if (c->waiting) --c->waiting; return 0; }
static int32_t offered(int32_t h, uint32_t mode, void *x, void *y, void *z) { (void)x; (void)y; (void)z; return h == 5 && mode == 15; }
static int32_t configure(int32_t h, uint32_t mode, void *x, void *y, void *z) { (void)x; (void)y; (void)z; if (h != 5 || mode != 15) wrong("another screen is asked for"); ++c->configured; return 0; }
static uint64_t submit(uint32_t n, void *const *at, const uint32_t *size, void *const *constants, const uint32_t *constant_size, uint32_t h, uint32_t i, uint32_t m, int64_t a) {
    if (c->how.no_give) return 0x80290013;
    if (!c->how.look) return pictures(n, at, size, constants, h, i, m, a);
    if (h != 5 || i != c->turn % 3 + 1 || m != 1 || a != 0x1122334455667788ll || !constants != !c->how.constants || !constant_size != !c->how.constants) wrong("a flip that is not as the game's");
    const uint32_t mine = c->how.empty ? 1 : 2; if (n != mine && n != mine + 1) wrong("a strange number of lists"); if (constants) for (uint32_t k = 0; k < n; ++k) if (constants[k] != (k < mine ? (void *)(uintptr_t)(k + 1) : NULL) || constant_size[k] != (k < mine ? k + 4 : 0)) wrong("the game's constants are mixed up");
    if (c->how.end != 2 && !ends(at[n - 1], size[n - 1] / 4)) wrong("the console's place is not at the end"); int before = 0; for (uint32_t k = 0; k < n; ++k) before += ends(at[k], size[k] / 4) != 0; if (c->how.end != 2 && before != 1) wrong("the console's place is there twice");
    chip.work = work; const int ours = n > mine || (c->how.empty && size[0] != 256); if (ours) ++c->more;
    if (!c->how.slow || !ours) { chip.flushed = chip.waited = chip.fresh = chip.settled = 0; if (ours) { old_run(&chip, at[n - 1], size[n - 1] / 4); if (chip.wrong) wrong(chip.wrong); if (!chip.wrong && !chip.fresh) wrong("shown before it is in memory"); } }
    if (!c->how.empty) for (uint32_t k = 0; k < size[1] / 4 - (ours ? 0 : 64); ++k) if (((const uint32_t *)at[1])[k] != words[1][k]) wrong("the game's own commands are changed"); ++c->seen; return 0x99;
}
static uint64_t workload(uint32_t w, uint32_t n, void *const *at, const uint32_t *size, void *const *k, const uint32_t *ks, uint32_t h, uint32_t i, uint32_t m, int64_t a) { if (w != 77) wrong("another piece of work"); return submit(n, at, size, k, ks, h, i, m, a); }
/* a game that asks for its pictures itself: ours goes to the chip alone, and has to be done before anything is asked for */
static void nothing(struct old_gpu *g, uint64_t at, const uint32_t *t, uint32_t a, uint32_t b) { (void)g; (void)at; (void)t; (void)a; (void)b; }
/* The chip draws one thing after another: a picture of the game's (only once the one before it was shown), a list of ours. Beside the drawing it has queues that wait for nobody */
static struct { const uint32_t *at; uint32_t words, turn, picture; } line[16]; static uint32_t line_first, line_end, flipped; static struct old_gpu side;
static void run_ours(struct old_gpu *g, const uint32_t *at, uint32_t n, uint32_t turn) {
    memset(g->reg, 0, sizeof(g->reg)); g->work = turn == c->turn ? work : nothing; g->flushed = g->waited = g->fresh = g->settled = 0; g->wrong = g->chip.wrong = NULL; old_run(g, at, n); if (g->wrong) wrong(g->wrong); else if (!g->fresh) wrong("shown before it is in memory");
}
static void line_put(const uint32_t *at, uint32_t n, uint32_t turn, uint32_t what) { if (line_end - line_first > 7) { wrong("more and more of ours wait"); return; } line[line_end & 15].at = at; line[line_end & 15].words = n; line[line_end & 15].turn = turn; line[line_end++ & 15].picture = what; }
static void line_on(void) { for (; line_first != line_end; ++line_first) { const uint32_t k = line_first & 15; if (line[k].at) run_ours(&chip, line[k].at, line[k].words, line[k].turn); else if (line[k].picture > flipped + 1) return; } }
enum { RING = FRAMES_ROOM_BYTES * 2 }; static const uint32_t *ring; static volatile uint32_t *ring_read;
static int32_t lane(uint32_t pipe, uint32_t queue, const uint32_t *at, uint32_t size, uint32_t *read) {
    if (pipe > 6 || queue > 7 || (uint64_t)at & 255 || size != RING || (uint64_t)read & 3 || ring) wrong("a strange queue"); if (c->how.no_lane || pipe > 4) return (int32_t)0x80d17000; ring = at; ring_read = read; *read = 0; return 9;       /* (the game has the first two) */
}
static void ding(uint32_t lane, uint32_t next) {
    static uint32_t from; const uint32_t to = next ? next : RING, begun = from; from = next; if (lane != 9 || next >= RING || to != begun + RING / 8 || c->gave == c->turn) wrong("the queue is rung wrongly");
    c->gave = c->turn; ++c->more; if (c->how.stuck && c->more > (uint32_t)c->how.stuck) return;
    side.beside = 1; if (*ring_read != begun) wrong("it was not done with the one before"); run_ours(&side, ring + begun, to - begun, c->turn); *ring_read = next;
}
static uint64_t give(uint32_t n, void *const *at, const uint32_t *size, void *const *constants, const uint32_t *constant_size) {
    if (c->how.no_give) return 0x80290013;
    if (c->how.way != 2 || n != 1 || constants || constant_size || size[0] < 256 || c->gave == c->turn) wrong("a list that is not as it should be");
    c->gave = c->turn; ++c->more; if (c->how.stuck && c->more > (uint32_t)c->how.stuck) return 0;
    line_put(at[0], size[0] / 4, c->turn, 0); line_on(); return 0;
}
static uint64_t video(int32_t h, int32_t i, uint32_t m, int64_t a) {
    const int32_t now = (int32_t)(c->turn % 3), many = c->joined == 4 ? 6 : 3; if (h != 5 || a != 0x1122334455667788ll) wrong("a flip that is not as the game's"); ++c->seen; ++c->total; c->screen_now = i;
    if (c->second) { if (m != 1 || (i != now + 1 && !(many == 6 && i == 13 + now))) wrong("the second change of picture is not the game's own"); if (many == 6 && i == 13 + now && c->large != c->turn) wrong("a large picture that was not made"); c->second = 0; ++c->pairs; ++c->own; return 0x99; }
    if (c->joined && i >= 16 - many && i < 19 - many) { if (c->gave != c->turn || i != 16 - many + now || m != 1 || (many == 6 ? c->larges : c->between) != c->turn) wrong("ours is not what was made for this picture"); c->second = 1; return 0x99; }
    if (many == 6 && i >= 13) { if (i != 13 + now || c->large != c->turn) wrong("a large picture that was not made"); ++c->alone; } else if (i != now + 1) wrong("another picture than the game's");
    if (m != 3) wrong("a picture asked for in another way than the game's"); ++c->own; return 0x99;
}
static int32_t buffers(int32_t h, int32_t s, void *const *b, int32_t n, const uint32_t *a) {
    if (!c->how.look && s != 1) {
        const int large = a[3] == 3840; if (h != 5 || s != 16 - n || n != (large ? 6 : 3) || (large ? a[4] != 2160 || a[5] != 3840 : a[3] != W || a[4] != H || a[5] != W) || a[0] != (c->how.ten ? 0x88060000u : 0x80000000u) || c->joined) wrong("a strange registration of ours");
        if (large && c->how.refuse) return -5;
        for (int i = 0; i < n; ++i) slots[16 + i] = (uint64_t)b[i];
        c->joined = large ? 4 : 5; return (int32_t)c->joined;
    }
    if (h != 5 || s != 1 || b[2] != screen[2] || n != 3 || a[3] != W) wrong("a registration that is not as the game's"); ++c->registers; return 3; }
static int64_t memory_size(void) { return 1ll << 33; }
static int32_t memory_free(int64_t from, int64_t to, uint64_t align, int64_t *at, uint64_t *size) { (void)from; (void)to; (void)align; *at = 0; *size = c->how.alone ? 960 << 10 : c->how.look ? c->how.few ? 9 << 20 : 16 << 20 : c->how.few ? 40 << 20 : c->how.tight ? 160 << 20 : 512 << 20; return 0; }
static int32_t memory_take(int64_t from, int64_t to, uint64_t size, uint64_t align, int32_t type, int64_t *at) { if (from || to != 1ll << 33 || (c->how.look ? size != FRAMES_CRT_BYTES || type : type ? type != 3 || size & 0xffff : size != FRAMES_HEAD) || align != 0x20000) wrong("strange memory"); *at = 0x4000000; return 0; }
static int32_t memory_map(void **at, uint64_t size, int32_t lock, int32_t flags, int64_t from, uint64_t align) {
    if (!*at && !c->how.look) { void *const q = mmap(NULL, size + 0x10000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); if (q == MAP_FAILED) return -6; *at = (void *)(((uint64_t)q + 0xffff) & ~0xffffull); return 0; }
    if ((*at != (void *)0x280000000ull && !(c->how.elsewhere == 2 && *at == (void *)0x200000000ull)) || lock != 0x33 || flags || from != 0x4000000 || align != 0x20000) wrong("strange place"); void *const p = mmap((void *)(c->how.elsewhere == 2 ? 0x4200000000ull : c->how.elsewhere ? 0x340000000ull : 0x2a0000000ull), size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0); if (p == MAP_FAILED) return -6; *at = p; return 0; }
static int32_t more_memory(void **at, uint64_t size, int32_t may, int32_t flags) {
    if (c->how.alone) { if (*at != (void *)0x280000000ull || size != FRAMES_HEAD + 0x10000 || may != 0x33 || flags || c->how.alone != 1) wrong("strange other memory for the panel"); void *const q = mmap((void *)0x290004000ull, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0); if (q == MAP_FAILED) return -12; *at = q; return 0; }
    if (*at || size != HOOK_ASK_BYTES || may != 3 || flags || !(c->how.small || c->how.guard)) wrong("strange other memory"); if (c->how.small == 2 || c->how.guard == 4) return -12; void *const p = mmap(NULL, size + 0x4000, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); *at = (void *)(((uint64_t)p + 0x3fff) & ~0x3fffull); c->room = (uint64_t)*at; return 0; }
static int32_t more_left(uint64_t *to) { *to = c->how.alone == 1 ? 2 << 20 : 300 << 10; return 0; }
static int neo_mode(void) { return c->how.says == 2 ? !c->how.neo : c->how.neo; }

int kernel_dynlib_handle(pid_t p, const char *l, uint32_t *h) { (void)p; static const char *const n[] = { "libkernel.sprx", "libSceGnmDriver.sprx", "libSceVideoOut.sprx" }; for (uint32_t i = 0; i < 3; ++i) if (!strcmp(l, n[i]) && !(i == 1 && c->how.renamed)) { *h = i + 1; return 0; } return -1; }
intptr_t kernel_dynlib_dlsym(pid_t p, uint32_t h, const char *n) {
    static const struct { uint32_t h; const char *n; void *f; } t[] = { { 2, "sceGnmSubmitAndFlipCommandBuffers", submit }, { 2, "sceGnmSubmitCommandBuffers", give }, { 2, "sceGnmMapComputeQueue", lane }, { 2, "sceGnmDingDong", ding }, { 1, "sceKernelMapFlexibleMemory", more_memory }, { 1, "sceKernelAvailableFlexibleMemorySize", more_left }, { 2, "sceGnmSubmitAndFlipCommandBuffersForWorkload", workload }, { 3, "sceVideoOutSubmitFlip", video }, { 3, "sceVideoOutRegisterBuffers", buffers }, { 1, "sceKernelGetDirectMemorySize", memory_size },
        { 1, "sceKernelAvailableDirectMemorySize", memory_free }, { 1, "sceKernelAllocateDirectMemory", memory_take }, { 1, "sceKernelMapDirectMemory", memory_map }, { 1, "sceKernelIsNeoMode", neo_mode }, { 3, "sceVideoOutSetFlipRate", pace }, { 3, "sceVideoOutGetFlipStatus", status }, { 3, "sceVideoOutIsFlipPending", pending }, { 3, "sceVideoOutWaitVblank", refresh }, { 3, "sceVideoOutGetVblankStatus", refreshes }, { 3, "sceVideoOutUnregisterBuffers", leave }, { 1, "sceKernelUsleep", rest }, { 1, "sceKernelGetProcessTime", since }, { 3, "sceVideoOutIsOutputSupported", offered }, { 3, "sceVideoOutConfigureOutput", configure } };
    (void)p; for (size_t i = 0; i < sizeof(t) / sizeof(t[0]); ++i) if (t[i].h == h && !strcmp(n, t[i].n)) return (c->how.says == 1 && t[i].f == (void *)neo_mode) || (!c->how.hz && (t[i].f == (void *)offered || t[i].f == (void *)configure)) ? 0 : (intptr_t)t[i].f;
    return 0;
}
static int is_it(pid_t p, uint64_t at, const char *n) { return at && (uint64_t)kernel_dynlib_dlsym(p, 2, n) == at ? 2 : 0; }
static uint64_t where_is(pid_t p, const char *n) { return (uint64_t)kernel_dynlib_dlsym(p, 2, n); }
static int memory(pid_t p) { char path[64]; snprintf(path, sizeof(path), "/proc/%d/mem", (int)p); return open(path, O_RDWR); }
static int dead_at, writes;
int mdbg_copyout(pid_t, intptr_t, void *, size_t); int mdbg_copyout(pid_t p, intptr_t a, void *to, size_t n) { return kernel_proc_copyout(p, a, to, n); }
int kernel_mprotect(pid_t p, intptr_t a, size_t n, int may) { (void)p; return c->room && (uint64_t)a == c->room && n == HOOK_ASK_BYTES && may == 7 ? 0 : -1; }
static int halves;                                  /* a look in two halves, with time between them: what it reads last is newer */
int kernel_proc_copyout(pid_t p, intptr_t a, void *to, size_t n) { const int f = memory(p); ssize_t k; if (halves && n > 48 && n < 128) { k = f < 0 ? -1 : pread(f, to, 48, a); usleep(300); if (k == 48) k += pread(f, (char *)to + 48, n - 48, a + 48); } else k = f < 0 ? -1 : pread(f, to, n, a); if (f >= 0) close(f); return k == (ssize_t)n ? 0 : -1; }
int kernel_proc_copyin(pid_t p, const void *from, intptr_t a, size_t n) { if (++writes == dead_at) return -1; if ((uint64_t)a >> 32 == 2 || (uint64_t)a >> 32 == 3) torn = 1; const int f = memory(p); const ssize_t k = f < 0 ? -1 : pwrite(f, from, n, a); if (f >= 0) close(f); return k == (ssize_t)n ? 0 : -1; }
int raw_get(pid_t p, uint64_t a, void *to, size_t n) { (void)p; (void)a; (void)to; (void)n; torn = 1; return -1; }
int raw_put(pid_t p, uint64_t a, const void *from, size_t n) { (void)p; (void)a; (void)from; (void)n; torn = 1; return -1; }
int kernel_get_vmem_protection(pid_t p, intptr_t a, size_t n) { (void)p; (void)n; return c->room && (uint64_t)a >= c->room && (uint64_t)a < c->room + HOOK_ASK_BYTES ? 7 : a >= (intptr_t)code && a < (intptr_t)code + PAGE ? 5 : 3; }

static uint64_t first_call(uint64_t a, uint64_t b, uint64_t k, uint64_t d, uint64_t e, uint64_t f) { if (a != 1 || b != 2 || k != 3 || d != 4 || e != 5 || f != 6) wrong("its first call came through otherwise"); ++c->firsts; return 0x77; }
static void game(void) {
    if (c->how.guard) { while (!c->comes) usleep(50); typedef uint64_t (*f_fn)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t); for (int i = 0; i < 2; ++i) if (((f_fn)((volatile uint64_t *)slots)[40])(1, 2, 3, 4, 5, 6) != 0x77) wrong("its first call was answered wrongly"); c->began = 1; }
    typedef uint64_t (*s_fn)(uint64_t, void *const *, const uint32_t *, void *const *, const uint32_t *, uint64_t, uint64_t, uint64_t, uint64_t); typedef uint64_t (*w_fn)(uint64_t, uint64_t, void *const *, const uint32_t *, void *const *, const uint32_t *, uint64_t, uint64_t, uint64_t, uint64_t); typedef uint64_t (*v_fn)(uint64_t, uint64_t, uint64_t, uint64_t); typedef int32_t (*b_fn)(int, int, void *const *, int, const uint32_t *);
    volatile uint64_t *const at = slots; const uint32_t about[10] = { c->how.format ? 0x12345678u : c->how.ten ? 0x88060000u : 0x80000000u, (uint32_t)c->how.rows, 0, W, H, W };
    for (uint32_t i = 0; i < 3; ++i) { const struct gcn_image im = picture(i); for (uint32_t y = 0; y < H; ++y) for (uint32_t x = 0; x < W; ++x) *gcn_pixel(&im, x, y) = shade(x, y, i); }
    const uint32_t n = 1000; for (uint32_t i = 0; i < n; ++i) words[1][i] = 0x80000000u;       /* a list: something, then the console's place, then perhaps some settings */
    const uint32_t behind = c->how.end == 1 ? 5 : 0, place = c->how.empty ? 0 : n - 64 - behind; if (c->how.end != 2) { words[1][place] = 0xc03e1000u; words[1][place + 1] = c->how.end == 1 ? 0x68750778u : 0x68750777u; } if (behind) { words[1][n - 5] = 0xc0017900u; words[1][n - 4] = 0x242; words[1][n - 3] = 4; words[1][n - 2] = 0xc0002f00u; words[1][n - 1] = 1; }
    void *const lists[2] = { words[0], words[1] }, *const constants[2] = { (void *)1, (void *)2 }; const uint32_t sizes[2] = { 64, n * 4 }, constant_sizes[2] = { 4, 5 }, tail[1] = { 256 }; void *const only[1] = { words[1] };
    for (uint32_t t = 0;;) {
        while (c->turn == t) usleep(20);
        t = c->turn; if (t == 1 || (c->how.anew && t == (uint32_t)c->how.anew)) if (((b_fn)at[3])(5, 1, (void *const *)screen, 3, about) != 3) wrong("the game was told no");
        line_on(); if (c->how.lags) { if (t == 1) line_put(NULL, 0, 0, 1); line_put(NULL, 0, 0, t + 1); }
        const uint64_t arg = 0x1122334455667788ull, i = t % 3 + 1; void *const *const k = c->how.constants ? constants : NULL; const uint32_t *const ks = c->how.constants ? constant_sizes : NULL; uint64_t said;
        if (c->how.empty) said = ((s_fn)at[0])(1, only, tail, k, ks, 5, i, 1, arg); else said = c->how.way == 0 ? ((s_fn)at[0])(2, lists, sizes, k, ks, 5, i, 1, arg) : c->how.way == 1 ? ((w_fn)at[1])(77, 2, lists, sizes, k, ks, 5, i, 1, arg) : ((v_fn)at[2])(5, i, 3, arg);
        flipped = t; if (said != 0x99) wrong("the game's flip was answered wrongly");
        if (c->how.want && (t == 1 || (c->how.falls && t == (uint32_t)c->how.falls))) ((v_fn)at[4])(5, (uint64_t)(c->how.falls > (int)t ? 0 : c->how.wish), 0, 0);
        if (c->how.want) { uint64_t n[8]; const uint32_t was = c->calls; ((v_fn)at[8])(5, 0, 0, 0); c->waits = c->calls - was; if (c->waits != 1 && c->waits != 2) wrong("a strange wait"); ((v_fn)at[9])(5, (uint64_t)n, 0, 0);
            const double told_of = (double)n[0], there_were = 1000 + c->us * 60e-6; if (n[0] < c->counted || told_of - there_were > 4 || told_of - there_were < -4) wrong("a refresh is not a sixtieth of a second for the game"); c->counted = (uint32_t)n[0]; }        /* it waits for a refresh and counts them: to it the screen has 60 Hz, whatever it has */        /* it waits for a refresh and counts them: on a screen of 120 Hz each of its own is two */
        if (!c->how.look) {                         /* it asks how far the screen is: it must not see ours */
            uint64_t about[32];
            if (c->second) wrong("ours was shown, and nothing of the game's after it");
            for (int early = 0; early < 2; ++early) {    /* early: the last one still waits, and what was before it is on the screen */
                const int32_t shown_now = c->screen_now, many = c->joined == 4 ? 6 : 3; const int pair = c->pairs && c->between == c->turn && c->joined && c->own != c->alone + c->total; if (early && (!pair || c->total == c->own)) break;
                if (early) { c->waiting = 1; --c->total; c->screen_now = 16 - many + (int32_t)(t % 3); if (!(c->joined == 4 ? c->larges == t : c->between == t) || c->looked != c->pairs - 1) { c->waiting = 0; ++c->total; c->screen_now = shown_now; break; } }
                if (((v_fn)at[5])(5, (uint64_t)about, 0, 0) || ((int32_t *)about)[14] != (int32_t)i || ((int32_t *)about)[13] || about[0] != c->own) wrong(early ? "the game sees ours while its own waits" : "the game sees ours");
                if (((v_fn)at[6])(5, 0, 0, 0)) wrong("the game sees more waiting than its own");
                if (early) { c->waiting = 0; ++c->total; c->screen_now = shown_now; }
            }
            c->looked = c->pairs;
        }
        if (t % 256 == 0) { c->slept_for = (uint32_t)(c->us - c->turned_at) / 256; c->turned_at = c->us; }      /* how long a picture stays */
        c->done = t;
    }
}
static int bad; static void check(int ok, const char *what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
static char told[16384]; static void say(const char *text) { if (strlen(told) + strlen(text) + 2 < sizeof(told)) { strcat(told, text); strcat(told, "\n"); } }
static int ended; static const char *known;
static void play(const char *name, struct how how, uint32_t turns) {
    { const char *const only = getenv("ONLY"); if (only && !strstr(name, only)) { memset(c, 0, sizeof(*c)); told[0] = 0; dead_at = 0; return; } }      /* (one of them by itself, while it is worked on: the others say nothing then) */
    memset(c, 0, sizeof(*c)); c->how = how; W = how.odd_rows ? 1600 : 1920; H = how.odd_rows ? 900 : 1080; told[0] = 0; ended = 0; torn = 0; const pid_t p = fork(); if (!p) game();
    struct hook_place at = { HOOK_OLD, { { (uint64_t)&slots[0] }, { (uint64_t)&slots[1] }, { (uint64_t)&slots[2] }, { (uint64_t)&slots[3] }, { how.want ? (uint64_t)&slots[4] : 0 }, { how.want ? (uint64_t)&slots[5] : 0 }, { how.want ? (uint64_t)&slots[8] : 0 }, { how.want ? (uint64_t)&slots[9] : 0 }, { 0 }, { 0 }, { 0 }, { 0 }, { how.want ? (uint64_t)&slots[6] : 0 } }, 0, 0, { { (uint64_t)code + 0x40, 0x3f00 } }, { { (uint64_t)data + 0x40, 0x3000 } }, { { 0, 0 } }, how.alone != 0, (uint32_t)how.want, 0, 0, { 0 } }; int detail; uint64_t where = 0;
    if (dead_at) {                                  /* every write fails once: the pointers are the console's own again */
        int total = 0, fine = 1; uint64_t now[4]; for (; dead_at < 30; ++dead_at) { writes = 0; if (hook_enter(p, &at, &where, &detail) == HOOK_IN) break; ++total; fine &= kernel_proc_copyout(p, (intptr_t)slots, now, 32) == 0 && !memcmp(now, slots, 32); const unsigned char none[0x3000] = { 0 }; const int m = memory(p); fine &= pwrite(m, none, 0x3000, (off_t)at.code[0].at) > 0 && pwrite(m, none, 0x3000, (off_t)at.data[0].at) > 0; close(m); }
        dead_at = 0; check(fine && total >= 6, "a PS4 game: whatever stops the way in, all its pointers are its own again"); if (hook_enter(p, &at, &where, &detail) != HOOK_FUNCTIONS) wrong("it goes in twice");
    } else if (how.guard) {                         /* the guard at its first call: 1 it waits there and gives room, 2 ours is in before it comes, 3 nobody lets it go, 4 it gets no room */
        uint64_t guard = 0, room = 0, now = 0; int e = HOOK_IN; const uint64_t slot = (uint64_t)&slots[40], own = (uint64_t)first_call; if (how.guard == 1 || how.guard == 4) at.code[0].size = 0x1400, at.data[0].size = 0x480;
        if (hook_guard(p, &at, how.guard == 3 ? 100 : 3000, &guard, &detail) != HOOK_IN) wrong("no guard"); if (hook_guard_set(p, guard, slot, own + 1) != -1 || hook_guard_set(p, guard, slot, own)) wrong("the guard was not set"); if (hook_guard_at(p, guard) != GUARD_WAITS_FOR_IT || hook_guard_room(p, guard, &room)) wrong("it is not there yet");
        if (how.guard == 2) { e = hook_enter(p, &at, &where, &detail); if (hook_guard_go(p, guard, slot)) wrong("it was not let go"); }
        c->comes = 1; for (int k = 0; k < 2000 && hook_guard_at(p, guard) != (how.guard == 2 ? GUARD_OPEN : GUARD_HOLDS) && !c->began; ++k) usleep(500);
        if (how.guard == 1 || how.guard == 4) {
            usleep(20000); if (c->began || c->firsts) wrong("it did not wait"); e = hook_enter(p, &at, &where, &detail); if (e != HOOK_CODE && e != HOOK_DATA) wrong("it had room"); halves = 1; const int got = hook_guard_room(p, guard, &room); halves = 0; if (got != (how.guard == 1)) wrong("room, or none");
            if (got) { at.code[0] = (struct hook_room){ room, 0x4000 }; at.data[0] = (struct hook_room){ room + 0x4000, 0x4000 }; e = hook_enter(p, &at, &where, &detail); } if (hook_guard_go(p, guard, slot)) wrong("it was not let go");
        }
        for (int k = 0; k < 4000 && !c->began; ++k) usleep(500);
        if (!c->began || c->firsts != 2) wrong("it did not go on");
        if (how.guard == 3) { if (hook_guard_at(p, guard) != GUARD_LEFT || hook_guard_go(p, guard, slot)) wrong("it did not go on by itself"); }
        if (how.guard != 1) { unsigned char b[0x3f00]; hook_guard_clean(p, guard); kernel_proc_copyout(p, (intptr_t)at.code[0].at, b, at.code[0].size); if (how.guard > 2) for (size_t k = 0; k < at.code[0].size; ++k) if (b[k]) { wrong("the guard was left behind"); break; } if (how.guard == 3) e = hook_enter(p, &at, &where, &detail); }
        if (kernel_proc_copyout(p, (intptr_t)slot, &now, 8) || now != own) wrong("its pointer is not its own again");
        if (how.guard == 4) { kill(p, SIGKILL); waitpid(p, NULL, 0); ended = 1; return; }
        if (e != HOOK_IN) wrong("it did not go in");
    } else if (how.small) {                         /* the way in when the code has too little room: Watch Dogs has 5 KB, and 1 KB for the notes */
        uint64_t asker = 0, room = 0; int k = 0; at.code[0].size = 0x1400; at.data[0].size = 0x480; if (hook_enter(p, &at, &where, &detail) != HOOK_CODE || hook_ask(p, &at, &asker, &detail) != HOOK_IN || hook_asked(p, &at, asker, &room)) wrong("it was not asked for room");
        c->turn = 1; for (; k < 2000 && !(detail = hook_asked(p, &at, asker, &room)); ++k) usleep(500);
        if (detail == 1) { if (c->registers) wrong("it did not wait"); at.code[0] = (struct hook_room){ room, 0x4000 }; at.data[0] = (struct hook_room){ room + 0x4000, 0x4000 }; if (hook_enter(p, &at, &where, &detail) != HOOK_IN) wrong("it did not go in there"); }
        else if (how.small != 2) wrong("it got no room");
        if (hook_go(p, &at, asker)) wrong("it was not let go"); for (k = 0; k < 2000 && c->done != 1; ++k) usleep(500); if (c->done != 1 || c->registers != 1) wrong("it did not go on"); if (how.small == 2) { kill(p, SIGKILL); waitpid(p, NULL, 0); ended = 1; return; }
    } else { const int e = hook_enter(p, &at, &where, &detail); if (e != HOOK_IN) { printf("     %s: step %d %x\n", name, e, (unsigned)detail); wrong("it did not go in"); } }
    torn = 0; director_begin(p, where, how.look, say); director_panel(how.panel); director_known(known);
    for (uint32_t i = 0; i < turns && !c->wrong; ++i) {
        ++c->turn; int k = 0; for (; k < 250000 && c->done != c->turn; ++k) usleep(20);
        if (c->done != c->turn) { wrong("the game stands still"); break; }
        for (int n = 0,
            steps = how.falls && i >= (uint32_t)how.falls && (!how.rises || i < (uint32_t)how.rises || c->between == c->turn) ? how.crawls ? 8 : 4 : 2; /* (a screen of 60 Hz takes no more, with ours in between) */
             n < steps && !ended; ++n) if (!director_step(8)) ended = 1;
    }
    kill(p, SIGKILL); waitpid(p, NULL, 0); if (c->wrong) printf("     %s: %s\n%s", name, c->what, told);
}
static int plain(const char *why) { const int ok = !c->wrong && !c->drawn && ended && !torn && strstr(told, why); if (!ok) printf("     (%s) drawn %u ended %d\n%s", why, c->drawn, ended, told); return ok; }
static int shown(void) { const int ok = !c->wrong && !ended && !torn && c->drawn > 100 && strstr(told, "costs"); if (!ok) printf("     drawn %u, small %u, more %u, ended %d\n%s", c->drawn, c->smalls, c->more, ended, told); return ok; }
int main(void) {
    int ok;
    const int f = MAP_PRIVATE | MAP_ANONYMOUS, rw = PROT_READ | PROT_WRITE; c = mmap(NULL, sizeof(*c), rw, MAP_SHARED | MAP_ANONYMOUS, -1, 0); setvbuf(stdout, NULL, _IOLBF, 0);
    unsigned char *const all = mmap(NULL, 5 * PAGE, rw, f, -1, 0); code = (unsigned char *)(((uintptr_t)all + PAGE - 1) & ~(uintptr_t)(PAGE - 1)); data = code + PAGE; slots = (uint64_t *)(void *)(code + 2 * PAGE);
    for (int i = 0; i < 2; ++i) words[i] = mmap(NULL, PAGE, rw, f, -1, 0); for (int i = 0; i < 3; ++i) screen[i] = mmap((void *)(0x300000000ull + (uint64_t)i * 0x1000000), BYTES, rw, f | MAP_FIXED_NOREPLACE, -1, 0);
    slots[0] = (uint64_t)submit; slots[1] = (uint64_t)workload; slots[2] = (uint64_t)video; slots[3] = (uint64_t)buffers; slots[4] = (uint64_t)pace; slots[5] = (uint64_t)status; slots[6] = (uint64_t)pending; slots[8] = (uint64_t)refresh; slots[9] = (uint64_t)refreshes; slots[40] = (uint64_t)first_call; mprotect(code, PAGE, PROT_READ | PROT_EXEC);
    dead_at = 1; play("as it should be", (struct how){ .look = 2 }, 1500); check(shown() && c->registers == 1, "CRT-Lottes in a PS4 game: one list more, in front of the console's place; every picture drawn anew");
    play("Pro", (struct how){ .look = 1, .neo = 1, .way = 1, .ten = 1, .constants = 1 }, 1500); check(shown() && strstr(told, "PS4 Pro ("), "the same as a PS4 Pro lays its pictures out, 10 bits a colour, and by the other call");
    play("trailing", (struct how){ .look = 5, .end = 1, .says = 1 }, 1500); check(shown(), "a game that puts settings behind the console's place");
    play("empty", (struct how){ .look = 3, .empty = 1 }, 1500); check(shown(), "a last list with nothing but the console's place in it");
    play("rows", (struct how){ .look = 4, .rows = 1, .anew = 900 }, 2200); check(shown() && c->registers == 2 && strstr(told, "anew"), "pictures row by row; and the game sets them up anew");
    play("other end", (struct how){ .look = 1, .end = 2 }, 2500); check(plain("was not found") && !c->more, "commands that end in a way that is not known: the game's own go through as they are, and the log has them");
    play("video", (struct how){ .look = 1, .way = 2 }, 1500); check(shown(), "a game that asks for its pictures itself (The Order: 1886): our work goes as a list of its own");
    play("with a panel", (struct how){ .look = 2, .panel = 1 }, 1500); check(shown() && c->panels > 100, "an old screen with the small panel");
    play("console says otherwise", (struct how){ .look = 1, .says = 2 }, 1200); check(shown() && strstr(told, "says otherwise"), "the pictures lie otherwise than the console says (SEGA Mega Drive Classics): looked at again, then what is seen counts");
    play("flat", (struct how){ .look = 1, .flat = 1 }, 1500); if (!strstr(told, "shown by") || c->more || c->wrong) { check(0, "a picture that tells nothing"); printf("%s", told); } else check(1, "a picture that tells nothing: it waits");
    play("small one wrong", (struct how){ .look = 1, .odd = 1 }, 13000); check(plain("not the game's"), "a small picture that is not the game's: nothing is drawn");
    play("format", (struct how){ .look = 1, .format = 1 }, 400); check(plain("another kind"), "a format it does not know"); play("few", (struct how){ .look = 1, .few = 1 }, 400); check(plain("too little memory"), "a game that needs its memory keeps it"); play("elsewhere", (struct how){ .look = 1, .elsewhere = 1 }, 1500); check(shown(), "memory in another 4 GiB (Watch Dogs has none left in the third)"); play("far away", (struct how){ .look = 1, .elsewhere = 2 }, 600); check(!c->wrong && !c->drawn && ended, "memory in a place the shaders cannot use");
    play("slow", (struct how){ .look = 1, .slow = 1 }, 5000); check(plain("keep up") && c->more <= 8, "a chip that does not answer: no more work is given to it");
#define SAID(what) (strstr(told, what) != NULL)
#define FINE(ok) ((ok) && !c->wrong && !torn ? 1 : (printf("     pairs %u, alone %u, own %u of %u, rate %d, leaves %u, configured %u, ended %d\n%s", c->pairs, c->alone, c->own, c->total, c->rate, c->leaves, c->configured, ended, told), 0))
    play("30 to 60", (struct how){ .want = 1, .falls = 1, .wish = 1 }, 1500); check(FINE(!ended && c->pairs > 200 && !c->rate && SAID("shown from now on")), "frame generation in a PS4 game that makes 30: one of ours before each of its own, and it sees nothing of them");
    play("itself", (struct how){ .want = 1, .falls = 1, .wish = 1, .way = 2 }, 1500); check(FINE(!ended && c->pairs > 200 && !c->rate && SAID("by a queue of their own")), "... also in one that asks for its pictures itself (The Order: 1886)");
    play("itself, large", (struct how){ .want = 3, .falls = 1, .wish = 1, .way = 2, .panel = 1 }, 1500); check(FINE(!ended && c->pairs > 200 && c->joined == 4 && c->panels > c->pairs), "... with large pictures and the small panel");
    play("panel", (struct how){ .want = 1, .falls = 1, .wish = 1, .panel = 1 }, 1500); check(FINE(!ended && c->pairs > 200 && c->panels > c->pairs * 2 - 10), "the small panel over ours and over its own");
    play("panel alone", (struct how){ .want = 1, .panel = 1 }, 1800); check(FINE(!ended && !c->pairs && c->panels > 200), "a game that fills the screen has it, too, though none of ours is shown");
    play("no", (struct how){ .want = 1, .falls = 1, .way = 2, .no_give = 1, .no_lane = 1 }, 1500); check(FINE(ended && !c->pairs && c->own > 1000 && SAID("did not take our commands")), "a console that says no to our list: the game's own way, and nothing is lost");
    play("only a screen", (struct how){ .look = -1, .want = OLD_SCREEN | OLD_ONLY, .hz = 1 }, 1500); check(FINE(!ended && !c->more && c->configured == 1 && c->rate == 1 && c->waits == 2 && SAID("after 5 s")), "a PS4 game with nothing chosen: a screen of 120 Hz, and each of its pictures for two refreshes");
    play("only a screen, 30", (struct how){ .look = -1, .want = OLD_SCREEN | OLD_ONLY, .hz = 1, .falls = 1, .wish = 1, .way = 2 }, 1200); check(FINE(!ended && !c->more && c->configured == 1 && c->rate == 1 && c->slept_for > 33200 && c->slept_for < 33500), "... and for four if it wants 30");
    play("only a screen, 30, VRR", (struct how){ .look = -1, .want = OLD_SCREEN | OLD_ONLY, .hz = 1, .falls = 1, .wish = 1, .way = 2, .vrr = 1 }, 1200); check(FINE(!ended && c->configured == 1 && c->waits == 1 && c->slept_for > 33200 && c->slept_for < 33500), "... also when a refresh lasts as long as it is waited for: 30 stay 30, not 14");
    play("CRT at 120", (struct how){ .look = 1, .want = OLD_SCREEN, .hz = 1 }, 1800); check(FINE(!ended && c->drawn > 100 && c->configured == 1 && c->rate == 1), "an old screen in a PS4 game, on a screen of 120 Hz");
    play("no room, 120 all the same", (struct how){ .want = 1 | OLD_SCREEN, .hz = 1, .few = 1 }, 1500); check(FINE(!ended && !c->more && c->configured == 1 && SAID("too little memory")), "a game that leaves no memory has the screen of 120 Hz all the same");
    play("little room", (struct how){ .want = 1, .falls = 1, .wish = 1, .way = 2, .small = 1 }, 1500); check(FINE(!ended && c->pairs > 200 && c->registers == 1), "a game whose code has room for a few lines only (Watch Dogs): they get memory for the rest, before its pictures are there");
    play("no room at all", (struct how){ .want = 1, .small = 2 }, 1); check(ended && !c->wrong && c->registers == 1 && c->own == 1, "... and if it gets none, it goes on as if nothing had been");
    { static const char *const what[] = { "the guard at a game's first call: it waits there, gives room for ours, and begins once that is in", "... ours was in before it came: it notices nothing", "... nobody lets it go: it goes on by itself, and its room is as it was", "... and with no room to be had, it begins as if nothing had been" };
      for (int k = 1; k < 5; ++k) { play("the guard", (struct how){ .want = 1, .falls = 1, .wish = 1, .way = 2, .guard = k }, k == 4 ? 1 : 1500); check(k == 4 ? ended && !c->wrong : FINE(!ended && c->pairs > 200 && c->registers == 1 && c->firsts == 2), what[k - 1]); } }
    play("the chip stops", (struct how){ .want = 1, .falls = 1, .wish = 1, .way = 2, .stuck = 400, .no_lane = 1 }, 1500); check(FINE(ended && c->more < 412 && c->own > 1400 && SAID("not done with ours in time") && SAID("works given, the last to stage")), "a chip that is not done with ours: three times in either way, then the game goes on alone");
    { char was[64]; play("learn", (struct how){ .want = 1, .falls = 1, .wish = 1 }, 1200); const char *const t = director_learned(); ok = t != NULL; snprintf(was, sizeof(was), "%s", t ? t : ""); known = was; play("known", (struct how){ .want = 1, .falls = 1, .wish = 1 }, 700); known = NULL;
        check(FINE(ok && !ended && c->pairs > 100 && SAID("known from the last time") && !SAID("looks")), "the next time it is known how its pictures lie"); }
    play("it lags", (struct how){ .want = 1, .falls = 1, .wish = 1, .way = 2, .lags = 1 }, 1500); check(FINE(!ended && c->pairs > 200 && c->more > 900 && SAID("by a queue of their own")), "the next picture is with the chip already, and waits for this one (The Order): ours are made beside the drawing");
    play("it lags, no queue", (struct how){ .want = 1, .falls = 1, .wish = 1, .way = 2, .lags = 1, .no_lane = 1 }, 1500); check(FINE(ended && !c->pairs && c->own > 1400 && SAID("not done with ours in time")), "... without such a queue nobody would get on: three times, then the game goes on alone");
    play("no queue", (struct how){ .want = 1, .falls = 1, .wish = 1, .way = 2, .no_lane = 1 }, 1500); check(FINE(!ended && c->pairs > 200), "no such queue, and nothing waits: lists of our own");
    play("the queue stops", (struct how){ .want = 1, .falls = 1, .wish = 1, .way = 2, .stuck = 400 }, 1500); check(FINE(ended && c->more < 412 && c->own > 1400 && SAID("not done with ours in time")), "the queue stands still: three times, then the game goes on alone");
    for (int k = 0; k < 4; ++k) { play("the panel alone", (struct how){ .want = 1 | OLD_SCREEN, .alone = 1 + (k & 1), .panel = 1, .hz = 1, .odd_rows = k < 2, .way = k == 3 ? 2 : 0, .lags = k == 3, .wish = k == 3, .falls = k == 3 }, 1500); check(FINE(!ended && !c->pairs && c->panels > 100 && c->configured == 1 && c->joined == 0 && SAID("The panel alone")), k == 3 ? "... and in a game whose next picture is with the chip already" : k == 2 ? "... and 1920 x 1080" : k ? "... of the graphics memory, when there is none of the other kind" : "960 KiB are left, and 1600 x 900 (Watch Dogs): the panel alone, and a screen of 120 Hz"); }
    play("rows of 1600", (struct how){ .want = 1, .falls = 1, .wish = 1, .odd_rows = 1, .panel = 1 }, 1500); check(FINE(!ended && c->pairs > 200), "pictures of 1600 x 900: their rows take 1664 pixels");
    play("it lags, panel", (struct how){ .want = 3, .falls = 1, .wish = 1, .way = 2, .lags = 1, .panel = 1 }, 1500); check(FINE(!ended && c->pairs > 200 && c->joined == 4), "... with large pictures and the panel");
    play("it crawls", (struct how){ .want = 1, .falls = 1, .wish = 1, .crawls = 1 }, 900); check(FINE(!ended && !c->pairs && SAID("too few for pictures in between")), "a game that makes 16: its own pictures alone (Another World)");
    hook_finds(is_it, where_is); play("renamed", (struct how){ .want = 1, .falls = 1, .wish = 1, .way = 2, .renamed = 1 }, 1500); check(FINE(!ended && c->pairs > 200 && SAID("by a queue of their own")), "a console whose library has another name than ever before: found by what is in it"); hook_finds(NULL, NULL);
    play("60", (struct how){ .want = 1 }, 1800); check(FINE(!ended && !c->pairs && c->waits == 1 && SAID("ours are shown when it does not")), "one that makes 60 on a screen of 60 Hz: nothing is shown, it is only watched");
    play("60, then 30", (struct how){ .want = 1, .falls = 1200, .wish = 1, .way = 1, .neo = 1, .ten = 1, .constants = 1 }, 2200); check(FINE(!ended && c->pairs > 300 && SAID("ours are shown\n")), "... and when it falls to 30, ours are there");
    play("30, then 60", (struct how){ .want = 1, .falls = 1, .rises = 1200 }, 3600); check(FINE(!ended && c->pairs > 200 && SAID("the game makes 6")), "a game that was only slow for a while gets its 60 back");
    play("120 Hz", (struct how){ .want = 1, .hz = 1 }, 1800); check(FINE(!ended && c->pairs > 300 && c->configured == 1 && !c->rate && c->waits == 2), "a console that offers a PS4 game 120 Hz: from 60 to 120");
    play("large", (struct how){ .want = 2 }, 1500); check(FINE(!ended && !c->pairs && c->alone > 200 && SAID("accepted")), "large pictures alone: the game's own, made as large as the screen");
    play("large and 30", (struct how){ .want = 3, .falls = 1, .wish = 1, .neo = 1 }, 1500); check(FINE(!ended && c->pairs > 200 && c->joined == 4), "both: ours and the game's own, all of them large");
    play("large and 60", (struct how){ .want = 3, .end = 1 }, 1800); check(FINE(!ended && !c->pairs && c->alone > 300), "both, with a game that fills the screen: large pictures only");
    play("refused", (struct how){ .want = 3, .refuse = 1, .falls = 1, .wish = 1 }, 1500); check(FINE(!ended && c->pairs > 200 && c->joined == 5 && SAID("refused")), "a console that takes no pictures of 4K here: frame generation all the same");
    play("refused alone", (struct how){ .want = 2, .refuse = 1 }, 500); check(FINE(ended && !c->more), "... and with nothing else wanted the game is left alone");
    play("anew", (struct how){ .want = 3, .falls = 1, .wish = 1, .anew = 900 }, 2400); check(FINE(!ended && c->pairs > 400 && c->leaves == 1 && c->registers == 2), "the game sets its pictures up anew: ours are taken back first, and come again");
    play("little memory", (struct how){ .want = 3, .tight = 1, .falls = 1, .wish = 1 }, 1500); check(FINE(!ended && c->pairs > 200 && c->joined == 5), "no room for large ones: frame generation alone");
    play("no memory", (struct how){ .want = 3, .few = 1 }, 500); check(FINE(ended && !c->more && SAID("too little memory")), "no room at all: the game is left alone");
    play("ours is wrong", (struct how){ .want = 1, .odd = 1, .falls = 1, .wish = 1 }, 13000); check(FINE(ended && !c->pairs && SAID("not like the game's")), "a picture of ours that is not like the game's is never shown");
    return bad != 0;
}
