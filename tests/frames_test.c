/* helper/frames.c: the commands it makes, run by a model of the chip, are exactly the passes of the plan the picture test measured
 * (tools/fg-quality.sh), on the right images, and nothing is read before what wrote it is finished. */
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include "../helper/frames.h"
#include "../helper/fgng/gpu/ng_gpu.h"
#include "gpu_model.h"
static int bad; static void check(int ok, const char *what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
static struct fg_plan plan; static struct frames f; static int side, at, ten, loose, last, turns; static const uint64_t game[4] = { 0x3010000000ull, 0x3020000000ull, 0x3030000000ull, 0x3040000000ull }; static uint64_t written[64], base, now_at[FG_IMAGES], keys_at[2]; static int pressed; static int writes, unflushed; static uint32_t each; static uint64_t second;
static uint64_t address(const uint32_t *e) { return (uint64_t)e[0] << 8 | (uint64_t)(e[1] & 0xff) << 40; }
static void work(struct gpu *g, const struct job *j) {
    if (at >= last) { g->wrong = "more work than planned"; return; }
    const int more = at == plan.passes[side]; struct fg_pass one = plan.pass[side][more ? at - 1 : at]; const struct fg_pass *const p = &one; ++at; if (more) one.number[12].f = 2.f / 3.f; const struct ngs_header *const s = (const void *)frames_shader[p->shader]; const unsigned char *const t = (const void *)j->table; const struct ngs_binding *b;
    if (j->code & 255 || !same_shader((const void *)j->code, frames_shader[p->shader], (const void *)j->table) || j->across != p->across || j->down != p->down || j->wave32 != (s->wave_size == 32) || j->rsrc[0] != s->rsrc1 || j->rsrc[1] != s->rsrc2 || j->rsrc[2] != s->rsrc3 || memcmp(j->threads, s->workgroup, 12)) g->wrong = "another shader than planned";
    if (unflushed && p->alone && !j->flush) g->wrong = "a group that is not waited for";
    unflushed = !j->flush;
    const uint32_t *const n = (const void *)(t + ng_shader_binding(s, 0)->offset); if (memcmp((const void *)(n[0] | (uint64_t)(n[1] & 0xffff) << 32), p->number, sizeof(p->number)) || n[2] != sizeof(p->number) / 16) g->wrong = "other numbers than planned";
    for (int k = 0; k <= p->inputs; ++k) {
        const int im = k < p->inputs ? p->input[k] : p->output; if (!(b = ng_shader_binding(s, k < p->inputs ? 1u + (unsigned)k : 16u))) continue;
        const uint32_t *const e = (const void *)(t + b->offset); const struct fg_image *const i = &plan.image[im]; const uint32_t w = ((e[1] >> 30) | (e[2] & 0xfff) << 2) + 1, h = (e[2] >> 14 & 0x3fff) + 1, format = e[1] >> 20 & 0x1ff, tile = e[3] >> 20 & 31;
        static const uint32_t want[] = { 56, 1, 13, 71 };
        const int packed = pressed && im < FG_OURS; if (e[6] != (packed ? 0x690000u | (uint32_t)(keys_at[im] >> 8 & 0xff) << 24 : 0) || e[7] != (packed ? (uint32_t)(keys_at[im] >> 16) : 0)) g->wrong = "its keys are said wrongly";
        if (address(e) != (more && k == p->inputs ? second : now_at[im]) || w != i->width || h != i->height || format != (i->format == FG_COLOUR && ten ? 50 : want[i->format]) || tile != (i->format == FG_COLOUR ? 27 : 0)) g->wrong = "another image than planned";
        for (int q = 0; q < writes; ++q) if (written[q] == address(e)) loose = 1;      /* (read or written again before a barrier) */
    }
    written[writes++] = more ? second : now_at[p->output];
}
static void barrier(struct gpu *g) { (void)g; if (unflushed) loose = 1; writes = 0; }
int main(void) {
    unsigned char *const block = mmap((void *)0x200000000ull, FRAMES_HEAD, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0); if (block != (void *)0x200000000ull) { puts("FAIL no place"); return 1; }
    base = (uint64_t)block; static const uint32_t sizes[][2] = { { 3840, 2160 }, { 2560, 1440 }, { 1920, 1080 }, { 3200, 1800 }, { 1280, 720 }, { 3414, 1922 } }; int all = 1;
    static const uint64_t keys[4] = { 0x3110012300ull, 0x3110045600ull, 0x3110078900ull, 0x31100abc00ull }; const struct frames_tight tight = { keys, 0x208, 1 };
    for (pressed = 0; pressed < 2; ++pressed) for (each = 1; each <= 2; ++each) for (int kind = 2; kind <= 5; ++kind) for (int z = 0; z < 6; ++z) for (ten = 0; ten < 2; ++ten) {
        turns = kind == 5; const int count = turns ? 3 : kind; const uint32_t own = turns ? 2 : (uint32_t)count; const uint64_t one = frames_picture(sizes[z][0], sizes[z][1]), whole = frames_bytes(sizes[z][0], sizes[z][1], own * each), ours = base + FRAMES_HEAD;
        fg_plan_make(&plan, sizes[z][0], sizes[z][1]); const int e = frames_build(sizes[z][0], sizes[z][1], base, base + FRAMES_HEAD, game, (uint32_t)count, own, each, ten, pressed ? &tight : NULL, block + FRAMES_MADE, &f); if (e) { printf("     %ux%u, %d pictures: %d\n", sizes[z][0], sizes[z][1], count, e); all = 0; continue; }
        for (int i = 0; i < plan.images; ++i) for (int k = 0; k < i; ++k) { const struct fg_image *const a = &plan.image[i], *const b = &plan.image[k]; static const uint32_t bytes[] = { 4, 1, 2, 8 }; const uint64_t na = i < 4 ? one : (uint64_t)((a->width * bytes[a->format] + 255) / 256 * 256) * a->height, nb = k < 4 ? one : (uint64_t)((b->width * bytes[b->format] + 255) / 256 * 256) * b->height;
            if ((i < 4 || k < 4) && !(i >= 4 && k >= 2)) continue;     /* (whose they are changes: below) */
            if (i >= 4 && k >= 2 && k < 4) { if (f.image[i] < ours + (uint64_t)own * each * one) all = 0; continue; }
            if (f.image[i] < f.image[k] + nb && f.image[k] < f.image[i] + na) all = 0;
            if (i >= 2 && (f.image[i] < base + FRAMES_HEAD || f.image[i] + na > base + whole)) all = 0; }
        uint32_t value = 0xfffffff0u; *(uint32_t *)(void *)(block + FRAMES_FENCE) = value; *(uint32_t *)(void *)(block + FRAMES_DONE) = value;     /* (the counters go round) */
        for (int turn = 0; turn < 14; ++turn) {
            struct gpu g = { 0 }; static uint32_t w[8192]; side = turn & 1; const int now = turn % count, before = (now + count - 1) % count; const struct frames_run *const r = &f.run[count & 1 && side ? now + count : now];
            if (count & 1 ? 0 : (now & 1) != side) all = 0;
            memcpy(now_at, f.image, sizeof(now_at)); now_at[FG_GAME + side] = game[now]; now_at[FG_GAME + (side ^ 1)] = game[before]; keys_at[side] = keys[now]; keys_at[side ^ 1] = keys[before]; now_at[FG_OURS + side] = ours + (uint64_t)(turns ? side : now) * one; second = now_at[FG_OURS + side] + (uint64_t)own * one; const int full = turn > 1, both = full && each == 2 && turn > 6; const uint32_t n = both ? r->words_more : full ? r->words_all : r->words_first, m = both ? r->marks_more : full ? r->marks_all : r->marks_first; if (*(const float *)f.when[count & 1 && side ? now + count : now] != .5f) all = 0; const uint32_t *const marks = (const void *)r->marks;
            memcpy(w, (const void *)r->words, n * 4); for (uint32_t i = 0; i < m; ++i) w[marks[i] & 0xffff] = value + (marks[i] >> 16);
            value += r->raise; at = 0; last = full ? plan.passes[side] + both : plan.first[side]; writes = 0; loose = 0; unflushed = 0; g.work = work; g.barrier = barrier; gpu_run(&g, w, n);
            if (g.wrong || at != last || loose || g.open || (full && (both || each == 1) && *(uint32_t *)(void *)(block + FRAMES_DONE) != value)) { printf("     %d pictures, %ux%u, %d bits, side %d: %s, %d of %d%s\n", count, sizes[z][0], sizes[z][1], ten ? 10 : 8, side, g.wrong ? g.wrong : "-", at, last, loose ? ", loose" : ""); all = 0; }
            if (full && ((uint64_t *)(void *)(block + FRAMES_CLOCK))[1] <= ((uint64_t *)(void *)(block + FRAMES_CLOCK))[0]) all = 0;
        }
    }
    check(all, "the commands are the planned passes, in order, each after what it reads is finished; no two images share memory; with two, three and four pictures, or three and two of ours, compressed or not");
    check(frames_build(3840, 2176, base, base + FRAMES_HEAD, game, 2, 2, 1, 1, NULL, block + FRAMES_MADE, &f) == FRAMES_SIZE && frames_build(3840, 2160, base, base + FRAMES_HEAD, game, 5, 5, 1, 1, NULL, block + FRAMES_MADE, &f) == FRAMES_SIZE && frames_build(320, 240, base, base + FRAMES_HEAD, game, 2, 2, 1, 1, NULL, block + FRAMES_MADE, &f) == FRAMES_SIZE && frames_build(3840, 2160, base + 0x8000, base + 0x8000 + FRAMES_HEAD, game, 2, 2, 1, 1, NULL, block + FRAMES_MADE, &f) == FRAMES_PLACE && frames_build(3840, 2160, 0x300000000ull, 0x300000000ull + FRAMES_HEAD, game, 2, 2, 1, 1, NULL, block + FRAMES_MADE, &f) == FRAMES_OK && frames_build(3840, 2160, 0x4100000000ull, 0x4100000000ull + FRAMES_HEAD, game, 2, 2, 1, 1, NULL, block + FRAMES_MADE, &f) == FRAMES_SHADER, "a size or a place it is not made for is refused");
    /* the panel's dots are read one by one: the buffer is described in bytes (the last word's bits 28 and 29: 3), not in pieces; and all of it goes into a list of 2048 words */
    frames_panel(1); check(frames_build(3840, 2160, base, base + FRAMES_HEAD, game, 2, 2, 2, 1, NULL, block + FRAMES_MADE, &f) == FRAMES_OK && f.panel && f.run[0].words_more < 1500, "with the panel there are few enough commands"); printf("     %u, %u with two of ours\n", f.run[0].words_all, f.run[0].words_more);
    { const uint32_t *const e = (const void *)(f.panel - 16 - 0x400 + 0x900 + ng_shader_binding((const void *)frames_panel_shader, 0)->offset); check((e[0] | (uint64_t)(e[1] & 0xffff) << 32) == f.panel - 16 && !(e[1] >> 16) && e[2] == 1040 && (e[3] >> 28 & 3) == 3, "its dots can be read one by one"); } frames_panel(0);
    static uint32_t p[4096]; const int n = 4096; int k = 0; srand(1);
#define FILL(e) for (int i = 0; i < n; ++i) { const uint32_t r = (uint32_t)rand(), q = (uint32_t)i; (void)r; (void)q; p[i] = (e); }
    FILL(0xff000000u | (r & 0xffffff)); k += frames_bits(p, n) == 8; FILL(0xc0000000u | (r & 0x3fffffff)); k += frames_bits(p, n) == 10; FILL(0xc0000000u | (r & 0xfffff)); k += frames_bits(p, n) == 10; FILL(r & 0x3fffffff); k += frames_bits(p, n) == 10; FILL(0xff808080u); k += frames_bits(p, n) == 0; FILL(0); k += frames_bits(p, n) == 0; FILL(q < 4000 ? 0xc0000000u : 0xc0001234u + q); k += frames_bits(p, n) == 0; FILL(r); k += frames_bits(p, n) == 0; FILL(r << 24 | (60 + q / 32) << 16 | (90 + q / 40) << 8 | (200 - q / 50)); k += frames_bits(p, n) == 8; FILL(r << 30 | (700 - q / 9) << 20 | (300 + q / 7) << 10 | (100 + q / 5)); k += frames_bits(p, n) == 10;
    check(k == 10, "8 or 10 bits a colour: told from the pixels, or left open");
    return bad != 0;
}
