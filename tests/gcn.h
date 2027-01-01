/* The PS4's graphics chip for the tests: runs compiled compute shaders (AMD GFX7) for real, on pictures in memory laid out as that console's. Only what
 * our shaders use is here; anything else is an error. From AMD's public "Sea Islands Series Instruction Set Architecture". SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../helper/frames.h"
struct gcn { const char *wrong; int line; /* its groups are 64 in a row */ uint32_t at; uint64_t instructions; };
struct gcn_wave { uint32_t lds[8192]; uint32_t s[128]; uint32_t v[256][64]; uint64_t exec, vcc; uint32_t scc, m0; };
static inline float gcn_f(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
static inline uint32_t gcn_u(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static uint32_t gcn_s(struct gcn *g, struct gcn_wave *w, uint32_t n, uint32_t literal) {      /* a scalar operand */
    static const float c[] = { .5f, -.5f, 1.f, -1.f, 2.f, -2.f, 4.f, -4.f };
    if (n < 104) return w->s[n]; if (n == 106) return (uint32_t)w->vcc; if (n == 107) return (uint32_t)(w->vcc >> 32); if (n == 124) return w->m0; if (n == 126) return (uint32_t)w->exec; if (n == 127) return (uint32_t)(w->exec >> 32);
    if (n >= 128 && n <= 192) return n - 128; if (n >= 193 && n <= 208) return (uint32_t)-(int32_t)(n - 192); if (n >= 240 && n < 248) return gcn_u(c[n - 240]); if (n == 253) return w->scc; if (n == 255) return literal;
    g->wrong = "an operand that is not known"; return 0;
}
static uint64_t gcn_s2(struct gcn *g, struct gcn_wave *w, uint32_t n, uint32_t literal) { if (n >= 128) { const uint32_t v = gcn_s(g, w, n, literal); return n <= 208 ? (uint64_t)(int64_t)(int32_t)v : v; } return gcn_s(g, w, n, 0) | (uint64_t)gcn_s(g, w, n + 1, 0) << 32; }
static void gcn_to(struct gcn *g, struct gcn_wave *w, uint32_t n, uint32_t v) { if (n < 104) w->s[n] = v; else if (n == 106) w->vcc = (w->vcc & ~0xffffffffull) | v; else if (n == 107) w->vcc = (w->vcc & 0xffffffffull) | (uint64_t)v << 32; else if (n == 124) w->m0 = v; else if (n == 126) w->exec = (w->exec & ~0xffffffffull) | v; else if (n == 127) w->exec = (w->exec & 0xffffffffull) | (uint64_t)v << 32; else g->wrong = "a result that has no place"; }
static void gcn_to2(struct gcn *g, struct gcn_wave *w, uint32_t n, uint64_t v) { gcn_to(g, w, n, (uint32_t)v); gcn_to(g, w, n + 1, (uint32_t)(v >> 32)); }
struct gcn_image { uint64_t at; uint32_t width, height, ten, kind;      /* kind: 0 a picture, 1 R8, 2 R16F, 3 RGBA16F */ struct frames_old as; };
static struct gcn_image gcn_image(struct gcn *g, const uint32_t *t) {
    struct gcn_image i; memset(&i, 0, sizeof(i)); const uint32_t kind = t[1] >> 20 & 63, number = t[1] >> 26 & 15, one = (t[3] & 0xfff) == (4u | 1u << 9), tile = t[3] >> 20 & 31; i.at = (uint64_t)t[0] << 8 | (uint64_t)(t[1] & 0xff) << 40; i.width = (t[2] & 0x3fff) + 1; i.height = (t[2] >> 14 & 0x3fff) + 1; i.ten = kind == 9;
    i.as = (struct frames_old){ i.width, i.height, (t[4] >> 13 & 0x3fff) + 1, tile == 10, t[6] >> 24 & 1, kind == 9, 0 };
    i.kind = kind == 1 && !number && one ? 1 : kind == 2 && number == 7 && one ? 2 : kind == 12 && number == 7 ? 3 : 0;
    if (i.kind) { static const uint32_t least[4] = { 0, 256, 128, 64 }; if (tile != 8 || t[3] >> 28 != 9 || (i.kind == 3 && (t[3] & 0xfff) != (4u | 5u << 3 | 6u << 6 | 7u << 9)) || t[3] >> 12 & 0xff || t[5] || t[6] || t[7] || i.as.pitch < i.width || i.as.pitch % least[i.kind] || !i.at) g->wrong = "a working image that is described wrongly"; return i; }
    if ((kind != 9 && kind != 10) || number || (tile != 10 && tile != 8) || t[3] >> 28 != 9 || (t[3] & 0xfff) != (4u | 5u << 3 | 6u << 6 | 7u << 9) || t[3] >> 12 & 0xff || t[5] || t[7] || t[6] & ~(1u << 24) || i.as.pitch < i.width) g->wrong = "an image that is described wrongly"; return i;
}
static uint32_t *gcn_pixel(const struct gcn_image *i, uint32_t x, uint32_t y) {      /* (the order of the 64 pixels in a tiled piece: x and y bits by turns, x first) */
    if (!i->as.tiled) return (uint32_t *)(i->at + frames_old_at(&i->as, x, y));
    const uint32_t p = (x & 1) | (y & 1) << 1 | (x >> 1 & 1) << 2 | (y >> 1 & 1) << 3 | (x >> 2 & 1) << 4 | (y >> 2 & 1) << 5; return (uint32_t *)(i->at + frames_old_at(&i->as, x, y)) + p;
}
static float gcn_half(uint16_t h) { const uint32_t e = h >> 10 & 31, m = h & 1023; const float v = !e ? ldexpf((float)m, -24) : e == 31 ? (m ? NAN : INFINITY) : ldexpf((float)(m + 1024), (int)e - 25); return h >> 15 ? -v : v; }
static uint16_t gcn_to_half(float f) { const uint32_t u = gcn_u(f), sign = u >> 16 & 0x8000; const float a = fabsf(f); if (isnan(f)) return 0x7e00; if (a >= 65520.f) return (uint16_t)(sign | 0x7c00); if (a < 6.103515625e-05f) return (uint16_t)(sign | (uint32_t)nearbyintf(a * 16777216.f)); int e; const float m = frexpf(a, &e); uint32_t n = (uint32_t)nearbyintf(m * 2048.f); if (n == 2048) { n = 1024; ++e; } return (uint16_t)(sign | (((uint32_t)(e + 14) << 10) + (n - 1024))); }
static void *gcn_place(const struct gcn_image *i, uint32_t x, uint32_t y) { static const uint32_t bytes[4] = { 4, 1, 2, 8 }; return (void *)(i->at + ((uint64_t)y * i->as.pitch + x) * bytes[i->kind]); }
static void gcn_read(const struct gcn_image *i, uint32_t x, uint32_t y, float out[4]) {
    out[1] = out[2] = 0; out[3] = 1;
    if (i->kind == 1) out[0] = (float)*(uint8_t *)gcn_place(i, x, y) / 255.f; else if (i->kind == 2) out[0] = gcn_half(*(uint16_t *)gcn_place(i, x, y)); else { const uint16_t *const h = gcn_place(i, x, y); for (int k = 0; k < 4; ++k) out[k] = gcn_half(h[k]); }
}
static void gcn_texel(const struct gcn_image *i, int x, int y, float out[4]) {
    x = x < 0 ? 0 : x >= (int)i->width ? (int)i->width - 1 : x; y = y < 0 ? 0 : y >= (int)i->height ? (int)i->height - 1 : y; if (i->kind) { gcn_read(i, (uint32_t)x, (uint32_t)y, out); return; } const uint32_t v = *gcn_pixel(i, (uint32_t)x, (uint32_t)y);
    if (i->ten) { for (int k = 0; k < 3; ++k) out[k] = (float)(v >> (10 * k) & 1023) / 1023.f; out[3] = (float)(v >> 30) / 3.f; } else for (int k = 0; k < 4; ++k) out[k] = (float)(v >> (8 * k) & 255) / 255.f;
}
static float gcn_out(float f, int clamp, uint32_t omod) { if (omod) f *= omod == 1 ? 2.f : omod == 2 ? 4.f : .5f; return clamp ? !(f > 0.f) ? 0.f : f > 1.f ? 1.f : f : f; }
static float gcn_min(float a, float b) { return isnan(a) ? b : isnan(b) ? a : a < b ? a : b; }
static float gcn_max(float a, float b) { return isnan(a) ? b : isnan(b) ? a : a > b ? a : b; }
/* one group of 8 x 8 threads; user: the first words, group x and y behind them */
static void gcn_run(struct gcn *g, const uint32_t *code, uint32_t words, const uint32_t *user, uint32_t user_words, uint32_t gx, uint32_t gy) {
    static struct gcn_wave w; memset(&w, 0, sizeof(w)); w.exec = ~0ull; for (uint32_t i = 0; i < user_words; ++i) w.s[i] = user[i]; const int line = g->line; if (!line) { w.s[user_words] = gx; w.s[user_words + 1] = gy; } for (uint32_t l = 0; l < 64; ++l) { w.v[0][l] = line ? l : l & 7; w.v[1][l] = line ? 0 : l >> 3; }
    for (uint32_t pc = 0, steps = 0; !g->wrong; ) {
        if (pc >= words || ++steps > 200000) { g->wrong = "it does not end"; break; }
        const uint32_t i = code[pc], next = pc + 1 < words ? code[pc + 1] : 0; g->at = pc; ++g->instructions; uint32_t length = 1;
#define S(n) gcn_s(g, &w, n, next)
        if (i >> 23 == 0x17f) {                     /* flow */
            const uint32_t op = i >> 16 & 127; const int32_t far = (int16_t)i; int go = 0;
            if (op == 1) return; if (op == 0 || op == 12 || op == 10) ; else if (op == 2) go = 1; else if (op == 4) go = !w.scc; else if (op == 5) go = w.scc != 0; else if (op == 6) go = !w.vcc; else if (op == 7) go = w.vcc != 0; else if (op == 8) go = !w.exec; else if (op == 9) go = w.exec != 0; else g->wrong = "a jump that is not known";
            pc = (uint32_t)((int32_t)pc + 1 + (go ? far : 0)); continue;
        }
        if (i >> 23 == 0x17d) {                     /* one scalar */
            const uint32_t op = i >> 8 & 255, a = i & 255, d = i >> 16 & 127; length += a == 255;
            if (op == 3) gcn_to(g, &w, d, S(a)); else if (op == 4) gcn_to2(g, &w, d, gcn_s2(g, &w, a, next)); else if (op == 7) { const uint32_t v = ~S(a); gcn_to(g, &w, d, v); w.scc = v != 0; } else if (op == 8) { const uint64_t v = ~gcn_s2(g, &w, a, next); gcn_to2(g, &w, d, v); w.scc = v != 0; } else if (op == 5) { if (w.scc) gcn_to(g, &w, d, S(a)); } else if (op == 27 || op == 29) { const uint32_t bit = 1u << (S(a) & 31); gcn_to(g, &w, d, op == 29 ? w.s[d] | bit : w.s[d] & ~bit); } else if (op == 52) { const uint32_t v = S(a), r = v >> 31 ? 0u - v : v; gcn_to(g, &w, d, r); w.scc = r != 0; } else if (op == 6) { if (w.scc) gcn_to2(g, &w, d, gcn_s2(g, &w, a, next)); } else if (op == 10) { uint64_t v = gcn_s2(g, &w, a, next); v |= v >> 1 & 0x5555555555555555ull; v |= (v & 0x5555555555555555ull) << 1; v |= v >> 2 & 0x3333333333333333ull; v |= (v & 0x3333333333333333ull) << 2; gcn_to2(g, &w, d, v); w.scc = v != 0; } else if (op >= 36 && op <= 40) { const uint64_t v = gcn_s2(g, &w, a, next), e = w.exec; w.exec = op == 36 ? v & e : op == 37 ? v | e : op == 38 ? v ^ e : op == 39 ? v & ~e : v | ~e; gcn_to2(g, &w, d, e); w.scc = w.exec != 0; } else { static char say[60]; snprintf(say, sizeof(say), "a scalar move that is not known (%u)", op); g->wrong = say; }
        } else if (i >> 23 == 0x17e) {              /* scalars compared */
            const uint32_t op = i >> 16 & 127, a = S(i & 255), b = S(i >> 8 & 255); length += (i & 255) == 255 || (i >> 8 & 255) == 255; const int32_t x = (int32_t)a, y = (int32_t)b;
            switch (op) { case 0: case 6: w.scc = a == b; break; case 1: case 7: w.scc = a != b; break; case 2: w.scc = x > y; break; case 3: w.scc = x >= y; break; case 4: w.scc = x < y; break; case 5: w.scc = x <= y; break; case 8: w.scc = a > b; break; case 9: w.scc = a >= b; break; case 10: w.scc = a < b; break; case 11: w.scc = a <= b; break; default: g->wrong = "a scalar comparison that is not known"; }
        } else if (i >> 28 == 11) { const uint32_t op = i >> 23 & 31, d = i >> 16 & 127; const int32_t k = (int16_t)i, v = (int32_t)w.s[d]; const uint32_t ku = i & 0xffff, vu = w.s[d];
            switch (op) { case 0: gcn_to(g, &w, d, (uint32_t)k); break; case 2: if (w.scc) gcn_to(g, &w, d, (uint32_t)k); break; case 3: w.scc = v == k; break; case 4: w.scc = v != k; break; case 5: w.scc = v > k; break; case 6: w.scc = v >= k; break; case 7: w.scc = v < k; break; case 8: w.scc = v <= k; break;
                case 9: w.scc = vu == ku; break; case 10: w.scc = vu != ku; break; case 11: w.scc = vu > ku; break; case 12: w.scc = vu >= ku; break; case 13: w.scc = vu < ku; break; case 14: w.scc = vu <= ku; break; case 15: { const int64_t t = (int64_t)v + k; w.scc = t != (int32_t)t; gcn_to(g, &w, d, (uint32_t)t); break; } case 16: gcn_to(g, &w, d, vu * (uint32_t)k); break;
                default: g->wrong = "a scalar constant that is not known"; } }
        else if (i >> 30 == 2) {                    /* two scalars */
            const uint32_t op = i >> 23 & 127, d = i >> 16 & 127, na = i & 255, nb = i >> 8 & 255; length += na == 255 || nb == 255; const uint32_t a = S(na), b = S(nb); uint32_t r = 0; int two = 0; uint64_t r2 = 0;
            switch (op) {
            case 0: r = a + b; w.scc = r < a; break; case 1: r = a - b; w.scc = b > a; break; case 2: r = a + b; w.scc = (~(a ^ b) & (a ^ r)) >> 31; break; case 3: r = a - b; w.scc = ((a ^ b) & (a ^ r)) >> 31; break;
            case 6: w.scc = (int32_t)a < (int32_t)b; r = w.scc ? a : b; break; case 7: w.scc = a < b; r = w.scc ? a : b; break; case 8: w.scc = (int32_t)a > (int32_t)b; r = w.scc ? a : b; break; case 9: w.scc = a > b; r = w.scc ? a : b; break;
            case 10: r = w.scc ? a : b; break; case 14: r = a & b; w.scc = r != 0; break; case 16: r = a | b; w.scc = r != 0; break; case 30: r = a << (b & 31); w.scc = r != 0; break; case 32: r = a >> (b & 31); w.scc = r != 0; break; case 38: r = (uint32_t)((int32_t)a * (int32_t)b); break; case 18: r = a ^ b; w.scc = r != 0; break; case 20: r = a & ~b; w.scc = r != 0; break; case 34: r = (uint32_t)((int32_t)a >> (b & 31)); w.scc = r != 0; break; case 11: two = 1; r2 = w.scc ? gcn_s2(g, &w, na, next) : gcn_s2(g, &w, nb, next); break;
            case 31: two = 1; r2 = gcn_s2(g, &w, na, next) << (b & 63); w.scc = r2 != 0; break; case 33: two = 1; r2 = gcn_s2(g, &w, na, next) >> (b & 63); w.scc = r2 != 0; break; case 36: r = ((1u << (a & 31)) - 1) << (b & 31); break; case 39: { const uint32_t o = b & 31, n = b >> 16 & 127; r = n ? a >> o & (n >= 32 ? ~0u : (1u << n) - 1) : 0; w.scc = r != 0; break; }
            case 15: case 17: case 19: case 21: case 23: case 25: case 27: case 29: { const uint64_t x = gcn_s2(g, &w, na, next), y = gcn_s2(g, &w, nb, next); two = 1; r2 = op == 15 ? x & y : op == 17 ? x | y : op == 19 ? x ^ y : op == 21 ? x & ~y : op == 23 ? x | ~y : op == 25 ? ~(x & y) : op == 27 ? ~(x | y) : ~(x ^ y); w.scc = r2 != 0; break; }
            default: g->wrong = "scalar arithmetic that is not known"; }
            if (two) gcn_to2(g, &w, d, r2); else gcn_to(g, &w, d, r);
        } else if (i >> 27 == 0x18) {               /* memory to scalars */
            const uint32_t op = i >> 22 & 31, d = i >> 15 & 127, b = (i >> 9 & 63) * 2, offset = i & 0x100 ? (i & 255) * 4 : S(i & 255), n = 1u << (op & 7); uint64_t at = w.s[b] | (uint64_t)w.s[b + 1] << 32;
            if (op >= 8) { at &= 0xffffffffffffull; if (w.s[b + 1] >> 16 || offset + n * 4 > w.s[b + 2] || w.s[b + 3] != 0x27fac) g->wrong = "a buffer that is described wrongly"; } if ((op & 7) > 4 || op > 12) g->wrong = "a load that is not known"; if (at & 3 || at < 65536) g->wrong = "a load from nowhere";
            if (!g->wrong) for (uint32_t k = 0; k < n; ++k) gcn_to(g, &w, d + k, ((const uint32_t *)(at + offset))[k]);
        } else if (i >> 26 == 0x36) {               /* what the threads of a group share */
            const uint32_t op = i >> 18 & 255, va = next & 255, a = next >> 8 & 255, b = next >> 16 & 255, d = next >> 24, o0 = i & 255, o1 = i >> 8 & 255; length = 2; if (i & 1 << 17) g->wrong = "memory of the whole chip"; if (w.m0 != ~0u) g->wrong = "shared memory without its limit";
            const int reads = op == 54 || op == 55 || op == 118 || op == 119 || op == 254 || op == 255, pair = op == 14 || op == 55 || op == 78 || op == 119; const uint32_t n = op == 13 || op == 14 || op == 54 || op == 55 ? 1 : op == 77 || op == 78 || op == 118 || op == 119 ? 2 : op == 222 || op == 254 ? 3 : op == 223 || op == 255 ? 4 : 0; if (!n) g->wrong = "shared memory used in a way that is not known";
            for (uint32_t l = 0; l < 64 && !g->wrong; ++l) if (w.exec >> l & 1) for (uint32_t h = 0; h < (pair ? 2u : 1u); ++h) {
                const uint32_t at = w.v[va][l] + (pair ? (h ? o1 : o0) * 4 * n : i & 0xffff); if (at & 3 || at / 4 + n > 8192) { g->wrong = "shared memory out of its bounds"; break; }
                for (uint32_t k = 0; k < n; ++k) if (reads) w.v[d + h * n + k][l] = w.lds[at / 4 + k]; else w.lds[at / 4 + k] = w.v[(h ? b : a) + k][l];
            }
        } else if (i >> 26 == 0x38) {               /* a word of a buffer for each thread, as far as the buffer goes */
            const uint32_t op = i >> 18 & 127, va = next & 255, vd = next >> 8 & 255, b = (next >> 16 & 31) * 4; const uint64_t from = w.s[b] | (uint64_t)(w.s[b + 1] & 0xffff) << 32; length = 2;
            if (op != 12 || (i >> 12 & 15) != 1 || i >> 16 & 3 || next >> 21 & 7 || w.s[b + 1] >> 16 || w.s[b + 3] != 0x27fac) { g->wrong = "a buffer that is read in a way that is not known"; break; }
            for (uint32_t l = 0; l < 64; ++l) if (w.exec >> l & 1) { const uint64_t at = (uint64_t)w.v[va][l] + (i & 0xfff) + gcn_s(g, &w, next >> 24, 0); w.v[vd][l] = at + 4 <= w.s[b + 2] ? *(const uint32_t *)(from + (at & ~3ull)) : 0; }
        } else if (i >> 26 == 0x3c) {               /* images */
            const uint32_t op = i >> 18 & 127, mask = i >> 8 & 15, va = next & 255, vd = next >> 8 & 255, t = (next >> 16 & 31) * 4, p = (next >> 21 & 31) * 4; length = 2; const struct gcn_image im = gcn_image(g, w.s + t); if (i & 0x3c000 || g->wrong) { if (!g->wrong) g->wrong = "an image used in a way that is not known"; break; }
            if (op == 0x27) {
                if (w.s[p] != (2u | 2u << 3 | 2u << 6) || w.s[p + 1] || w.s[p + 2] != (1u << 20 | 1u << 22) || w.s[p + 3] || i & 1 << 12) g->wrong = "a sampler that is described wrongly";
                for (uint32_t l = 0; l < 64; ++l) if (w.exec >> l & 1) {
                    const float x = gcn_f(w.v[va][l]) * (float)im.width - .5f, y = gcn_f(w.v[va + 1][l]) * (float)im.height - .5f; const float cx = !(x > -1.f) ? -1.f : x > (float)im.width ? (float)im.width : x, cy = !(y > -1.f) ? -1.f : y > (float)im.height ? (float)im.height : y; const float fx = floorf(cx), fy = floorf(cy), a = cx - fx, b = cy - fy; float c[4][4];
                    for (int k = 0; k < 4; ++k) gcn_texel(&im, (int)fx + (k & 1), (int)fy + (k >> 1), c[k]);
                    for (uint32_t k = 0, o = 0; k < 4; ++k) if (mask >> k & 1) w.v[vd + o++][l] = gcn_u((c[0][k] * (1 - a) + c[1][k] * a) * (1 - b) + (c[2][k] * (1 - a) + c[3][k] * a) * b);
                }
            } else if (op == 0) {
                for (uint32_t l = 0; l < 64; ++l) if (w.exec >> l & 1) { const uint32_t x = w.v[va][l], y = w.v[va + 1][l]; float c[4] = { 0, 0, 0, 0 }; if (x < im.width && y < im.height) gcn_texel(&im, (int)x, (int)y, c); for (uint32_t k = 0, o = 0; k < 4; ++k) if (mask >> k & 1) w.v[vd + o++][l] = gcn_u(c[k]); }
            } else if (op == 8) {
                if (!mask || (mask != 15 && !im.kind)) g->wrong = "a picture written in part";       /* (what is left out is written as 0) */
                for (uint32_t l = 0; l < 64; ++l) if (w.exec >> l & 1) {
                    const uint32_t x = w.v[va][l], y = w.v[va + 1][l]; if (x >= im.width || y >= im.height) { g->wrong = "a pixel outside the picture"; break; } uint32_t v = 0;
                    if (im.kind >= 2) { uint16_t *const h = gcn_place(&im, x, y); for (uint32_t k = 0, o = 0; k < 4; ++k) { const uint16_t v16 = mask >> k & 1 ? gcn_to_half(gcn_f(w.v[vd + o++][l])) : 0; if (k < (im.kind == 2 ? 1u : 4u)) h[k] = v16; } continue; }
                    for (uint32_t k = 0; k < (im.kind ? 1u : 4u); ++k) { float f = gcn_f(w.v[vd + k][l]); f = !(f > 0.f) ? 0.f : f > 1.f ? 1.f : f; v |= im.ten ? (uint32_t)(f * (k == 3 ? 3.f : 1023.f) + .5f) << (10 * k) : (uint32_t)(f * 255.f + .5f) << (8 * k); }
                    if (im.kind && !(mask & 1)) v = 0; if (im.kind) *(uint8_t *)gcn_place(&im, x, y) = (uint8_t)v; else *gcn_pixel(&im, x, y) = v;
                }
            } else g->wrong = "an image operation that is not known";
        } else {                                    /* the 64 threads' own values */
            uint32_t op, d, n[3] = { 0, 0, 0 }, abs = 0, neg = 0, clamp = 0, omod = 0, kind, to = 106;
            if (i >> 26 == 0x34) { const uint32_t o = i >> 17 & 511; length = 2; d = i & 255; n[0] = next & 511; n[1] = next >> 9 & 511; n[2] = next >> 18 & 511; neg = next >> 29; omod = next >> 27 & 3; if (o < 256) { kind = 0; op = o; to = d; } else if (o < 320) { kind = 2; op = o - 256; } else if (o >= 384 && o < 448) { kind = 1; op = o - 384; } else { kind = 3; op = o; } if (kind == 2 && op >= 37 && op <= 42) { to = i >> 8 & 127; if (op < 40) n[2] = 128; } else { abs = i >> 8 & 7; clamp = i >> 11 & 1; } }
            else if (i >> 25 == 0x3f) { kind = 1; op = i >> 9 & 255; d = i >> 17 & 255; n[0] = i & 511; }
            else if (i >> 25 == 0x3e) { kind = 0; op = i >> 17 & 255; d = 0; n[0] = i & 511; n[1] = 256 + (i >> 9 & 255); }
            else if (!(i >> 31)) { kind = 2; op = i >> 25 & 63; d = i >> 17 & 255; n[0] = i & 511; n[1] = 256 + (i >> 9 & 255); }
            else { g->wrong = "an instruction that is not known"; break; }
            if (length == 1 && n[0] == 255) length = 2;
            uint32_t literal = next; if (kind == 2 && (op == 32 || op == 33)) { length = 2; }
            uint64_t bits = 0; const uint64_t vcc = kind == 2 && (op == 0 || (op >= 40 && op <= 42)) && i >> 26 == 0x34 ? gcn_s2(g, &w, n[2], 0) : w.vcc;
            if (kind == 1 && op == 2) { uint32_t l = 0; while (l < 63 && !(w.exec >> l & 1)) ++l; gcn_to(g, &w, d, n[0] >= 256 ? w.v[n[0] - 256][l] : S(n[0])); pc += length; continue; }
            for (uint32_t l = 0; l < 64 && !g->wrong; ++l) if (w.exec >> l & 1) {
                uint32_t a[3]; float f[3]; for (int k = 0; k < 3; ++k) { a[k] = n[k] >= 256 ? w.v[n[k] - 256][l] : k && !(i >> 26 == 0x34) ? 0 : gcn_s(g, &w, n[k], literal); f[k] = gcn_f(a[k]); if (abs >> k & 1) f[k] = fabsf(f[k]); if (neg >> k & 1) f[k] = -f[k]; }
                uint32_t r = 0; float q = 0; int is = 1;                /* is: the result is q */
                if (kind == 0) {
                    const uint32_t c = op & 7; int yes = 0; const int32_t x = (int32_t)a[0], y = (int32_t)a[1];
                    if ((op & ~16u) < 16) { const float x1 = f[0], y1 = f[1]; const int lt = x1 < y1, eq = x1 == y1, gt = x1 > y1, un = isnan(x1) || isnan(y1); switch (op & 15) { case 0: break; case 1: yes = lt; break; case 2: yes = eq; break; case 3: yes = lt || eq; break; case 4: yes = gt; break; case 5: yes = lt || gt; break; case 6: yes = gt || eq; break; case 7: yes = !un; break; case 8: yes = un; break; case 9: yes = !(gt || eq); break; case 10: yes = !(lt || gt); break; case 11: yes = !gt; break; case 12: yes = !(lt || eq); break; case 13: yes = !eq; break; case 14: yes = !lt; break; default: yes = 1; } }
                    else if ((op & ~16u) >= 128 && (op & ~16u) < 136) yes = c == 1 ? x < y : c == 2 ? x == y : c == 3 ? x <= y : c == 4 ? x > y : c == 5 ? x != y : c == 6 ? x >= y : c == 7;
                    else if ((op & ~16u) >= 192 && (op & ~16u) < 200) yes = c == 1 ? a[0] < a[1] : c == 2 ? a[0] == a[1] : c == 3 ? a[0] <= a[1] : c == 4 ? a[0] > a[1] : c == 5 ? a[0] != a[1] : c == 6 ? a[0] >= a[1] : c == 7;
                    else g->wrong = "a comparison that is not known";
                    bits |= (uint64_t)(yes != 0) << l; continue;
                }
                if (kind == 1) switch (op) {
                    case 1: r = a[0]; is = abs || neg || clamp || omod; q = f[0]; break; case 5: q = (float)(int32_t)a[0]; break; case 6: q = (float)a[0]; break; case 7: r = !(f[0] > 0) ? 0 : f[0] >= 4294967296.f ? ~0u : (uint32_t)f[0]; is = 0; break; case 8: r = isnan(f[0]) ? 0 : f[0] >= 2147483648.f ? 0x7fffffffu : f[0] < -2147483648.f ? 0x80000000u : (uint32_t)(int32_t)f[0]; is = 0; break;
                    case 32: q = f[0] - floorf(f[0]); break; case 33: q = truncf(f[0]); break; case 34: q = ceilf(f[0]); break; case 35: q = nearbyintf(f[0]); break; case 36: q = floorf(f[0]); break; case 37: q = exp2f(f[0]); break; case 39: q = log2f(f[0]); break; case 42: q = 1.f / f[0]; break; case 46: q = 1.f / sqrtf(f[0]); break; case 51: q = sqrtf(f[0]); break;
                    case 10: r = gcn_to_half(f[0]); is = 0; break; case 11: q = gcn_half((uint16_t)a[0]); break; case 13: r = (uint32_t)(int32_t)floorf(f[0]); is = 0; break; case 55: r = ~a[0]; is = 0; break;
                    case 53: q = sinf((float)(f[0] * 6.283185307179586)); break; case 54: q = cosf((float)(f[0] * 6.283185307179586)); break; default: g->wrong = "a function that is not known"; }
                else if (kind == 2) switch (op) {
                    case 0: r = vcc >> l & 1 ? a[1] : a[0]; is = abs || neg; q = vcc >> l & 1 ? f[1] : f[0]; break; case 3: q = f[0] + f[1]; break; case 4: q = f[0] - f[1]; break; case 5: q = f[1] - f[0]; break; case 7: q = f[0] == 0 || f[1] == 0 ? 0 : f[0] * f[1]; break; case 8: q = f[0] * f[1]; break;
                    case 15: q = gcn_min(f[0], f[1]); break; case 16: q = gcn_max(f[0], f[1]); break; case 17: r = (int32_t)a[0] < (int32_t)a[1] ? a[0] : a[1]; is = 0; break; case 18: r = (int32_t)a[0] > (int32_t)a[1] ? a[0] : a[1]; is = 0; break; case 19: r = a[0] < a[1] ? a[0] : a[1]; is = 0; break; case 20: r = a[0] > a[1] ? a[0] : a[1]; is = 0; break;
                    case 21: r = a[0] >> (a[1] & 31); is = 0; break; case 22: r = a[1] >> (a[0] & 31); is = 0; break; case 25: r = a[0] << (a[1] & 31); is = 0; break; case 26: r = a[1] << (a[0] & 31); is = 0; break; case 27: r = a[0] & a[1]; is = 0; break; case 28: r = a[0] | a[1]; is = 0; break; case 29: r = a[0] ^ a[1]; is = 0; break;
                    case 31: q = f[0] * f[1] + gcn_f(w.v[d][l]); break; case 23: r = (uint32_t)((int32_t)a[0] >> (a[1] & 31)); is = 0; break; case 24: r = (uint32_t)((int32_t)a[1] >> (a[0] & 31)); is = 0; break; case 9: r = (uint32_t)(((int32_t)(a[0] << 8) >> 8) * ((int32_t)(a[1] << 8) >> 8)); is = 0; break; case 11: r = (a[0] & 0xffffff) * (a[1] & 0xffffff); is = 0; break; case 47: r = gcn_to_half(f[0]) | (uint32_t)gcn_to_half(f[1]) << 16; is = 0; break; case 32: q = f[0] * gcn_f(code[pc + 1]) + f[1]; break; case 33: q = f[0] * f[1] + gcn_f(code[pc + 1]); break;
                    case 37: r = a[0] + a[1]; bits |= (uint64_t)(r < a[0]) << l; is = 0; break; case 38: r = a[0] - a[1]; bits |= (uint64_t)(a[1] > a[0]) << l; is = 0; break; case 39: r = a[1] - a[0]; bits |= (uint64_t)(a[0] > a[1]) << l; is = 0; break; case 40: case 41: case 42: { const uint32_t in = vcc >> l & 1, x = op == 42 ? a[1] : a[0], y = op == 42 ? a[0] : a[1]; const uint64_t t = op == 40 ? (uint64_t)x + y + in : (uint64_t)x - y - in; r = (uint32_t)t; bits |= (uint64_t)(t >> 32 != 0) << l; is = 0; break; } default: g->wrong = "arithmetic that is not known"; }
                else switch (op) {
                    case 320: q = (f[0] == 0 || f[1] == 0 ? 0 : f[0] * f[1]) + f[2]; break; case 321: q = f[0] * f[1] + f[2]; break; case 323: r = (a[0] & 0xffffff) * (a[1] & 0xffffff) + a[2]; is = 0; break; case 322: r = (uint32_t)(((int32_t)(a[0] << 8) >> 8) * ((int32_t)(a[1] << 8) >> 8)) + a[2]; is = 0; break; case 328: { const uint32_t o = a[1] & 31, n = a[2] & 31; r = n ? a[0] >> o & ((1u << n) - 1) : 0; is = 0; break; } case 330: r = (a[0] & a[1]) | (~a[0] & a[2]); is = 0; break; case 344: { const int32_t x = (int32_t)a[0], y = (int32_t)a[1], z = (int32_t)a[2], lo = x < y ? x : y, hi = x < y ? y : x; r = (uint32_t)(z < lo ? lo : z > hi ? hi : z); is = 0; break; } case 345: { const uint32_t lo = a[0] < a[1] ? a[0] : a[1], hi = a[0] < a[1] ? a[1] : a[0]; r = a[2] < lo ? lo : a[2] > hi ? hi : a[2]; is = 0; break; } case 361: case 363: r = a[0] * a[1]; is = 0; break; case 362: r = (uint32_t)((uint64_t)a[0] * a[1] >> 32); is = 0; break; case 364: r = (uint32_t)((uint64_t)((int64_t)(int32_t)a[0] * (int32_t)a[1]) >> 32); is = 0; break;
                    case 331: q = fmaf(f[0], f[1], f[2]); break;
                    case 337: q = gcn_min(gcn_min(f[0], f[1]), f[2]); break; case 340: q = gcn_max(gcn_max(f[0], f[1]), f[2]); break; case 343: q = gcn_max(gcn_min(f[0], f[1]), gcn_min(gcn_max(f[0], f[1]), f[2])); break; default: g->wrong = "arithmetic with three that is not known"; }
                w.v[d][l] = is ? gcn_u(gcn_out(q, (int)clamp, omod)) : r;
            }
            if (kind == 0) { gcn_to2(g, &w, to, bits); if (op & 16) w.exec = bits; } else if (kind == 2 && op >= 37 && op <= 42) gcn_to2(g, &w, to, bits);
        }
        pc += length;
    }
}
/* the commands: only those frames.c makes, in the order that console needs. A counter that is waited for has to be there; what a shader wrote has to be made
 * visible before it is read; what the game drew has to be finished. work: which of the shaders ran, on what; runs: 0 the shaders are only looked at */
/* beside: it is a queue beside the drawing, which has other words for a note and knows nothing of the drawing */
struct old_gpu { struct gcn chip; const char *wrong; uint32_t reg[0x400]; uint64_t clock; int beside, flushed, waited, fresh, jobs, runs, settled; uint64_t last; void (*work)(struct old_gpu *, uint64_t code, const uint32_t *table, uint32_t across, uint32_t down); void *user; };
static void old_run(struct old_gpu *g, const uint32_t *w, uint32_t n) {
    for (uint32_t at = 0; at < n && !g->wrong;) {
        const uint32_t h = w[at], op = h >> 8 & 255, size = (h >> 16 & 0x3fff) + 2; const uint32_t *const b = w + at + 1; if (h >> 30 != 3 || at + size > n) { g->wrong = "not a command, or one that is cut off"; return; }
        if (op == 0x76) { for (uint32_t i = 0; i + 2 < size; ++i) if (b[0] + i < 0x400) g->reg[b[0] + i] = b[1 + i]; if (!(h & 2)) g->wrong = "a setting for another kind of work"; }
        else if (op == 0x46) { if (b[0] != 0x407) g->wrong = "an event that is not known"; g->flushed = 1; }
        else if (op == 0x49 && g->beside) { const uint64_t to = b[2] | (uint64_t)b[3] << 32; const uint32_t kind = b[1] >> 29; if (b[0] != 0x528 || size != 7 || b[1] & 0x1fffffff || to & 7) g->wrong = "a note out of place"; else if (kind == 2) { if ((int32_t)(b[4] - *(volatile uint32_t *)to) <= 0) g->wrong = "a counter that does not rise"; *(volatile uint64_t *)to = b[4] | (uint64_t)b[5] << 32; g->last = to; } else if (kind == 3) *(volatile uint64_t *)to = ++g->clock * 100; else g->wrong = "a note that is not known"; }
        else if (op == 0x47 && !g->beside) { const uint64_t to = b[1] | (uint64_t)(b[2] & 0xffff) << 32; const uint32_t kind = b[2] >> 29; if (b[0] != 0x528 || to & 7) g->wrong = "a note out of place"; else if (kind == 2) { if ((int32_t)(b[3] - *(volatile uint32_t *)to) <= 0) g->wrong = "a counter that does not rise"; *(volatile uint32_t *)to = b[3]; *(volatile uint32_t *)(to + 4) = b[4]; g->last = to; } else if (kind == 3) *(volatile uint64_t *)to = ++g->clock * 100; else g->wrong = "a note that is not known"; }
        else if (op == 0x3c) { const uint64_t to = b[1] | (uint64_t)b[2] << 32; if (b[0] != 0x13 || b[4] != ~0u || to != g->last || *(volatile uint32_t *)to != b[3]) g->wrong = "a wait that never ends"; g->waited = 1; g->fresh = 0; }
        else if (op == 0x58) { if (b[0] == 0x82003fc0 && !g->beside) { if (!g->waited || !b[1]) g->wrong = "the game's drawing is not finished"; g->settled = 1; } else if (b[0] == (g->beside ? 0x00c40000u : 0x80c40000u)) g->fresh = 1; else g->wrong = "a barrier that is not known"; }
        else if (op == 0x15) {
            const uint64_t code = ((uint64_t)g->reg[0x20c] | (uint64_t)g->reg[0x20d] << 32) << 8; const uint32_t *const table = (const uint32_t *)(code >> 32 << 32 | g->reg[0x242]);
            if (!g->reg[0x216] || !g->reg[0x217] || g->reg[0x204] || g->reg[0x205] || g->reg[0x206]) g->wrong = "no part of the chip may work on it, or it begins somewhere else";
            if (!g->flushed || !g->waited || !g->fresh || (!g->settled && !g->beside)) g->wrong = "work before what it needs is there"; if (b[2] != 1 || b[3] != 1 || !((g->reg[0x207] == 8 && g->reg[0x208] == 8 && (g->reg[0x213] & 0x180) == 0x180) || (g->reg[0x207] == 64 && g->reg[0x208] == 1 && b[0] == 1 && b[1] == 1 && !(g->reg[0x213] & 0x380))) || g->reg[0x209] != 1 || g->reg[0x212] >> 12 != 0x2c0 || (g->reg[0x213] & 0x3e) != 6 || g->reg[0x213] & 1) g->wrong = "work that is described wrongly";
            ++g->jobs; g->waited = 0; g->chip.line = g->reg[0x207] == 64; if (!g->wrong) { if (g->work) g->work(g, code, table, b[0], b[1]); if (g->runs) for (uint32_t y = 0; y < b[1] && !g->chip.wrong; ++y) for (uint32_t x = 0; x < b[0] && !g->chip.wrong; ++x) gcn_run(&g->chip, (const uint32_t *)code, 4096, g->reg + 0x240, 3, x, y); if (g->chip.wrong) g->wrong = g->chip.wrong; }
        } else if (op != 0x10 && op != 0x79 && op != 0x2f) g->wrong = "an unknown command";   /* (nothing, and settings of the game's own) */
        at += size;
    }
}
