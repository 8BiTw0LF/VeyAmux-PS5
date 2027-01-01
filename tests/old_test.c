/* The CRT looks for PS4 games, on this PC: the commands and tables of helper/frames.c, and the shaders compiled for that chip, run by a model of it (gcn.h) on
 * pictures that lie as a PS4's and a PS4 Pro's do. What comes out has to be the same in every layout, and look like the picture that went in.
 *   old_test PICTURE.ppm PREFIX   compares each look with PREFIX1.ppm..PREFIX5.ppm, as Vulkan drew them from the same shaders. SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdlib.h>
#include <sys/mman.h>
#include "gcn.h"
static int bad; static void check(int ok, const char *what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
static unsigned char *load(const char *name, uint32_t *w, uint32_t *h) { FILE *f = fopen(name, "rb"); if (!f || fscanf(f, "P6 %u %u 255", w, h) != 2) { printf("no %s\n", name); exit(1); } fgetc(f); unsigned char *p = malloc((size_t)*w * *h * 3); if (fread(p, 3, (size_t)*w * *h, f) != (size_t)*w * *h) exit(1); fclose(f); return p; }
static struct gcn_image screen(uint64_t at, const struct frames_old *as) { struct gcn_image i = { at, as->width, as->height, (uint32_t)as->ten, 0, *as }; return i; }
int main(int argc, char **argv) {
    unsigned char *const block = mmap((void *)0x280000000ull, FRAMES_CRT_BYTES, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0), *const picture = mmap((void *)0x300000000ull, 0x2200000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE | MAP_NORESERVE, -1, 0);
    if (block != (void *)0x280000000ull || picture != (void *)0x300000000ull) { puts("FAIL no place"); return 1; }
    const uint64_t base = (uint64_t)block, at = (uint64_t)picture; struct frames f; const int full = argc > 2; uint32_t w = 1280, h = 720; unsigned char *from = full ? load(argv[1], &w, &h) : NULL; static const char *const names[] = { "", "CRT-Geom", "CRT-Lottes", "CRT-Easymode", "zfast-CRT", "LCD" };
    for (int look = 1; look < FRAMES_LOOKS; ++look) {
        static uint32_t *first; int same = 1; const char *wrong = NULL; float mean[2] = { 0, 0 }, worst = 0; double apart = 0; uint32_t over = 0; if (!first) first = malloc(3840 * 2160 * 4);
        for (int way = 0; way < (!full && (look == 1 || look == 4) ? 3 : 1); ++way) {    /* as a PS4's, a PS4 Pro's, and row by row */
            const struct frames_old as = { w, h, w, way < 2, way == 1, 0, way == 1 }; const struct gcn_image im = screen(at, &as);
            for (uint32_t y = 0; y < h; ++y) for (uint32_t x = 0; x < w; ++x) { const unsigned char *const p = from ? from + ((size_t)y * w + x) * 3 : NULL; *gcn_pixel(&im, x, y) = p ? 0xff000000u | (uint32_t)p[2] << 16 | (uint32_t)p[1] << 8 | p[0] : 0xff000000u | (x * 200 / w + 30) << 16 | (y * 180 / h + 40) << 8 | ((x / 40 + y / 40) & 1 ? 200 : 90); }
            const uint64_t two[2] = { at, at }; const int e = frames_crt_old(look, &as, base, two, 2, block + FRAMES_MADE, &f); if (e) { printf("     %d\n", e); wrong = "not laid out"; break; }
            memset(block, 0, 0x200); for (int turn = 0; turn < 2; ++turn) {       /* first only the small picture, then all */
                static uint32_t words[2048]; struct old_gpu g = { .runs = 1, .beside = way == 1 }; const struct frames_run *const r = &f.run[turn]; const uint32_t n = turn ? r->words_all : r->words_first, m = turn ? r->marks_all : r->marks_first, value = (uint32_t)turn * r->raise; memcpy(words, (const void *)r->words, n * 4); const uint32_t *const marks = (const void *)r->marks;
                for (uint32_t i = 0; i < m; ++i) words[marks[i] & 0xffff] = value + (marks[i] >> 16);
                old_run(&g, words, n); if (g.wrong) { printf("     %s, word %u of the shader\n", g.wrong, g.chip.at); wrong = g.wrong; } if (g.jobs != turn + 1 || !g.fresh || *(uint32_t *)(void *)(block + FRAMES_DONE) != value + (turn ? r->raise : r->raise - 1)) wrong = "not finished as planned";
                if (!turn && *gcn_pixel(&im, 5, 5) >> 24 != 0xff) wrong = "the game's picture was touched too soon";
            }
            for (uint32_t y = 0; y < h; ++y) for (uint32_t x = 0; x < w; ++x) { const uint32_t v = *gcn_pixel(&im, x, y); if (!way) { first[y * w + x] = v; mean[0] += (float)(v >> 8 & 255) / (float)(w * h); } else for (int k = 0; k < 32; k += 8) { const int d = (int)(v >> k & 255) - (int)(first[y * w + x] >> k & 255); if (d > 1 || d < -1) same = 0; } }
        }
        char text[200]; snprintf(text, sizeof(text), "%s on the PS4's chip: finished, in order, the same in every layout (brightness %.0f)", names[look], (double)mean[0]); if (wrong) printf("     %s\n", wrong); if (!same) printf("     the layouts differ\n");
        check(!wrong && same && mean[0] > 20 && mean[0] < 200, text);
        if (full) {
            char name[300]; uint32_t w2, h2; snprintf(name, sizeof(name), "%s%d.ppm", argv[2], look); unsigned char *const want = load(name, &w2, &h2); if (w2 != w || h2 != h) return 1;
            for (size_t i = 0; i < (size_t)w * h; ++i) for (int k = 0; k < 3; ++k) { const float d = fabsf((float)(first[i] >> (8 * k) & 255) - (float)want[i * 3 + (size_t)k]); apart += d; if (d > worst) worst = d; over += d > 4; }
            printf("     against Vulkan: %.4f of 255 apart on average, at most %.0f, %.4f %% more than 4\n", apart / (w * h * 3.), (double)worst, over * 100. / (w * h * 3.)); check(apart / (w * h * 3.) < .5 && over < w * h * 3 / (look == 5 ? 200 : 1000), "the same picture as Vulkan draws with these shaders"); free(want);
        }
    }
    const struct frames_old odd[] = { { 1920, 1080, 1984, 1, 0, 0, 0 }, { 1920, 1080, 1900, 0, 0, 0, 0 }, { 640, 480, 640, 1, 0, 0, 0 }, { 3840, 2400, 3840, 1, 1, 0, 0 } }; int all = 1; const uint64_t one = at, off = at + 0x4000;
    for (int i = 0; i < 4; ++i) all &= frames_crt_old(1, &odd[i], base, &one, 1, block + FRAMES_MADE, &f) == FRAMES_SIZE; const struct frames_old good = { 1920, 1080, 1920, 1, 1, 1, 0 };
    all &= frames_crt_old(1, &good, base, &off, 1, block + FRAMES_MADE, &f) == FRAMES_PLACE && frames_crt_old(1, &good, base + 0x10000000000ull, &one, 1, block + FRAMES_MADE, &f) != FRAMES_OK && frames_crt_old(0, &good, base, &one, 1, block + FRAMES_MADE, &f) == FRAMES_SIZE && frames_crt_old(6, &good, base, &one, 1, block + FRAMES_MADE, &f) == FRAMES_SIZE && frames_crt_old(2, &good, base, &one, 1, block + FRAMES_MADE, &f) == FRAMES_OK;
    check(all, "sizes and places it is not made for are refused"); return bad != 0;
}
