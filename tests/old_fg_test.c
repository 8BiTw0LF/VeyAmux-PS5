/* Frame generation and upscaling for PS4 games, on this PC: the commands and tables of helper/frames.c (frames_build_old), run by a model of that chip (gcn.h).
 *   old_fg_test                                   made-up pictures that move: what comes out lies between them, in each layout
 *   old_fg_test 0..3                              one of them
 *   old_fg_test A.ppm B.ppm WANT.ppm [OUT.ppm]    A was shown, B follows: against what Vulkan makes of them (tools/fg-quality.sh). SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdlib.h>
#include <sys/mman.h>
#include "gcn.h"
static int bad; static void check(int ok, const char *what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
static uint32_t W = 1280, H = 720; static uint64_t base, far; static struct frames f; static struct old_gpu g = { .runs = 1 };       /* (its shaders are run) */
static unsigned char *load(const char *name) { FILE *const o = fopen(name, "rb"); uint32_t w, h; if (!o || fscanf(o, "P6 %u %u 255", &w, &h) != 2) { printf("no %s\n", name); exit(1); } fgetc(o); W = w; H = h; unsigned char *const p = malloc((size_t)w * h * 3); if (fread(p, 3, (size_t)w * h, o) != (size_t)w * h) exit(1); fclose(o); return p; }
static struct gcn_image as_image(uint64_t at, const struct frames_old *as, uint32_t w, uint32_t h, uint32_t pitch) { struct gcn_image i = { .at = at, .width = w, .height = h, .ten = (uint32_t)as->ten, .as = *as }; i.as.width = w; i.as.height = h; i.as.pitch = pitch; return i; }
static uint32_t rgb(const struct gcn_image *i, uint32_t x, uint32_t y) { const uint32_t v = *gcn_pixel(i, x, y); return i->ten ? (v >> 2 & 255) | (v >> 12 & 255) << 8 | (v >> 22 & 255) << 16 : v & 0xffffff; }
static void set(const struct gcn_image *i, uint32_t x, uint32_t y, uint32_t r, uint32_t gr, uint32_t b) { *gcn_pixel(i, x, y) = i->ten ? 3u << 30 | (b * 1023 / 255) << 20 | (gr * 1023 / 255) << 10 | r * 1023 / 255 : 0xff000000u | b << 16 | gr << 8 | r; }
static const char *play(int program, int whole) {
    static uint32_t words[4096], value; const struct frames_run *const r = &f.run[program]; const uint32_t n = whole ? r->words_all : r->words_first, m = whole ? r->marks_all : r->marks_first, *const marks = (const void *)r->marks; memcpy(words, (const void *)r->words, n * 4);
    for (uint32_t i = 0; i < m; ++i) words[marks[i] & 0xffff] = value + (marks[i] >> 16);
    value += r->raise; g.flushed = g.waited = g.fresh = g.settled = 0; g.wrong = NULL; g.chip.wrong = NULL; g.jobs = 0; old_run(&g, words, n); if (g.wrong) printf("     %s: job %d, word %u of the shader, setting 20c %x\n", g.wrong, g.jobs, g.chip.at, g.reg[0x20c]); return g.wrong ? g.wrong : g.fresh ? NULL : "shown before it is in memory";
}
static uint32_t made_up(uint32_t x, uint32_t y, int t, int k) { const uint32_t u = x + (uint32_t)t * 6; const float v = 110 + 50 * sinf((float)u * .043f + (float)k) * cosf((float)y * .051f) + ((u / 24 + y / 24) & 1 ? 38.f : 0.f) + 18 * sinf((float)(u + y * 3) * .19f); return (uint32_t)(v < 0 ? 0 : v > 255 ? 255 : v); }
int main(int argc, char **argv) {
    const size_t room = 0x18000000; unsigned char *const block = mmap((void *)0x280000000ull, room, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE | MAP_NORESERVE, -1, 0), *const pictures = mmap((void *)0x300000000ull, 0x8000000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE | MAP_NORESERVE, -1, 0);
    if (block != (void *)0x280000000ull || pictures != (void *)0x300000000ull) { puts("FAIL no place"); return 1; }
    base = (uint64_t)block; far = base + FRAMES_HEAD; const uint64_t picture[4] = { 0x300000000ull, 0x302000000ull, 0x304000000ull, 0x306000000ull };
    unsigned char *a = NULL, *b = NULL, *want = NULL; if (argc > 3) { a = load(argv[1]); b = load(argv[2]); want = load(argv[3]); }
    for (int way = argc == 2 ? atoi(argv[1]) : getenv("ONLY_PANEL") ? 9 : 0; way < (argc > 3 ? 1 : argc == 2 ? atoi(argv[1]) + 1 : 4); ++way) {   /* as on a PS4; a PS4 Pro, 10 bits, three pictures, large; row by row; a PS4, large */
        const struct frames_old as = { W, H, (W + 127) & ~127u, way != 2, way == 1, way == 1, way & 1 }; g.beside = way & 1; const uint32_t count = way == 1 ? 3 : 2; const int large = way == 1 || way == 3; char text[200];
        const int e = frames_build_old(&as, large, base, far, picture, count, block + FRAMES_MADE, &f); if (e) { printf("     %d\n", e); check(0, "laid out"); continue; }
        printf("     %zu bytes, %u and %u words, %u marks, block %u KiB\n", f.size, f.run[0].words_first, f.run[0].words_all, f.run[0].marks_all, frames_old_bytes(W, H, as.pitch, count, large) >> 10); memset(block, 0, 0x200); const char *wrong = NULL;
        struct gcn_image im[4]; for (uint32_t i = 0; i < count; ++i) im[i] = as_image(picture[i], &as, W, H, as.pitch);
        for (int t = 0; t < 2; ++t) for (uint32_t y = 0; y < H; ++y) for (uint32_t x = 0; x < W; ++x) { const unsigned char *const p = a ? (t ? b : a) + ((size_t)y * W + x) * 3 : NULL; if (p) set(&im[t], x, y, p[0], p[1], p[2]); else set(&im[t], x, y, made_up(x, y, t * 2, 0), made_up(x, y, t * 2, 1), made_up(x, y, t * 2, 2)); }
        wrong = play(0, 0); const uint64_t early = f.large ? *(uint64_t *)f.large : 0; if (!wrong) wrong = play(count == 3 ? 4 : 1, 1); (void)early;
        const uint32_t w = large ? f.width : W, h = large ? f.height : H, pitch = large ? f.pitch : as.pitch; const uint64_t one = large ? frames_old_picture(f.pitch, f.height) : frames_old_picture(as.pitch, H); const struct gcn_image mid = as_image((large ? f.large : f.image[FG_OURS]) + one, &as, w, h, pitch), own = large ? as_image(f.large + (uint64_t)(count + 1) * one, &as, w, h, pitch) : im[1];
        double off = 0, still = 0, self = 0; uint32_t over = 0; const uint32_t part = w / W; for (uint32_t y = 0; y < h && !wrong; ++y) for (uint32_t x = 0; x < w; ++x) { const uint32_t v = rgb(&mid, x, y), o = rgb(&own, x, y); for (int k = 0; k < 3; ++k) {
            const uint32_t sx = x / part, sy = y / part; const double t1 = want ? want[((size_t)sy * W + sx) * 3 + (size_t)k] : made_up(sx, sy, 1, k), t0 = a ? a[((size_t)sy * W + sx) * 3 + (size_t)k] : made_up(sx, sy, 0, k), own1 = b ? b[((size_t)sy * W + sx) * 3 + (size_t)k] : made_up(sx, sy, 2, k), d = fabs((double)(v >> (8 * k) & 255) - t1); off += d; still += fabs(t0 - t1); self += fabs((double)(o >> (8 * k) & 255) - own1); over += d > 4; } }
        const double all = 3. * w * h; off /= all; still /= all; self /= all; printf("     ours is %.3f of 255 from it, the picture before %.3f; the game's own %.3f; %.3f %% more than 4\n", off, still, self, over * 100. / all);
        if (argc > 4) { FILE *const o = fopen(argv[4], "wb"); fprintf(o, "P6 %u %u 255\n", w, h); for (uint32_t y = 0; y < h; ++y) for (uint32_t x = 0; x < w; ++x) { const uint32_t v = rgb(&mid, x, y); fwrite(&v, 1, 3, o); } fclose(o); }
        snprintf(text, sizeof(text), "%s%s, on the PS4's chip: finished, in order%s", way == 1 ? "a PS4 Pro's pictures, 10 bits, three of them" : way == 2 ? "pictures row by row" : "a PS4's pictures", large ? ", made as large as the screen" : "", want ? ", as Vulkan makes them" : ", and between the two");
        check(!wrong && (want ? off < .6 && over < all / 100 : off < still * (large ? .5 : .3) && self < (large ? 6 : 1)), text);
    }
    for (int large = 0; large < 2 && argc == 1; ++large) {      /* the small panel, over ours and the game's own: there, and nowhere else */
        const struct frames_old as = { W, H, (W + 127) & ~127u, 1, 0, 0, large }; g.beside = large; frames_panel(1); const char *wrong = frames_build_old(&as, large, base, far, picture, 3, block + FRAMES_MADE, &f) ? "not laid out" : NULL; frames_panel(0); uint32_t in[4] = { 0 }, out[4] = { 0 };
        struct gcn_image im[3]; for (uint32_t i = 0; i < 3; ++i) im[i] = as_image(picture[i], &as, W, H, as.pitch);
        if (!wrong) for (uint32_t i = 0; i < 128; ++i) ((uint32_t *)f.panel)[i] = 0xffffffffu;      /* (every dot white) */
        for (int alone = 0; alone < 2 && !wrong; ++alone) {
            for (int t = 0; t < 2; ++t) for (uint32_t y = 0; y < H; ++y) for (uint32_t x = 0; x < W; ++x) set(&im[t], x, y, 90, 60, 30);
            if (alone) wrong = play(6 + 1, 1); else { wrong = play(0, 0); if (!wrong) wrong = play(4, 1); }
            const uint32_t w = large ? f.width : W, h = large ? f.height : H, s = h < 1080 ? 2 : h / 540; const uint64_t one = frames_old_picture(large ? f.pitch : as.pitch, h);
            const struct gcn_image ours = as_image((large ? f.large : f.image[FG_OURS]) + one, &as, w, h, large ? f.pitch : as.pitch), own = large ? as_image(f.large + 4 * one, &as, w, h, f.pitch) : im[1];
            for (int k = 0; k < 2 && !wrong; ++k) { const struct gcn_image *const p = k ? &own : &ours; if (alone && !k) continue; for (uint32_t y = 0; y < 60 * s; ++y) for (uint32_t x = 0; x < 170 * s; ++x) { const int there = x >= 16 * s && x < 144 * s && y >= 16 * s && y < 48 * s, white = (rgb(p, x, y) & 255) > 200; if (there) in[alone * 2 + k] += !white; else out[alone * 2 + k] += (rgb(p, x, y) & 255) != 90; } }
        }
        for (int k = 0; k < 4; ++k) if (in[k] || out[k]) { printf("     %d: %u missing, %u where there should be none\n", k, in[k], out[k]); wrong = "a panel that is not whole"; }
        if (wrong) printf("     %s\n", wrong);
        check(!wrong, large ? "the panel over large pictures, with ours and without" : "the panel over ours and over the game's own, and alone");
    }
    if (argc == 1) { const struct frames_old good = { 1920, 1080, 1920, 1, 0, 0, 0 }, huge = { 3840, 2160, 3840, 1, 1, 1, 0 }, odd = { 1920, 1080, 1984, 1, 0, 0, 0 }; uint64_t off[2] = { picture[0], picture[1] + 0x100 };
        check(frames_build_old(&good, 1, base, far, picture, 4, block + FRAMES_MADE, &f) == FRAMES_OK && frames_build_old(&huge, 0, base, far, picture, 3, block + FRAMES_MADE, &f) == FRAMES_OK && frames_build_old(&huge, 1, base, far, picture, 2, block + FRAMES_MADE, &f) == FRAMES_SIZE && frames_build_old(&odd, 0, base, far, picture, 2, block + FRAMES_MADE, &f) == FRAMES_SIZE && frames_build_old(&good, 0, base, far, picture, 1, block + FRAMES_MADE, &f) == FRAMES_SIZE &&
            frames_build_old(&good, 0, base, far, off, 2, block + FRAMES_MADE, &f) == FRAMES_PLACE && frames_build_old(&good, 0, base + 0x10000000000ull, far, picture, 2, block + FRAMES_MADE, &f) == FRAMES_SHADER, "1920 x 1080 with four pictures and 3840 x 2160 have room; what it is not made for is refused"); }
    return bad != 0;
}
