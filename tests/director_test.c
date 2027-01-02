/* The whole way on this PC: a made-up game in a process of its own shows pictures through helper/hook.c, helper/director.c brings frame
 * generation into it, and a model of the graphics chip and of a 120 Hz screen says what would be seen. Then everything that can go wrong. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <ps5/kernel.h>
#include "../helper/director.h"
#include "../helper/fgng/gpu/ng_gpu.h"
#include "../helper/frames.h"
#include "../helper/hook.h"
#include "gpu_model.h"

enum { PAGE = 0x4000, TILES = 0x1fe0000 };
/* what the console does this time. compressed: 1 in a way that is not known, 2 with the keys as the drawing half lays them, 3 plainly, 4 it is nothing but noise */
struct how { int look, buffers, compressed, taken, few, no_memory, refuse_ours, no120, eight, dark, no_room, slow_gpu, cost, late, odd, elsewhere, again, thirty, own, later60, no_grant, knows, film, loose, already, nags, grid, unread, sends, cut, vast, no_flex, files, resets, stuck, panel, alone, heavy; const char *known; uint64_t format; int other, book, until; };     /* other: nothing may be taken of the graphics memory; 1: the other kind does, 2: the screen shows none from there, 3: there is little of that kind too. With three pictures ours goes into the game's next one (1, 2). book: the game keeps an account of its memory: 1 as it should be, 2 begun anew later, 3 it is something else, 4 and it has no pool as large as that. until: `late` ends there, and comes back after as long, and so on */
static struct shared {
    volatile uint32_t turn, done, wrong, rate, hz, shown, order_bad, uneven, commands, flips_ours, drawn, smalls, made_small, stopped, turned; volatile uint64_t vblank, us; volatile uint32_t registrations, pairs, mine; volatile int64_t line; volatile uint32_t above, configured, early, panels, panels_own, panels_said, calm; volatile float moment; char what[80]; volatile uint64_t used, most, back, room; volatile uint32_t refused; volatile unsigned char on; struct how how;
} *c;
static uint32_t behind; static unsigned char *code, *data; static uint64_t *slots; static uint32_t *screen[4], *dcb;
struct commands { uint32_t *bottom, *top, *up, *down; };
static struct commands list; static struct gpu chip; static uint64_t made_from; static int queued; static uint32_t queue[8]; static uint64_t marks[8], names[16]; static float times[2]; static int listed;
static void wrong(const char *what) { if (!c->wrong) { c->wrong = 1; snprintf(c->what, sizeof(c->what), "%s", what); } }

/* a compressed picture: what lies in memory is no picture, unless it is read with its keys the right way */
#define KEYS 0x290000000ull
static uint32_t hidden(uint64_t at, uint32_t v) { uint32_t h = (uint32_t)(at >> 2) * 2654435761u; h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; return v ^ (h & 0x3fffffffu); }
static int read_right(const uint32_t *e, uint64_t whole) {       /* words 6 and 7 of the picture's description */
    if (c->how.unread) return !e[6] && !e[7] && (e[1] >> 20 & 0x1ff) == (c->how.eight ? 56u : 50u);
    const uint32_t i = (c->turn - behind) % (uint32_t)c->how.buffers; const uint64_t keys = (uint64_t)e[7] << 16 | (uint64_t)(e[6] >> 24) << 8; (void)whole;
    return c->how.compressed != 4 && keys == KEYS + i * 0x40000ull && (e[6] & 0x00ff8000u) == (0x610000u | (c->how.compressed == 2 ? 0x80000u : 0)) && (e[1] >> 20 & 0x1ff) == (c->how.eight ? 56u : 50u);
}
static uint64_t image_of(const uint32_t *e) { return (uint64_t)e[0] << 8 | (uint64_t)(e[1] & 255) << 40; }
static uint32_t shade(uint32_t x, uint32_t y) { const uint32_t r = 200 + x * 600 / 3840, g = 900 - y * 700 / 2160, b = 300 + (x + y) / 12; return c->how.eight ? 0xff000000u | b >> 2 << 16 | g >> 2 << 8 | r >> 2 : 0xc0000000u | b << 20 | g << 10 | r; }
static uint32_t solid(uint32_t v, uint32_t k) { return !c->how.loose ? v : c->how.eight ? (v & 0xffffff) | (k * 2654435761u & 0xff000000u) : (v & 0x3fffffff) | (k * 2654435761u & 0xc0000000u); }      /* (some games leave anything there) */
static int peek(struct gpu *g, const struct job *j);
static int old_screen(struct gpu *g, const struct job *j) {          /* the two passes of an old screen: the small picture for real, of the look only that it is the right one and where it goes */
    if ((c->how.compressed || c->how.unread) && peek(g, j)) { c->made_small = (c->turn - behind); return 1; }
    for (int i = 0; i < FRAMES_LOOKS; ++i) {
        const struct ngs_header *const s = (const void *)frames_look[i]; if (!same_shader((const void *)j->code, frames_look[i], (const void *)j->table)) continue;
        const uint32_t *const from = (const void *)(j->table + ng_shader_binding(s, 1)->offset), *const to = (const void *)(j->table + ng_shader_binding(s, 16)->offset), *const e = i ? from : to, w = ((e[1] >> 30) | (e[2] & 0xfff) << 2) + 1, h = (e[2] >> 14 & 0x3fff) + 1, pitch = (w * 4 + 255) / 256 * 64;
        const uint64_t small = image_of(e), whole = image_of(i ? to : from); if (w != (c->how.look == 5 ? 854u : 1280u) || h != 480 || (whole != (c->how.compressed ? names[(uint32_t)c->how.buffers + (c->turn - behind) % (uint32_t)c->how.buffers] : (uint64_t)screen[(c->turn - behind) % (uint32_t)c->how.buffers])) || (c->how.compressed && (to[6] || to[7]))) { g->wrong = "not this picture"; return 1; }
        if (!i) { for (uint32_t y = 0; y < h && c->smalls < 200; ++y) for (uint32_t x = 0; x < w; ++x) ((uint32_t *)small)[y * pitch + x] = c->how.odd ? 0xc0000000u : *(const uint32_t *)(whole + ng_tiled_offset(3840, x * 3840 / w + 1, y * 2160 / h + 2)); ++c->smalls; c->made_small = (c->turn - behind); }
        else { if (i != c->how.look || c->made_small != (c->turn - behind)) g->wrong = "another look, or no small picture before it"; ++c->drawn; }
        return 1;
    }
    return 0;
}
static int peek(struct gpu *g, const struct job *j) {     /* the small picture of a compressed one */
    const struct ngs_header *const s = (const void *)frames_look[0]; if (!same_shader((const void *)j->code, frames_look[0], (const void *)j->table)) return 0;
    const uint32_t *const from = (const void *)(j->table + ng_shader_binding(s, 1)->offset), *const e = (const void *)(j->table + ng_shader_binding(s, 16)->offset), w = ((e[1] >> 30) | (e[2] & 0xfff) << 2) + 1, h = (e[2] >> 14 & 0x3fff) + 1, pitch = (w * 4 + 255) / 256 * 64; const uint64_t small = image_of(e), whole = image_of(from);
    if ((w != 1280 && (c->how.look != 5 || w != 854)) || h != 480 || whole != (uint64_t)screen[(c->turn - behind) % (uint32_t)c->how.buffers] || (!c->how.unread && !(from[6] >> 21 & 1)) || e[6] || e[7]) { g->wrong = "not this picture"; return 1; }
    const int right = read_right(from, whole);
    for (uint32_t y = 10; y < h; y += 20) for (uint32_t x = 0; x < w; ++x) { const uint32_t v = shade(x * 3, y * 9 / 2); ((uint32_t *)small)[y * pitch + x] = right ? v : hidden(whole + (y * w + x) * 4, v); }
    ++c->smalls; return 1;
}
static uint64_t made_to; static int loan(void) { return (c->how.other == 1 || c->how.other == 2) && c->how.buffers > 2 && !c->how.look && !c->how.compressed; }      /* ours goes into the game's next picture */
static int turns(void) { return c->how.buffers == 3 && !c->how.look && (c->how.cut == 2 || c->how.few == 3); }      /* a game that leaves little: two of ours take turns */
static void note_time(struct gpu *g, const struct job *j, const struct ngs_header *s, uint64_t to) {      /* which of ours, and when between the two */
    const uint32_t *const n = (const void *)(j->table + ng_shader_binding(s, 0)->offset), own = (uint32_t)c->how.buffers, now = (c->turn - behind) % own; const float t = ((const float *)(uintptr_t)(n[0] | (uint64_t)(n[1] & 0xffff) << 32))[12];
    if (loan() ? to == (uint64_t)screen[(now + 1) % own] : turns() ? to == names[own] || to == names[own + 1] : to == names[own + now]) { times[0] = t; made_to = to; } else if (listed == (int)own * 3 && to == names[own * 2 + now]) times[1] = t; else g->wrong = "not one of our pictures";
}
static const char *packs(const void *bytes, size_t size, int keep) {      /* what the helper does with a file for the game */
    static char path[64]; if (path[0]) { unlink(path); path[0] = 0; } if (!keep) return NULL;
    snprintf(path, sizeof(path), "/tmp/pack-%d.bin", (int)getpid()); FILE *const f = fopen(path, "wb"); if (!f || fwrite(bytes, 1, size - (c->how.files == 3 ? 4096 : 0), f) == 0) return NULL; fclose(f); return path;
}
static int32_t k_open(const char *path, int flags, int mode) { if (flags || mode) wrong("a strange way to open"); if (c->how.files == 2) return (int32_t)0x80020002; return open(path, O_RDONLY); }
static int64_t k_read(int f, void *to, uint64_t size) { int64_t all = 0; for (ssize_t n; (uint64_t)all < size && (n = read(f, (char *)to + all, size - (uint64_t)all)) > 0;) all += n; return all; }
static int32_t vblanks(int32_t h, uint64_t *to) { if (h != 5) wrong("a strange question"); to[0] = c->vblank; return 0; }
static int32_t resolution(int32_t h, uint32_t *to) { if (h != 5) wrong("a strange question"); to[0] = 3840; to[1] = 2160; to[4] = c->hz == 120 ? 13 : 3; to[5] = 0; return 0; }
static int32_t k_close(int f) { return close(f); }
static int of_panel(struct gpu *g, const struct job *j) {   /* it goes over ours and over the game's own, and has dots that make sense */
    const struct ngs_header *const s = (const void *)frames_panel_shader; if (!c->how.panel || !same_shader((const void *)j->code, (const void *)s, (const void *)j->table)) return 0;
    const uint32_t *const to = (const void *)(j->table + ng_shader_binding(s, 16)->offset), *const n = (const uint32_t *)(uintptr_t)(((const uint64_t *)(const void *)(j->table + ng_shader_binding(s, 0)->offset))[0] & 0xffffffffffffull); const uint64_t b = image_of(to);
    int own = 0, there = 0; for (int i = 0; i < c->how.buffers; ++i) own |= b == (uint64_t)screen[i]; for (int i = 0; i < listed; ++i) there |= b == names[i];
    if (!own && !there && c->shown) { g->wrong = "the panel is drawn somewhere else"; return 1; }
    if (n[2] != 4 || j->threads[0] != 8 || (to[1] >> 20 & 0x1ff) != (c->how.eight ? 56u : 50u)) g->wrong = "the panel is not as large as it should be";
    if (own && (to[6] >> 20 & 3) != (c->how.compressed ? 3u : 0u)) g->wrong = "the panel is written another way than the picture";
    ++*(own ? &c->panels_own : &c->panels); if (n[4 + 8] || n[4 + 12]) ++c->panels_said; return 1;
}
static void work(struct gpu *g, const struct job *j) {
    if (of_panel(g, j)) return;      /* only what matters is made: the picture between, as a copy of the game's */
    if (c->how.look) { if (!old_screen(g, j)) g->wrong = "an unknown shader"; return; }
    if ((c->how.compressed || c->how.unread) && peek(g, j)) return;
    for (int i = 0; i < FG_SHADERS; ++i) {
        const struct ngs_header *const s = (const void *)frames_shader[i]; if (!same_shader((const void *)j->code, frames_shader[i], (const void *)j->table)) continue;
        if (i != FG_BETWEEN) return;
        const uint32_t *const from = (const void *)(j->table + ng_shader_binding(s, 1)->offset), *const to = (const void *)(j->table + ng_shader_binding(s, 16)->offset);
        const uint64_t a = (uint64_t)from[0] << 8 | (uint64_t)(from[1] & 255) << 40, b = (uint64_t)to[0] << 8 | (uint64_t)(to[1] & 255) << 40; if (a != (uint64_t)screen[(c->turn - behind) % (uint32_t)c->how.buffers]) { g->wrong = "not the game's picture"; return; }
        if ((from[1] >> 20 & 0x1ff) != (c->how.eight ? 56u : 50u)) g->wrong = "the wrong number of bits";
        if (c->how.compressed) {
            if (!read_right(from, a) || to[6] || to[7]) { g->wrong = "a compressed picture read the wrong way"; return; }
            for (size_t p = 0; p < TILES; p += 4096) for (int k = 0; k < 1024; ++k) { const uint64_t at = a + p + (uint64_t)k * 4; ((uint32_t *)(b + p))[k] = hidden(at, *(const uint32_t *)at); }
            note_time(g, j, s, b); made_from = a; ++c->flips_ours; return;
        }
        for (size_t p = 0; p < TILES; p += 4096) { if (c->how.odd) memset((void *)(b + p), 0, 4096); else memcpy((void *)(b + p), (const void *)(a + p), 4096); }
        note_time(g, j, s, b); made_from = a; ++c->flips_ours; return;
    }
    g->wrong = "an unknown shader";
}
static uint64_t given, all_given, mine_at, mine_words; static int mines; static uint32_t *start, first_length;
static int is_own(uint64_t a) { const uint64_t *const l = (const uint64_t *)a; return c->how.sends && a != (uint64_t)&list && l[0] >> 32 == 2 && l[3] - l[0] == HOOK_OWN_ROOM && l[2] >= l[0] && l[2] <= l[3] && !l[4]; }
static uint64_t game_flip(uint64_t a, uint64_t h, uint64_t index, uint64_t mode, uint64_t arg, uint64_t f) { if (is_own(a)) { uint32_t **const up = (uint32_t **)(a + 16); for (int i = 0; i < 64; ++i) *(*up)++ = 0xffff1000u; } else if (a != (uint64_t)&list) wrong("a flip in a strange list"); if ( h != 5 || mode != 1 || f != 9) wrong("a flip that is not as the game's"); ++all_given; marks[queued & 7] = arg; if (queued < 8) queue[queued++] = (uint32_t)index; return 0x1234; }
static int32_t game_register(int32_t h, int32_t s, int32_t st, const uint64_t *b, int32_t n, const uint64_t *a, int32_t x, void *y) {
    if (h != 5 || s != 1 || st || x != 77 || y != (void *)88 || !a) wrong("a registration that is not as the game's");
    ++c->registrations; const int own = c->how.buffers, sets = !c->how.look && n == own * 3 ? 2 : 1, ours = turns() ? 2 : own * sets, more = turns() ? n == own + 2 : n == own * 2 || sets == 2; if (n != own && !more) wrong("a strange number of buffers"); if (more && c->how.refuse_ours) return -9;
    if (more) for (int i = own; i < n; ++i) if (b[i * 4 + 1] != (c->how.compressed ? b[own * 4] + (c->how.look ? (uint64_t)own * TILES : frames_bytes(3840, 2160, (uint32_t)ours) - FRAMES_HEAD) + (uint64_t)(i - own) * frames_keys(3840, 2160) : 0) || (c->how.compressed && (((const uint64_t *)b[i * 4 + 1])[0] != ~0ull || ((const uint64_t *)(b[i * 4 + 1] + frames_keys(3840, 2160)))[-1] != ~0ull)) || b[i * 4 + 2] != 0x33 || b[i * 4 + 3] != 0x44 || b[i * 4] != b[own * 4] + (uint64_t)(i - own) * TILES || b[i * 4] & 0xffff) wrong("our buffers are described wrongly");
    for (int i = 0; i < n && i < 16; ++i) names[i] = b[i * 4];
    listed = n; return 0;
}
static int64_t memory_size(void) { return 1ll << 34; }
static int32_t memory_free(int64_t from, int64_t to, uint64_t align, int64_t *at, uint64_t *size) { (void)from; if (align == 0x777) c->line = to; (void)align; if (c->how.cut == 2 && !c->early) { *at = 0x5000000; *size = 900ull << 20; return 0; } *at = 0; *size = c->how.alone || c->how.other ? 2 << 20 : c->how.cut == 2 ? 2 << 20 : c->how.vast ? 6388ull << 20 : c->how.few == 3 ? 140 << 20 : c->how.few == 2 ? 180 << 20 : c->how.few ? 100 << 20 : 260 << 20; return 0; }
static int32_t memory_flex_left(uint64_t *to) { *to = c->how.other == 3 ? 20 << 20 : c->how.other ? 370 << 20 : c->how.alone == 1 ? 40 << 20 : 8 << 20; return 0; }
static int32_t memory_flex(void **at, uint64_t size, int32_t prot, int32_t flags) { if ((!c->how.vast && c->how.alone != 1 && !c->how.other) || size != (loan() ? frames_bytes(3840, 2160, 0) : 0) + FRAMES_CRT_BYTES + 0x10000 || prot != 0x33 || flags || *at != (void *)0x200000000ull) wrong("strange other memory"); if (c->how.no_flex) return -3; void *const p = mmap((void *)0x244004000ull, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0); if (p == MAP_FAILED) return -4; *at = p; return 0; }
/* a game with one large pool (how.book): what it wants besides has no room, until the end of the pool is given back */
#define POOL 0x18a800000ll
static int32_t memory_whose(int64_t from, int32_t how, int64_t *at, uint64_t size) {
    if (how != 1 || size != 24 || from < 0) wrong("a strange question for the memory");
    const int64_t end = POOL + (c->how.book == 4 ? 5000ll << 20 : 6236ll << 20) - (int64_t)c->back; const int64_t of[3][2] = { { 0x100000, 0x8100000 }, { 0x9000000, 0x19000000 }, { POOL, end } };
    for (int i = 0; i < 3; ++i) if (from < of[i][1]) { at[0] = of[i][0]; at[1] = of[i][1]; at[2] = 1; return 0; }
    return (int32_t)0x8002000d; }
static int32_t memory_release(int64_t from, uint64_t size) { if (!c->how.book || from < POOL || from & 0x1fffff || from + (int64_t)size != POOL + (6236ll << 20) - (int64_t)c->back) wrong("memory given back that is not the end of the pool"); c->back += size; c->room += size; return 0; }
static int32_t memory_main(uint64_t size, uint64_t align, int32_t type, int64_t *at) { if (c->how.book) { if (align != 0x10000 || type != 11) wrong("a strange wish for main memory"); if (size > c->room) return (int32_t)0x80020023; c->room -= size; *at = 7; return 0; } if (size != 950 || align != 1 || type != 7) wrong("a strange wish for main memory"); ++c->above; *at = 6; return 0; }
static uint64_t all_of(uint32_t sets) { const uint32_t n = turns() ? 2 : (uint32_t)c->how.buffers * sets; return frames_bytes(3840, 2160, n) + (c->how.compressed > 1 ? n * frames_keys(3840, 2160) : 0); }
static int32_t memory_take(int64_t from, int64_t to, uint64_t size, uint64_t align, int32_t type, int64_t *at) { if (type == 11) return memory_main(size, align, type, at); if (type == 12 && c->how.cut == 2) { if (from != 0x5000000 + (900ll << 20) - (int64_t)size || to != from + (int64_t)size || size != all_of(1) || align != 0x20000 || c->early) wrong("strange early memory"); c->early = 1; *at = 0x4000000; return 0; } if (type == 7) { c->line = to; if (size > 900) { if (to != 1ll << 34) return -11; ++c->above; } *at = 5; return 0; } if (c->how.vast || c->how.other) wrong("the memory the game counts on"); if (from || to != 1ll << 34 || size != (c->how.alone ? FRAMES_HEAD : c->how.look ? FRAMES_CRT_BYTES + (c->how.compressed > 1 ? (uint32_t)c->how.buffers * (TILES + frames_keys(3840, 2160)) : 0) : all_of(!c->how.book && c->how.few < 2 && all_of(2) + (64 << 20) <= (260u << 20) ? 2 : 1)) || align != 0x20000 || type != 12) wrong("strange memory"); if (c->how.no_memory) return -5; *at = 0x4000000; return 0; }
static int32_t memory_map(void **at, uint64_t size, int32_t lock, int32_t flags, int64_t from, uint64_t align) { static int file = -1; const int again = *at == (void *)0x200000000ull;
    if (again) { if (!c->how.elsewhere || size != FRAMES_CRT_BYTES || lock != 0x33 || flags || from != 0x4000000 || align != 0x20000) wrong("strange second place"); if (c->how.elsewhere == 3) { *at = (void *)0x7100000000ull; return 0; } *at = mmap((void *)0x240000000ull, size, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED_NOREPLACE, file, 0); return *at == MAP_FAILED ? -7 : 0; }
    if (c->how.elsewhere == 2) { file = memfd_create("block", 0); if (ftruncate(file, (off_t)size)) return -8; }
    if (*at || lock != 0x33 || flags || from != 0x4000000 || align != 0x20000) wrong("strange place");
    void *const p = mmap((void *)(c->how.elsewhere == 1 ? 0x340000000ull : c->how.elsewhere ? 0x7000000000ull : 0x240000000ull), size, PROT_READ | PROT_WRITE, c->how.elsewhere == 2 ? MAP_SHARED | MAP_FIXED_NOREPLACE : MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE | MAP_NORESERVE, c->how.elsewhere == 2 ? file : -1, 0); if (p == MAP_FAILED) return -6; *at = p; return 0; }
static uint32_t *room(struct commands *l, uint32_t n) { if ((l != &list && !is_own((uint64_t)l)) || !n || n > 8000) wrong("a strange wish for commands"); if (c->how.no_room == 1) return NULL; if (c->how.no_room == 3 && l == &list) l->down = l->top = dcb + 16384; if (l->down - l->up < n) wrong("asked for more than there is"); uint32_t *const at = l->up; const uint32_t extra = c->flips_ours & 1; if (l->up + n + extra > l->down) { wrong("out of commands"); return NULL; } l->up += n + extra; at[0] = 0xc0001000u | (n - 2) << 16; return at; }
static int32_t offers(int32_t h, uint32_t what, const void *x, const void *y, const void *z) { if (h != 5 || what != 15 || x || y || z) wrong("a strange question"); return c->how.no120 ? 0 : 1; }
static int32_t configure(int32_t h, uint32_t what, const void *x, const void *y, const void *z) { if (h != 5 || (what != 15 && what != 1) || x || y || z) wrong("a strange wish"); if (what == 1) { c->hz = 60; return 0; } ++c->configured; if (c->how.no_grant || c->how.no120) return (int32_t)0x80290016; if (!c->how.stuck) c->hz = 120; return 0; }
static int32_t submit(const uint64_t *l) { if (!behind && l[0] == (uint64_t)start && l[1] == (uint64_t)(list.up - start) && !mines) return 0x77; if (behind && l[0] == (uint64_t)dcb + 32768 && !mines) return 0x77; if (!c->how.sends || l[0] >> 32 != 2 || l[0] & 0x3fff || l[1] > HOOK_OWN_ROOM / 4 || l[1] < 64 || mines) wrong("other commands than the game's"); mine_at = l[0]; mine_words = l[1]; ++mines; ++c->mine; return 0x77; }
static int32_t submits(const uint64_t *l, const uint32_t *w, uint64_t n) { if (n == 2 && w[0] == 7) { ++l; ++w; --n; } if (n != 1) wrong("several lists"); const uint64_t one[2] = { l[0], w[0] }; return submit(one); }

static int32_t waits(int32_t h) { if (h != 5) wrong("a strange question"); return queued ? queued - 1 : 0; }
static int32_t status(int32_t h, int32_t *t) { if (h != 5) wrong("a strange question"); for (int i = 0; i < 16; ++i) t[i] = 0; t[2] = (int32_t)c->us; { const uint64_t shown = all_given - (queued ? (uint64_t)queued - 1 : 0); memcpy(t, &shown, 8); } t[12] = queued > 1; t[13] = queued ? queued - 1 : 0; t[14] = queued ? (int32_t)queue[0] : 0; return 0; }
static int32_t rate(int32_t h, int32_t r) { if (h != 5 || r < 0 || r > 3) wrong("a strange pace"); c->rate = (uint32_t)r; return 0; }

int kernel_dynlib_handle(pid_t p, const char *l, uint32_t *h) { (void)p; if (!strcmp(l, "libkernel.sprx")) { *h = 1; return 0; } if (!strcmp(l, "libSceAgc.sprx")) { *h = 2; return 0; } if (!strcmp(l, "libSceVideoOut.sprx")) { *h = 3; return 0; } if (!strcmp(l, "libSceAgcDriver.sprx")) { *h = 4; return 0; } return -1; }
intptr_t kernel_dynlib_dlsym(pid_t p, uint32_t h, const char *n) {
    static const struct { uint32_t h; const char *n; void *f; } t[] = { { 2, "sceAgcDcbSetFlip", game_flip }, { 3, "sceVideoOutRegisterBuffers2", game_register }, { 1, "sceKernelGetDirectMemorySize", memory_size }, { 1, "sceKernelAvailableDirectMemorySize", memory_free },
        { 1, "sceKernelAllocateDirectMemory", memory_take }, { 1, "sceKernelMapDirectMemory", memory_map }, { 1, "sceKernelAllocateMainDirectMemory", memory_main }, { 1, "sceKernelReleaseDirectMemory", memory_release }, { 1, "sceKernelDirectMemoryQuery", memory_whose }, { 2, "sceAgcCbNop", room }, { 3, "sceVideoOutIsOutputSupported", offers }, { 3, "sceVideoOutConfigureOutput", configure }, { 1, "sceKernelMapFlexibleMemory", memory_flex }, { 1, "sceKernelAvailableFlexibleMemorySize", memory_flex_left }, { 3, "sceVideoOutSetFlipRate", rate }, { 3, "sceVideoOutGetFlipStatus", status }, { 3, "sceVideoOutIsFlipPending", waits }, { 4, "sceAgcDriverSubmitDcb", submit }, { 4, "sceAgcDriverSubmitMultiDcbs", submits }, { 1, "sceKernelOpen", k_open }, { 1, "sceKernelRead", k_read }, { 1, "sceKernelClose", k_close }, { 3, "sceVideoOutGetVblankStatus", vblanks }, { 3, "sceVideoOutGetResolutionStatus", resolution } };
    (void)p; for (size_t i = 0; i < sizeof(t) / sizeof(t[0]); ++i) if (t[i].h == h && !strcmp(n, t[i].n)) return (intptr_t)t[i].f;
    return 0;
}
static int memory(pid_t p) { char path[64]; snprintf(path, sizeof(path), "/proc/%d/mem", (int)p); return open(path, O_RDWR); }
int mdbg_copyout(pid_t, intptr_t, void *, size_t); int mdbg_copyout(pid_t p, intptr_t a, void *to, size_t n) { return kernel_proc_copyout(p, a, to, n); }
int kernel_mprotect(pid_t p, intptr_t a, size_t n, int may) { (void)p; (void)a; (void)n; (void)may; return -1; }
int kernel_proc_copyout(pid_t p, intptr_t a, void *to, size_t n) { const int f = memory(p); const ssize_t k = f < 0 ? -1 : pread(f, to, n, a); if (f >= 0) close(f); return k == (ssize_t)n ? 0 : -1; }
static int torn;
int kernel_proc_copyin(pid_t p, const void *from, intptr_t a, size_t n) { if ((uint64_t)a >> 32 == 2) torn = 1; const int f = memory(p); const ssize_t k = f < 0 ? -1 : pwrite(f, from, n, a); if (f >= 0) close(f); return k == (ssize_t)n ? 0 : -1; }
int raw_get(pid_t p, uint64_t a, void *to, size_t n) { (void)p; (void)a; (void)to; (void)n; return -1; }
int raw_put(pid_t p, uint64_t a, const void *from, size_t n) { (void)p; (void)a; (void)from; (void)n; return -1; }
static int locked; int kernel_get_vmem_protection(pid_t p, intptr_t a, size_t n) {
    if (locked && (uint64_t)a >= 0x300000000ull && (uint64_t)a < 0x340000000ull) return 0x30;
    char path[64], line[512]; int found = -1; snprintf(path, sizeof(path), "/proc/%d/maps", (int)p); FILE *f = fopen(path, "r"); if (!f) return -1;
    while (fgets(line, sizeof(line), f)) { unsigned long lo, hi; char m[8]; if (sscanf(line, "%lx-%lx %7s", &lo, &hi, m) == 3 && (unsigned long)a >= lo && (unsigned long)a + n <= hi) found = (m[0] == 'r') | (m[1] == 'w') << 1 | (m[2] == 'x') << 2; }
    fclose(f); return found;
}

static void paint(uint32_t *to, uint32_t seed) { for (size_t i = 0; i < TILES / 4; ++i) { seed = seed * 1664525u + 1013904223u; const uint32_t v = seed >> 2; to[i] = c->how.dark ? 0xc0000000u : c->how.eight ? 0xff000000u | (v & 0xffffff) : 0xc0000000u | (v & 0x3fffffff); } }
static void game(void) {                            /* each turn is one picture of the game */
    typedef uint64_t (*flip)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t); typedef int32_t (*set)(int, int, int, void *, int, void *, int, void *);
    static uint64_t records[16], about[8]; for (int i = 0; i < c->how.buffers && !c->how.look && !c->how.unread && c->how.compressed < 2; ++i) paint(screen[i], 77u + (uint32_t)i);
    if (c->how.look || c->how.unread || c->how.compressed > 1) for (int i = 0; i < c->how.buffers; ++i) for (uint32_t y = 0; y < 2160; ++y) for (uint32_t x = 0; x < 3840; ++x) *(uint32_t *)((char *)screen[i] + ng_tiled_offset(3840, x, y)) = solid(shade(x, y), y * 3840 + x + 1);
    if (c->how.compressed > 1) for (int i = 0; i < c->how.buffers; ++i) for (size_t k = 0; k < TILES / 4; ++k) screen[i][k] = hidden((uint64_t)&screen[i][k], screen[i][k]);
    for (int i = 0; i < 4; ++i) { records[i * 4] = (uint64_t)screen[i]; records[i * 4 + 2] = 0x33; records[i * 4 + 3] = 0x44; } if (c->how.compressed) for (int i = 0; i < 4; ++i) records[i * 4 + 1] = c->how.compressed == 1 ? 0x99 : KEYS + (uint64_t)i * 0x40000;
    about[1] = 3840ull << 32; about[2] = 2160; about[4] = c->how.format; about[6] = c->how.compressed ? 0x208 : 0; chip.work = work; uint32_t before = 9, held = 0; if (c->how.already) c->hz = 120;
    if (c->how.cut) {                               /* a game that asks how much there is, and takes it */
        const volatile uint64_t *const f = (volatile uint64_t *)slots; int64_t at = 0; uint64_t left = 0; const int64_t all = ((int64_t (*)(void))f[705])(), line = (1ll << 34) - (256 << 20);
        if (all != line) wrong("told of another size");
        ((int32_t (*)(int64_t, int64_t, uint64_t, int64_t *, uint64_t *))f[706])(0, 1ll << 34, 0x777, &at, &left); if (c->line != line) wrong("told of memory above the line");
        int32_t (*const get)(int64_t, int64_t, uint64_t, uint64_t, int32_t, int64_t *) = (int32_t (*)(int64_t, int64_t, uint64_t, uint64_t, int32_t, int64_t *))f[707]; if (get(0, 1ll << 34, 100, 1, 7, &at) || c->line != line || c->above) wrong("given memory above the line");
        if (c->how.cut == 2 && !c->early) wrong("ours is not taken first");
        if (get(0, 1ll << 34, 901, 1, 7, &at) || c->above != 1) wrong("not given what it cannot do without");
        if (get(line, 1ll << 34, 5, 1, 7, &at) || c->line != 1ll << 34) wrong("a wish above the line is changed");
        int32_t (*const most)(uint64_t, uint64_t, int32_t, int64_t *) = (int32_t (*)(uint64_t, uint64_t, int32_t, int64_t *))f[708]; if (most(100, 1, 7, &at) || c->line != line || at != 5) wrong("main memory above the line");
        if (most(950, 1, 7, &at) || at != 6) wrong("no main memory");
    }
    for (uint32_t at = 0;;) {
        while (c->turn == at) usleep(20);
        at = c->turn; if (at == 1 || (c->how.again && at == (uint32_t)c->how.again)) { if (((set)((volatile uint64_t *)slots)[700])(5, 1, 0, records, c->how.buffers, about, 77, (void *)88)) wrong("the game was told no"); before = 9; }
        if (c->how.thirty && at == 2) ((int32_t (*)(int, int))((volatile uint64_t *)slots)[701])(5, 1);
        if (c->how.knows && c->hz == 120) { ((int32_t (*)(int, int))((volatile uint64_t *)slots)[701])(5, c->how.knows); c->how.knows = 0; }
        if (c->how.film && (at == (uint32_t)c->how.film || at == (uint32_t)c->how.film + 900)) ((int32_t (*)(int, int))((volatile uint64_t *)slots)[701])(5, at == (uint32_t)c->how.film);
        if (c->how.resets && at == (uint32_t)abs(c->how.resets)) { if (c->how.resets > 0) ((int32_t (*)(int, int, void *, void *, void *))((volatile uint64_t *)slots)[710])(5, 1, NULL, NULL, NULL); else configure(5, 1, NULL, NULL, NULL); }
        if (c->how.nags) ((int32_t (*)(int, int))((volatile uint64_t *)slots)[701])(5, c->how.nags - 1);
        if (c->how.book && (at == 3 || at == 20)) { int32_t (*const most)(uint64_t, uint64_t, int32_t, int64_t *) = (int32_t (*)(uint64_t, uint64_t, int32_t, int64_t *))((volatile uint64_t *)slots)[708]; int64_t where = 0; if (most((at == 3 ? 69632ull : 67584ull) << 10, 0x10000, 11, &where)) ++c->refused; if (at == 20 && !most(400ull << 20, 0x10000, 11, &where)) wrong("more given back than there may be"); }
        if (c->how.book) { if (at == 5) c->on = 1; if (at == 9) { c->used += 300ull << 20; c->most = c->how.book == 3 ? 7 : c->used; } if (c->how.book == 2 && at == 400) { c->used = 1 << 20; } if (at > 9 && at % 7 == 0) { c->used += 1 << 20; if (c->how.book != 3 && c->used > c->most) c->most = c->used; } }
        const uint32_t n = (uint32_t)c->how.buffers;
        ++given; const uint32_t now = at % (uint32_t)c->how.buffers; const int late = c->how.sends == 5 && at > 720 && at % 50 == 0, after = c->how.sends == 5 && at > 720 && at % 50 == 1; start = late ? dcb + 8192 : dcb; list.bottom = list.up = start; list.top = list.down = start + (c->how.sends == 5 ? 900 : c->how.no_room == 2 ? 900 : c->how.no_room == 4 ? 120 : c->how.no_room == 3 ? 1 : 16384); *list.up++ = 0xffff1000u; queued = 0;
        if (((flip)((volatile uint64_t *)slots)[3])((uint64_t)&list, 5, now, 1, 1000 + at, 9) != 0x1234 && !(c->how.sends && list.up > start + 8)) wrong("the game's flip was answered wrongly");
        mines = 0; if (late) first_length = (uint32_t)(list.up - start);       /* (this one's list is only sent together with the next: Phantom Blade Zero) */
        if (after) {
            const uint64_t l[2] = { (uint64_t)dcb + 32768, first_length }; behind = 1; if (((int32_t (*)(const uint64_t *))((volatile uint64_t *)slots)[703])(l) != 0x77 || mines != 1) wrong("the list that waited is not followed by its own"); else { gpu_run(&chip, dcb + 8192, first_length); gpu_run(&chip, (uint32_t *)mine_at, (uint32_t)mine_words); if (chip.wrong) wrong(chip.wrong); } behind = 0; mines = 0;
        }
        if (late) { before = now; held = (uint32_t)queued * (c->rate + 1); c->vblank += held; c->us += held * 1000000ull / c->hz; c->done = at; continue; }
        if (c->how.sends == 2) { const uint64_t l[2] = { 0x1000, (uint64_t)dcb }; const uint32_t w[2] = { 7, (uint32_t)(list.up - start) }; if (((int32_t (*)(const uint64_t *, const uint32_t *, uint64_t))((volatile uint64_t *)slots)[704])(l, w, 2) != 0x77) wrong("the chip's answer is changed"); }
        else if (c->how.sends != 3 || at < 600) { const uint64_t l[2] = { (uint64_t)dcb, (uint64_t)(list.up - start) }; if (((int32_t (*)(const uint64_t *))((volatile uint64_t *)slots)[703])(l) != 0x77) wrong("the chip's answer is changed"); }
        const uint32_t ours = c->flips_ours, drawn = c->drawn; if (!c->how.slow_gpu) { gpu_run(&chip, dcb, (uint32_t)(list.up - start)); if (mines) gpu_run(&chip, (uint32_t *)mine_at, (uint32_t)mine_words); if (chip.wrong) wrong(chip.wrong); }
        const uint32_t words = (uint32_t)(list.up - start) + (mines ? (uint32_t)mine_words : 0); if (words > 1) ++c->commands;
        if (c->how.look && queued != 1) wrong("an old screen adds no pictures");
        if (queued < 1 || queued > 3 || queue[queued - 1] != (c->how.look && c->how.compressed > 1 && c->drawn != drawn ? n + now : now)) wrong("the game's own picture does not come last");
        if (queued > 1) { c->shown += (uint32_t)queued - 1; if (queued == 3) ++c->pairs; c->moment = times[0]; static uint32_t last_of; const uint32_t of = loan() ? (now + 1) % n : turns() ? queue[0] : n + now; if (turns() && (of < n || of > n + 1 || (c->shown > 1 && of == last_of && ++c->turned > 4))) wrong("ours do not take turns"); last_of = of; if ((listed != (loan() ? (int)n : (int)n * 2) && listed != (int)n * 3 && listed != (int)n + 2) || queue[0] != of || (queued == 3 && (queue[1] != n * 2 + now || marks[1] != 1000 + at || times[0] < .3f || times[1] < .6f)) || (queued == 2 && c->shown > 300 && times[0] < .3f)) wrong("a picture that is not ours"); if (marks[0] != 1000 + at) wrong("ours carries another picture's mark"); if (ours == c->flips_ours || names[queue[0]] != made_to || made_from != (uint64_t)screen[now] || before != (now + n - 1) % n) c->order_bad = 1; }
        if (marks[queued - 1] != 1000 + at) wrong("the game's mark is changed");
        if (loan() && queued > 1) {                 /* ours is on the screen, in the picture that the game draws next: to the game its last one still is, and one waits */
            int32_t t[16]; ((int32_t (*)(int, int32_t *))((volatile uint64_t *)slots)[702])(5, t); const uint64_t shown = given - 1; if (t[14] != (int32_t)((now + n - 1) % n) || t[13] != 1 || t[12] != 1 || memcmp(t, &shown, 8) || ((int32_t (*)(int))((volatile uint64_t *)slots)[709])(5) != 1) wrong("the game may draw where ours is on the screen");
        } else { int32_t t[16]; ((int32_t (*)(int, int32_t *))((volatile uint64_t *)slots)[702])(5, t); if (t[14] < 0 || t[14] >= (int32_t)n || t[14] != (int32_t)now || t[13] || t[12] || memcmp(t, &given, 8) || ((int32_t (*)(int))((volatile uint64_t *)slots)[709])(5)) wrong("the game is told of pictures it does not know"); }
        if (c->how.grid) {                          /* starts its next picture when it is told that the last one is there, and gives it away only at every second refresh of 60 Hz */
            const uint64_t slot = 1000000 / 30, start = c->us, hold = (c->rate + 1) * 1000000ull / c->hz, told_at = start + (queued > 1 && marks[0] != 1000 + at ? hold : 0) + 20000, free_at = start + (uint64_t)queued * hold;
            uint64_t next = (told_at + slot - 1) / slot * slot; while (next + 200 < free_at) next += slot;
            c->us = next; c->vblank = next * c->hz / 1000000; before = now; c->done = at; continue;
        }
        held = (uint32_t)queued * (c->rate + 1); { const uint32_t least = c->how.own && !(c->how.later60 && at > (uint32_t)c->how.later60) ? 1000000u / (uint32_t)c->how.own : 0, heavy = c->how.heavy && at > (uint32_t)c->how.heavy && at <= (uint32_t)c->how.heavy + 600 ? 33333u : 0, us = held * 1000000u / c->hz; c->calm += heavy && c->rate == 1; c->us += us > (heavy ? heavy : least) ? us : heavy ? heavy : least; c->vblank = c->us * c->hz / 1000000; } if (c->how.cost && words > 100 && at > (uint32_t)c->how.late && (!c->how.until || (at - (uint32_t)c->how.late) / (uint32_t)c->how.until % 2 == 0)) c->us += (uint32_t)c->how.cost * 8333;     /* (120 a second; the game is no faster than the screen lets it) */
        before = now; c->done = at;
    }
}
static int bad; static void check(int ok, const char *what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
static char told[16384]; static int loud; static void say(const char *text) { if (strlen(told) + strlen(text) + 2 < sizeof(told)) { strcat(told, text); strcat(told, "\n"); } if (loud) printf("     %s\n", text); }
static pid_t p; static int ended, result; static char learned[64]; static uint32_t since; static double fps_without, fps_with; static struct hook last;
static void play(const char *name, struct how how, int seconds) {
    { const char *const only = getenv("ONLY"); if (only && !strstr(name, only)) { memset(c, 0, sizeof(*c)); told[0] = 0; return; } }      /* (one of them by itself, while it is worked on: the others say nothing then) */
    if (how.buffers == 0) how.buffers = 2;
    if (!how.format) how.format = 0x8100000022000000ull;
    memset(c, 0, sizeof(*c)); c->how = how; c->hz = 60; told[0] = 0; ended = 0; torn = 0; p = fork(); if (p == 0) game();
    struct hook_place at = { how.look < 0 ? HOOK_SCREEN : how.look ? HOOK_CRT : HOOK_FRAMES, { { (uint64_t)&slots[3] }, { (uint64_t)&slots[700] }, { (uint64_t)&slots[701] }, { (uint64_t)&slots[702] }, { how.sends == 4 ? 0 : (uint64_t)&slots[703] }, { (uint64_t)&slots[704] } }, 0, 0, { { (uint64_t)code + 0x1000, 0x2c00 } }, { { (uint64_t)data + 0x1000, 0x2c00 } }, { { 0, 0 } }, how.panel, 0, 0, 0, { 0 } }; at.slot[12][0] = (uint64_t)&slots[709]; at.slot[13][0] = (uint64_t)&slots[710]; at.other_only = how.other || how.book; if (how.book) { at.book[0] = (uint64_t)&c->used; at.book[1] = (uint64_t)&c->on; at.book[2] = (uint64_t)&c->most; at.book[3] = 6236ull << 20; } if (how.other || how.book) for (int k = 0; k < 4; ++k) at.slot[8 + k][0] = (uint64_t)&slots[705 + k]; if (how.cut) { at.early = how.cut == 2 ? all_of(1) : 0; at.cut = 256ull << 20; for (int k = 0; k < 4; ++k) at.slot[8 + k][0] = (uint64_t)&slots[705 + k]; } int detail; uint64_t where = 0; result = hook_enter(p, &at, &where, &detail); if (result != HOOK_IN) { printf("     %s: step %d %x\n", name, result, (unsigned)detail); kill(p, SIGKILL); waitpid(p, NULL, 0); return; }
    director_begin(p, where, how.look, say); director_files(how.files ? packs : NULL); director_known(how.known); director_panel(how.panel); uint64_t seen = 0; uint32_t shown = 0, first = 0; uint64_t v = 0;
    for (int i = 0; i < seconds * 60 && !c->wrong; ++i) {      /* a picture, then what the helper does meanwhile */
        ++c->turn; int k = 0; for (; k < 250000 && c->done != c->turn; ++k) usleep(20);
        if (c->done != c->turn) { wrong("the game stands still"); break; }
        if (c->how.nags && c->turn % 3) continue;   /* (on the console some pictures go by between two looks) */
        const unsigned ms = (unsigned)((c->us - seen) / 1000); seen += (uint64_t)ms * 1000; if (!ended) for (unsigned left = ms ? ms : 1; left;) { const unsigned n = left > 9 ? 9 : left; left -= n; if (!director_step(n)) { ended = 1; break; } }
        { const char *const what = director_learned(); if (what) snprintf(learned, sizeof(learned), "%s", what); }
        if (c->shown != shown && !first) { first = c->turn; v = c->us; fps_without = (double)c->turn * 1e6 / (double)(c->us ? c->us : 1); }
        shown = c->shown;
    }
    ended |= strstr(told, "only the screen of 120 Hz") != NULL;
    since = first; fps_with = first && c->us > v ? (double)(c->turn - first) * 1e6 / (double)(c->us - v) : 0; hook_look(p, where, &last); kill(p, SIGKILL); waitpid(p, NULL, 0);
    if (c->wrong) printf("     %s: %s\n%s", name, c->what, told);
}
static int quiet(void) { return !c->wrong && !c->order_bad && !torn; }
static int plain(const char *why) { const int ok = quiet() && !c->shown && ended && c->rate <= 3 && strstr(told, why); if (!ok) printf("     (%s) shown %u ended %d rate %u\n%s", why, c->shown, ended, c->rate, told); return ok; }
int main(int argc, char **argv) {
    loud = argc > 1; (void)argv; setvbuf(stdout, NULL, _IOLBF, 0); const int f = MAP_PRIVATE | MAP_ANONYMOUS, rw = PROT_READ | PROT_WRITE;
    c = mmap(NULL, sizeof(*c), rw, MAP_SHARED | MAP_ANONYMOUS, -1, 0); unsigned char *const all = mmap(NULL, PAGE * 8, rw, f, -1, 0), *const base = (unsigned char *)(((uintptr_t)all + PAGE - 1) & ~(uintptr_t)(PAGE - 1));
    for (int i = 0; i < 4; ++i) screen[i] = mmap((void *)(0x300000000ull + (uint64_t)i * 0x2000000), TILES, rw, f | MAP_FIXED_NOREPLACE | MAP_NORESERVE, -1, 0);
    dcb = mmap(NULL, 65536 + 4096, rw, f, -1, 0); code = base; data = base + 2 * PAGE; slots = (uint64_t *)(void *)(base + 4 * PAGE); memset(code, 0xc3, 0x800); memset(data, 7, 0x800); slots[3] = (uint64_t)game_flip; slots[700] = (uint64_t)game_register; slots[701] = (uint64_t)rate; slots[704] = (uint64_t)submits; slots[705] = (uint64_t)memory_size; slots[706] = (uint64_t)memory_free; slots[707] = (uint64_t)memory_take; slots[708] = (uint64_t)memory_main; slots[709] = (uint64_t)waits; slots[710] = (uint64_t)configure; slots[703] = (uint64_t)submit; slots[702] = (uint64_t)status; mprotect(code, PAGE, PROT_READ | PROT_EXEC); mprotect(slots, PAGE, PROT_READ);
    for (int k = 0; k < 9; ++k) {
        static const struct how all_of_them[] = { { .files = 1 }, { .files = 1, .no_room = 2, .sends = 1 }, { .files = 2 }, { .files = 3 }, { .files = 1, .no_room = 2, .sends = 5 }, { .few = 3, .buffers = 3 }, { .few = 3, .buffers = 3, .compressed = 3 }, { .few = 3, .buffers = 3, .panel = 1, .no_room = 2, .sends = 1 }, { .few = 3, .buffers = 3, .thirty = 1, .again = 1500 } };
        static const char *const say_of[] = { "the work goes by a file", "in a list of our own", "the game may not read the file: the slow way", "a file that is cut off: the slow way", "a game that sends two of its lists at once (Phantom Blade Zero)", "a game with 3 pictures that leaves little memory: two of ours take turns", "the same with compressed ones", "with the panel, in a list of our own", "with 30, and it sets up its pictures anew" };
        play("little", all_of_them[k], 60); const int own = all_of_them[k].sends, ok = quiet() && !ended && c->shown > 700 && (!own || (c->mine > 300 && !last.missed)) && (all_of_them[k].few != 3) == !strstr(told, "take turns"); check(ok, say_of[k]); if (!ok) printf("     %u shown, %u twice, %u of our own lists, ended %d\n%s", c->shown, c->pairs, c->mine, ended, told);
    }
    for (int k = 0; k < 8; ++k) {
        static const struct how all_of_them[] = { { .resets = 900 }, { .resets = -1500 }, { .resets = -1500, .thirty = 1 }, { .stuck = 1, .thirty = 1 }, { .stuck = 1 }, { .look = -1, .resets = 900 }, { .look = -1, .stuck = 1 }, { .resets = 5, .thirty = 1 } };
        static const char *const say_of[] = { "a game that sets its screen back to 60 Hz: it stays at 120", "one that does it in a way we do not see: asked for 120 again, and it goes on", "the same with 30", "a console that says yes and stays at 60 Hz: 30 become 60 there, and never 15 (Phantom Blade Zero)", "the same with 60: no place for ours, and the game keeps its 60", "nothing drawn: 120 Hz stay", "nothing drawn, and the console stays at 60: the game keeps its 60", "a game that sets up its screen at the start: 120 Hz from then on" };
        play("the screen", all_of_them[k], 60); const int drawn = all_of_them[k].look == 0, half = k == 2 || k == 3 || k == 7;
        const int ok = quiet() && (k == 4 ? ended && c->rate == 0 : k == 6 ? c->rate == 0 : !ended) && (!drawn || k == 4 || (c->shown > 600 && fps_with > (half ? 27 : 50) && fps_with < (half ? 31 : 61))) && c->hz == (k == 3 || k == 4 || k == 6 ? 60u : 120u); check(ok, say_of[k]); if (!ok) printf("     %u shown, %.1f, ended %d, %u Hz, rate %u, asked %u times\n%s", c->shown, fps_with, ended, c->hz, c->rate, c->configured, told);
    }
    { static char what[64]; for (int k = 0; k < 4; ++k) {      /* the same game twice: what was found out the first time is not looked for again */
        struct how how = { .compressed = k == 0 ? 3 : 0, .unread = k == 1, .buffers = k ? 2 : 3, .files = 1, .dark = k == 3 }; uint32_t first[2] = { 0, 0 }; int ok = 1; locked = k == 1;
        for (int again = k == 3; again < 2; ++again) { how.known = again ? what : NULL; play("known", how, 60); ok &= quiet() && !ended && c->shown > 500; first[again] = since; if (!again) snprintf(what, sizeof(what), "%s", learned); else ok &= strstr(told, "known from") != NULL; }
        locked = 0; ok &= (k == 3 || first[1] + 60 < first[0]) && first[1] < 420; static const char *const of[] = { "compressed pictures (Hades)", "pictures that are not read", "10 bits", "a game that is dark at first" }; char text[120]; snprintf(text, sizeof(text), "%s, known from the last time: ours after %u pictures, not %u", of[k], first[1], first[0]); check(ok, text); if (!ok) printf("     %s\n%s", what, told); } }
    for (int k = 0; k < 4; ++k) {
        static const struct how all_of_them[] = { { .panel = 1 }, { .panel = 1, .own = 40 }, { .panel = 1, .compressed = 3, .buffers = 3 }, { .panel = 1, .look = 1 } };
        static const char *const say_of[] = { "the small panel: over ours and the game's own, with numbers", "with two of ours for each", "over compressed pictures", "over an old screen" };
        play("panel", all_of_them[k], 45); const int ok = quiet() && !ended && c->panels_own > 500 && (k == 3 || c->panels > 500) && c->panels_said > 500 && (k == 3 || c->shown > 500) && (k != 1 || c->pairs > 300); check(ok, say_of[k]); if (!ok) printf("     %u over ours, %u over its own, %u with numbers, %u shown, ended %d\n%s", c->panels, c->panels_own, c->panels_said, c->shown, ended, told);
    }
    for (int k = 0; k < 4; ++k) {       /* it cannot be done here: a screen of 120 Hz all the same */
        static const struct how all_of_them[] = { { .no_room = 1 }, { .format = 0x8800000022000000ull }, { .few = 1, .thirty = 1 }, { .look = 1, .no_room = 1 } };
        static const char *const say_of[] = { "no room for our commands: 120 Hz all the same", "a format it does not know: 120 Hz all the same", "no memory for it, and it wants 30: the same", "no room for the old screen: the same" };
        play("only the screen", all_of_them[k], 40); const int ok = quiet() && ended && !c->shown && !c->drawn && c->hz == 120 && c->rate == (k == 2 ? 3u : 1u); check(ok, say_of[k]); if (!ok) printf("     %u shown, %u Hz, rate %u\n%s", c->shown, c->hz, c->rate, told);
    }
    { play("60, 30, 60", (struct how){ .heavy = 1500 }, 70); const int ok = quiet() && !ended && c->shown + 420 > c->turn && c->calm > 450 && c->rate == 0 && fps_with > 45; check(ok, "a heavy place of 20 s at 30: ours stay, each picture two refreshes, and 60 again after it"); if (!ok) printf("     %u shown of %u, %u calm, %.1f, rate %u\n%s", c->shown, c->turn, c->calm, fps_with, c->rate, told); }
    for (int k = 0; k < 3; ++k) { static const int fps[] = { 50, 55, 47 }; play("in between", (struct how){ .own = fps[k] }, 30); const float want = 1.f - (float)fps[k] / 120.f; const int ok = quiet() && !ended && c->shown > 600 && c->moment > want - .025f && c->moment < want + .025f; char text[96]; snprintf(text, sizeof(text), "a game that makes %d: ours are of the moment they are shown at (%.2f)", fps[k], (double)c->moment); check(ok, text); if (!ok) printf("     %u shown, wanted %.3f\n%s", c->shown, (double)want, told); }
    for (int k = 0; k < 6; ++k) {       /* Kingdom Come: 2 MiB are left */
        static const struct how all_of_them[] = { { .panel = 1, .alone = 1, .buffers = 3, .eight = 1 }, { .panel = 1, .alone = 2, .buffers = 3, .eight = 1, .files = 1 }, { .panel = 1, .alone = 2, .buffers = 3, .no_room = 2, .sends = 2 }, { .panel = 1, .alone = 1, .buffers = 3, .unread = 1 }, { .panel = 1, .alone = 2, .again = 1200, .thirty = 1 }, { .alone = 2, .buffers = 3 } };
        static const char *const say_of[] = { "no room for frame generation: the panel alone, in the other kind of memory", "in the little that is left", "in a list of our own", "over pictures only the chip can read", "with 30, and it sets up its pictures anew", "no panel wanted: nothing at all" };
        locked = k == 3; play("the panel alone", all_of_them[k], 45); locked = 0; const int ok = k == 5 ? plain("too little memory") && !c->panels_own : quiet() && !ended && !c->shown && c->panels_own > 500 && c->panels_said > 300 && c->hz == 120 && c->registrations == (k == 4 ? 2u : 1u); check(ok, say_of[k]); if (!ok) printf("     %u over its own, %u with numbers, %u shown, ended %d, %u registrations\n%s", c->panels_own, c->panels_said, c->shown, ended, c->registrations, told);
    }
    if (argc > 2) return bad != 0;
    play("as it should be", (struct how){ 0 }, 30);
    check(result == HOOK_IN && quiet() && !ended && c->shown > 600 && fps_with > 59 && fps_with < 61 && c->rate == 0 && c->registrations == 1 && last.found == last.flips && !last.between && last.sent[0] == last.flips, "a picture of ours in front of every one of the game's, each made from the two around it; the game keeps its 60"); if (!c->shown) printf("%s", told);
    if (loud) printf("     %u shown of %u, %.1f with\n", c->shown, c->turn, fps_with);
    play("8 bits", (struct how){ .eight = 1 }, 20); check(quiet() && !ended && c->shown > 300 && strstr(told, "8 bits"), "the same with 8 bits a colour in a format that says 10");
    play("anew", (struct how){ .again = 900 }, 32); check(quiet() && !ended && c->shown > 600 && c->rate == 0 && strstr(told, "anew"), "the game sets up its pictures anew: ours stop at once, and come back");
    for (int n = 3; n <= 4; ++n) { play("more", (struct how){ .buffers = n }, 30); char text[96]; snprintf(text, sizeof(text), "a game with %d pictures: the same, each of ours after the right one", n); const int ok = quiet() && !ended && c->shown > 600 && fps_with > 59 && fps_with < 61 && c->registrations == 1; check(ok, text); if (!ok) printf("     %u shown, %.1f\n%s", c->shown, fps_with, told); }
    play("30", (struct how){ .thirty = 1 }, 40); { const int ok = quiet() && !ended && c->shown > 500 && c->hz == 120 && c->rate == 1 && fps_with > 29 && fps_with < 31; check(ok, "a game that wants 30: every picture two refreshes of 120 Hz, its own as fast as before"); if (!ok) printf("     %u shown, %.1f, rate %u\n%s", c->shown, fps_with, c->rate, told); }
    play("30 at 60 Hz", (struct how){ .thirty = 1, .no120 = 1, .buffers = 3 }, 40); { const int ok = quiet() && !ended && c->shown > 500 && c->hz == 60 && c->rate == 0 && fps_with > 29 && fps_with < 31; check(ok, "the same on a screen of 60 Hz: 30 become 60"); if (!ok) printf("     %u shown, %.1f, rate %u\n%s", c->shown, fps_with, c->rate, told); }
    play("30 by itself, then 60", (struct how){ .own = 30, .later60 = 1200 }, 90); { const int ok = quiet() && !ended && c->shown > 600 && c->rate == 0 && strstr(told, "stays 2 refreshes") && strstr(told, "the game makes"); check(ok, "a game that makes 30 by itself, and later 60: found out, and let go"); if (!ok) printf("     %u shown, %.1f, rate %u\n%s", c->shown, fps_with, c->rate, told); }
    play("60, and it knows", (struct how){ .knows = 1 }, 30); { const int ok = quiet() && !ended && c->shown > 600 && c->rate == 0 && fps_with > 59 && fps_with < 61 && strstr(told, "knows of the 120"); check(ok, "a game that sees the 120 Hz and asks for every second one: still 60 of its own"); if (!ok) printf("     %u shown, %.1f, rate %u\n%s", c->shown, fps_with, c->rate, told); }
    play("30, and it knows", (struct how){ .thirty = 1, .knows = 3 }, 40); { const int ok = quiet() && !ended && c->shown > 500 && c->rate == 1 && fps_with > 29 && fps_with < 31 && strstr(told, "knows of the 120"); check(ok, "the same for a game that wants 30"); if (!ok) printf("     %u shown, %.1f, rate %u\n%s", c->shown, fps_with, c->rate, told); }
    play("film", (struct how){ .film = 2400 }, 90); { const int ok = quiet() && !ended && c->rate == 0 && strstr(told, "stays 1 refreshes") && strstr(told, "the game makes"); check(ok, "a game of 60 with a film of 30 in it: slower for as long as that lasts"); if (!ok) printf("     %u shown, %.1f, rate %u\n%s", c->shown, fps_with, c->rate, told); }
    play("no grant", (struct how){ .no_grant = 1 }, 25); check(plain("80290016") && c->hz == 60, "the console says no to 120 Hz: the game keeps its own");
    play("format", (struct how){ .format = 0x8800000022000000ull }, 4); check(plain("another kind"), "a format it does not know: left alone");
    for (int k = 0; k < 4; ++k) { play("compressed", (struct how){ .compressed = 2 + (k & 1), .buffers = k == 0 ? 2 : 3, .eight = k == 2, .format = k == 2 ? 0x8000000022000000ull : 0 }, 45); char text[128]; snprintf(text, sizeof(text), "compressed pictures, %d of them, %s, the keys %s: found out, and read right", k ? 3 : 2, k == 2 ? "8 bits a colour" : "10 bits", k & 1 ? "plainly" : "as they are drawn"); const int ok = quiet() && !ended && c->shown > 500 && fps_with > 59 && fps_with < 61; check(ok, text); if (!ok) printf("     %u shown, %.1f\n%s", c->shown, fps_with, told); }
    for (int k = 0; k < 2; ++k) { play("compressed, an old screen", (struct how){ .look = k ? 5 : 1, .compressed = 2 + k, .buffers = 3 }, 45); const int ok = quiet() && !ended && c->drawn > 500 && !c->shown; check(ok, "an old screen over compressed pictures: drawn into ours, which is shown in its place"); if (!ok) printf("     %u drawn\n%s", c->drawn, told); }
    for (int k = 0; k < 2; ++k) { play("anything", (struct how){ .look = 1, .loose = 1, .eight = k }, 25); const int ok = quiet() && !ended && c->drawn > 500 && strstr(told, k ? "8 bits a colour" : "10 bits a colour"); check(ok, k ? "8 bits a colour, and anything for how solid it is" : "the same with 10 (MARVEL Tokon)"); if (!ok) printf("     %u drawn\n%s", c->drawn, told); }
    play("vast", (struct how){ .look = 1, .vast = 1 }, 25); { const int ok = quiet() && !ended && c->drawn > 500 && strstr(told, "other kind"); check(ok, "a game that wants all of the memory (GTA VI): the other kind is taken, and the old screen is there"); if (!ok) printf("     %u drawn\n%s", c->drawn, told); }
    play("vast, refused", (struct how){ .look = 1, .vast = 1, .no_flex = 1 }, 4); check(quiet() && ended && !c->drawn, "and if that is refused: nothing is taken, the game goes on");
    for (int k = 1; k < 3; ++k) { play("nags", (struct how){ .nags = k }, 40); const int ok = quiet() && !ended && c->shown > 500 && c->rate == (uint32_t)k - 1 && fps_with > (k == 1 ? 59 : 29) && fps_with < (k == 1 ? 61 : 31); check(ok, k == 1 ? "a game that asks for its pace at every picture (Phantom Blade Zero): ours holds" : "the same with 30"); if (!ok) printf("     %u shown, %.1f, rate %u\n%s", c->shown, fps_with, c->rate, told); }
    play("grid", (struct how){ .thirty = 1, .grid = 1 }, 40); { const int ok = quiet() && !ended && c->shown > 400 && fps_with > 29 && fps_with < 31; check(ok, "a game that waits until its picture is there, and keeps to every second refresh (Phantom Blade Zero): 30 stay 30"); if (!ok) printf("     %u shown, %.1f, rate %u\n%s", c->shown, fps_with, c->rate, told); }
    for (int n = 2; n <= 3; ++n) { play("40", (struct how){ .own = 40, .buffers = n }, 60); const int three = n == 2, ok = quiet() && !ended && fps_with > 39 && fps_with < 41 && (three ? c->pairs > 700 && c->shown > 1500 && c->rate == 0 && strstr(told, "two of ours") : !c->pairs && c->shown > 700); check(ok, three ? "a game that makes 40: two of ours for each of its own, 120 in all" : "the same where that much memory is not left: one"); if (!ok) printf("     %u shown, %u twice, %.1f, rate %u\n%s", c->shown, c->pairs, fps_with, c->rate, told); }
    play("40, few", (struct how){ .own = 40, .few = 2 }, 40); check(quiet() && !ended && !c->pairs && c->shown > 700, "a game that leaves less memory: one of ours for each");
    play("40, then 60", (struct how){ .own = 40, .later60 = 1800 }, 110); { const int ok = quiet() && !ended && c->pairs > 300 && c->rate == 0 && strstr(told, "one of ours again"); check(ok, "40 that become 60: found out, and one of ours again"); if (!ok) printf("     %u shown, %u twice, %.1f\n%s", c->shown, c->pairs, fps_with, told); }
    play("40, and it knows", (struct how){ .thirty = 1, .knows = 2 }, 40); { const int ok = quiet() && !ended && strstr(told, "knows of the 120") && c->pairs > 300 && c->rate == 0; check(ok, "a game that asks for every third refresh of 120: the same"); if (!ok) printf("     %u shown, %u twice, %.1f, rate %u\n%s", c->shown, c->pairs, fps_with, c->rate, told); }
    for (int k = 0; k < 4; ++k) { play("screen", (struct how){ .look = -1, .thirty = k == 1, .again = k == 2 ? 900 : 0, .no120 = k == 3 }, 30); const int ok = quiet() && !ended && !c->shown && !c->commands && c->registrations == (k == 2 ? 2u : 1u) && c->hz == (k == 3 ? 60u : 120u) && c->rate == (k == 1 ? 3u : k == 3 ? 0u : 1u); static const char *const say_of[] = { "a game with nothing chosen: 120 Hz, its own 60 stay 60, nothing is drawn", "the same with 30", "and when it sets up its pictures anew", "a screen without 120 Hz: nothing is changed" }; check(ok, say_of[k]); if (!ok) printf("     %u shown, %u commands, %u Hz, rate %u\n%s", c->shown, c->commands, c->hz, c->rate, told); }
    play("cut", (struct how){ .cut = 1 }, 20); check(quiet() && !ended && c->shown > 300 && last.asked[0] == 1 && last.asked[2] == 2, "a game that takes all of the memory is told of less, and gets more if it cannot do without");
    play("early", (struct how){ .cut = 2, .buffers = 3 }, 25); { const int ok = quiet() && !ended && c->shown > 300 && last.asked[2] == 2 && last.early; check(ok, "a game that leaves nothing (Kingdom Come): ours is taken before it, and it gets all of the rest"); if (!ok) printf("     %u shown\n%s", c->shown, told); }
    play("already", (struct how){ .already = 1 }, 25); check(ended && !c->shown && strstr(told, "by itself"), "a game that makes 120 itself: left alone");
    play("noise", (struct how){ .compressed = 4 }, 160); check(plain("do not tell how they are compressed"), "compressed in a way that no reading makes a picture of: left alone");
    play("compressed", (struct how){ .compressed = 1 }, 4); check(plain("compressed"), "keys in a strange place: left alone");
    play("few", (struct how){ .few = 1 }, 4); check(plain("too little memory"), "a game that needs its memory keeps it");
    play("all of it its own", (struct how){ .other = 1 }, 15); { const int ok = quiet() && !c->shown && last.watch && !last.block && strstr(told, "asked for 120 Hz"); check(ok, "a game that needs all of the graphics memory: nothing is taken, what it asks for is noted, and it has the screen of 120 Hz"); if (!ok) printf("     %s", told); }
    play("all of it its own, panel", (struct how){ .other = 3, .buffers = 3, .panel = 1, .alone = 1 }, 30); { const int ok = quiet() && !ended && !c->shown && last.flex && c->panels_own > 300; check(ok, "... and the small panel, in the other kind of memory"); if (!ok) printf("     %u panels\n%s", c->panels_own, told); }
    for (int k = 0; k < 4; ++k) { play("a loan", (struct how){ .other = 1, .buffers = k == 2 ? 4 : 3, .panel = k == 1, .thirty = k == 3, .again = k == 3 ? 500 : 0 }, 60); const int ok = quiet() && !ended && c->shown > 700 && last.loan && last.flex && !c->pairs && strstr(told, "that comes next"); check(ok, k == 3 ? "... and with 30, and its pictures set up anew" : k == 2 ? "... and with 4" : k ? "... and the panel over both" : "no graphics memory, but 3 pictures: ours goes into the game's next one, and the game waits for it"); if (!ok) printf("     %u shown, ended %d\n%s", c->shown, ended, told); }
    for (int k = 1; k < 5; ++k) { play("an account", (struct how){ .book = k }, 30); const uint64_t lent = last.lent, gave = (68ull + 66) << 20; const int ok = quiet() && !ended && c->shown > 300 && !last.other_only && last.each == 1 && last.watch && last.freed == c->back && (k == 4 ? c->refused == 2 && !c->back && !lent : !c->refused && c->back == gave && last.gave == 2 && (k == 3 ? !lent && !last.booked : lent == gave + HOOK_LENT && last.booked == (uint32_t)k + 1 && c->used > lent && c->used < lent + (600ull << 20)));
        static const char *const what[] = { "a game with a pool of its own and an account of it (Grand Theft Auto VI): what it is refused is taken from the pool's end, and put on the account", "... and once more when it begins the account anew", "... and nothing is, when that is no account", "no pool of that size: nothing is given back" }; check(ok, what[k - 1]); if (!ok) printf("     %u shown, refused %u, %llu MiB back (%u), %llu MiB lent, %u times, %llu MiB in use\n%s", c->shown, c->refused, (unsigned long long)c->back >> 20, last.gave, (unsigned long long)lent >> 20, last.booked, (unsigned long long)c->used >> 20, told); }
    play("none", (struct how){ .no_memory = 1 }, 4); check(plain("gave no memory"), "no memory from the console");
    play("refused", (struct how){ .refuse_ours = 1 }, 4); check(plain("not for this game") && c->registrations == 2, "the console refuses our pictures: the game's own registration goes through");
    play("elsewhere", (struct how){ .elsewhere = 3 }, 12); check(plain("no place for the memory"), "memory in a place the shaders cannot use");
    for (int k = 0; k < 2; ++k) { play("the fourth 4 GiB", (struct how){ .elsewhere = 1, .look = k }, 25); const int ok = quiet() && !ended && (k ? c->drawn : c->shown) > 500; check(ok, k ? "and an old screen there" : "memory in the next 4 GiB (Hades): the shaders are made for it"); if (!ok) printf("     %u shown\n%s", c->shown, told); }
    for (int k = 0; k < 2; ++k) { play("in two places", (struct how){ .elsewhere = 2, .compressed = k * 2, .buffers = 3 - !k }, 45); const int ok = quiet() && !ended && c->shown > 500; check(ok, k ? "and with compressed pictures (Hades)" : "no place there for all of it: its beginning is enough"); if (!ok) printf("     %u shown\n%s", c->shown, told); }
    play("grows", (struct how){ .no_room = 3 }, 25); { const int ok = quiet() && !ended && c->shown > 500 && last.grows && !last.few; check(ok, "a list that is full and grows for the game (Phantom Blade Zero): it is asked for more"); if (!ok) printf("     %u shown\n%s", c->shown, told); }
    play("no 120", (struct how){ .no120 = 1 }, 25); check(plain("120 Hz"), "a screen without 120 Hz: nothing is shown, the pace is the game's");
    play("no room", (struct how){ .no_room = 1 }, 20); check(plain("no room for our commands"), "no room for the commands: it stops");
    play("short", (struct how){ .no_room = 2, .sends = 4 }, 30); check(plain("too little room for ours"), "a game whose list of commands is too short (Marvel's Wolverine): never asked for more than it has, and left alone");
    for (int k = 0; k < 5; ++k) { play("own list", (struct how){ .no_room = k == 4 ? 4 : 2, .sends = k == 1 ? 2 : 1, .own = k == 2 ? 40 : 0, .thirty = k == 3, .grid = k == 3, .look = k == 4 ? 1 : 0, .compressed = k == 4 ? 2 : 0 }, 45); const int ok = quiet() && !ended && c->mine > 500 && !last.missed && (k == 4 ? c->drawn > 500 : c->shown > 500) && (k != 2 || c->pairs > 300) && (k != 3 || (fps_with > 29 && fps_with < 31)); static const char *const what[] = { "the same, and its lists are seen: ours go behind them in one of our own", "by the call for several lists at once", "with two of ours for each at 40", "at 30, in a game that waits for its picture", "and an old screen" }; check(ok, what[k]); if (!ok) printf("     %u shown, %u drawn, %u own, %u twice, %.1f\n%s", c->shown, c->drawn, c->mine, c->pairs, fps_with, told); }
    play("own list, lost", (struct how){ .no_room = 2, .sends = 3 }, 30); check(!c->wrong && ended && last.missed >= 1 && last.missed <= 4 && strstr(told, "did not come"), "a list that does not come as it did: the picture is shown all the same, and that is the end of ours");
    play("slow", (struct how){ .slow_gpu = 1 }, 60); check(plain("keep up"), "a chip that does not answer: no more work is given to it");
    if (c->commands > 8) { printf("     %u\n", c->commands); check(0, "too much work for a chip that stands still"); }
    play("odd", (struct how){ .odd = 1 }, 110); check(plain("not like the game's"), "a black picture is never shown");
    play("dark", (struct how){ .dark = 1 }, 150); check(plain("do not tell"), "a game that shows nothing yet: it waits, then gives up");
    locked = 1; for (int k = 0; k < 4; ++k) { play("unread", (struct how){ .unread = 1, .look = k > 1 ? 1 : 0, .eight = k & 1 }, 45); const int ok = quiet() && !ended && (k > 1 ? c->drawn > 500 : c->shown > 500) && strstr(told, "the chip looks at them") && strstr(told, k & 1 ? "8 bits" : "10 bits"); check(ok, k > 1 ? "and an old screen in such a game" : "pictures the processor may not read (Cyberpunk 2077): the chip looks at them"); if (!ok) printf("     %u shown, %u drawn\n%s", c->shown, c->drawn, told); } locked = 0;
    play("dear", (struct how){ .cost = 2 }, 60); check(plain("too much"), "a game it costs too much: found before anything is shown");
    play("dear in places", (struct how){ .cost = 2, .late = 1500, .until = 1500, .buffers = 3, .other = 1 }, 240); { const int ok = quiet() && !ended && strstr(told, "ours again") && c->shown > 3000; check(ok, "a heavy place now and then (Kingdom Come): its own pictures there, and ours again after it"); if (!ok) printf("     %u shown, ended %d\n%s", c->shown, ended, told); }
    play("dear later", (struct how){ .cost = 2, .late = 900 }, 330); check(quiet() && ended && (c->hz == 120 ? c->rate == 1 : 1) && strstr(told, "too much") && c->shown, "or later, in a heavier place: the game gets its own speed back"); if (!ended) printf("%s", told);
    static const char *const names_of[] = { "", "CRT-Geom", "CRT-Lottes", "CRT-Easymode", "zfast-CRT", "LCD" };
    for (int look = 1; look <= 5; ++look) {
        play(names_of[look], (struct how){ .look = look, .buffers = look == 4 ? 2 : 3, .eight = look & 1, .again = look == 3 ? 600 : 0 }, 20); char text[96]; snprintf(text, sizeof(text), "%s in a game with %d pictures, on a screen of 120 Hz: every picture is drawn anew, none is added", names_of[look], c->how.buffers);
        const int ok = quiet() && !ended && c->drawn > 500 && !c->shown && c->hz == 120 && c->rate == 1 && c->registrations == (look == 3 ? 2u : 1u) && strstr(told, "costs"); check(ok, text); if (!ok) printf("     drawn %u, small %u, ended %d\n%s", c->drawn, c->smalls, ended, told);
    }
    play("a small picture that is wrong", (struct how){ .look = 2, .odd = 1 }, 260); check(plain("not the game's") && !c->drawn, "an old screen whose small picture is not the game's is never drawn");
    play("old, compressed", (struct how){ .look = 1, .compressed = 1 }, 4); check(plain("compressed") && !c->drawn, "an old screen leaves compressed pictures alone");
    play("old, no room", (struct how){ .look = 1, .no_room = 1 }, 20); check(plain("no room for our commands") && !c->drawn, "... and stops without room for its commands");
    return bad != 0;
}
