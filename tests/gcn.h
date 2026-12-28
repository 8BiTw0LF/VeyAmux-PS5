/* The PS4's graphics chip for the tests: runs compiled compute shaders (AMD GFX7) for real, on pictures in memory laid out as that console's. Only what
 * the CRT shaders use is here; anything else is an error. From AMD's public "Sea Islands Series Instruction Set Architecture". SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../helper/frames.h"
struct gcn { const char *wrong; uint32_t at; uint64_t instructions; };
struct gcn_wave { uint32_t s[128]; uint32_t v[256][64]; uint64_t exec, vcc; uint32_t scc, m0; };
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
struct gcn_image { uint64_t at; uint32_t width, height, ten; struct frames_old as; };
static struct gcn_image gcn_image(struct gcn *g, const uint32_t *t) {
    struct gcn_image i; memset(&i, 0, sizeof(i)); const uint32_t kind = t[1] >> 20 & 63, tile = t[3] >> 20 & 31; i.at = (uint64_t)t[0] << 8 | (uint64_t)(t[1] & 0xff) << 40; i.width = (t[2] & 0x3fff) + 1; i.height = (t[2] >> 14 & 0x3fff) + 1; i.ten = kind == 9;
    i.as = (struct frames_old){ i.width, i.height, (t[4] >> 13 & 0x3fff) + 1, tile == 10, t[6] >> 24 & 1, kind == 9 };
    if ((kind != 9 && kind != 10) || t[1] >> 26 & 15 || (tile != 10 && tile != 8) || t[3] >> 28 != 9 || (t[3] & 0xfff) != (4u | 5u << 3 | 6u << 6 | 7u << 9) || t[3] >> 12 & 0xff || t[5] || t[7] || t[6] & ~(1u << 24) || i.as.pitch < i.width) g->wrong = "an image that is described wrongly"; return i;
}
static uint32_t *gcn_pixel(const struct gcn_image *i, uint32_t x, uint32_t y) {      /* (the order of the 64 pixels in a tiled piece: x and y bits by turns, x first) */
    if (!i->as.tiled) return (uint32_t *)(i->at + frames_old_at(&i->as, x, y));
    const uint32_t p = (x & 1) | (y & 1) << 1 | (x >> 1 & 1) << 2 | (y >> 1 & 1) << 3 | (x >> 2 & 1) << 4 | (y >> 2 & 1) << 5; return (uint32_t *)(i->at + frames_old_at(&i->as, x, y)) + p;
}
static void gcn_texel(const struct gcn_image *i, int x, int y, float out[4]) {
    x = x < 0 ? 0 : x >= (int)i->width ? (int)i->width - 1 : x; y = y < 0 ? 0 : y >= (int)i->height ? (int)i->height - 1 : y; const uint32_t v = *gcn_pixel(i, (uint32_t)x, (uint32_t)y);
    if (i->ten) { for (int k = 0; k < 3; ++k) out[k] = (float)(v >> (10 * k) & 1023) / 1023.f; out[3] = (float)(v >> 30) / 3.f; } else for (int k = 0; k < 4; ++k) out[k] = (float)(v >> (8 * k) & 255) / 255.f;
}
static float gcn_out(float f, int clamp, uint32_t omod) { if (omod) f *= omod == 1 ? 2.f : omod == 2 ? 4.f : .5f; return clamp ? !(f > 0.f) ? 0.f : f > 1.f ? 1.f : f : f; }
static float gcn_min(float a, float b) { return isnan(a) ? b : isnan(b) ? a : a < b ? a : b; }
static float gcn_max(float a, float b) { return isnan(a) ? b : isnan(b) ? a : a > b ? a : b; }
/* one group of 8 x 8 threads; user: the first words, group x and y behind them */
static void gcn_run(struct gcn *g, const uint32_t *code, uint32_t words, const uint32_t *user, uint32_t user_words, uint32_t gx, uint32_t gy) {
    static struct gcn_wave w; memset(&w, 0, sizeof(w)); w.exec = ~0ull; for (uint32_t i = 0; i < user_words; ++i) w.s[i] = user[i]; w.s[user_words] = gx; w.s[user_words + 1] = gy; for (uint32_t l = 0; l < 64; ++l) { w.v[0][l] = l & 7; w.v[1][l] = l >> 3; }
    for (uint32_t pc = 0, steps = 0; !g->wrong; ) {
        if (pc >= words || ++steps > 200000) { g->wrong = "it does not end"; break; }
        const uint32_t i = code[pc], next = pc + 1 < words ? code[pc + 1] : 0; g->at = pc; ++g->instructions; uint32_t length = 1;
#define S(n) gcn_s(g, &w, n, next)
        if (i >> 23 == 0x17f) {                     /* flow */
            const uint32_t op = i >> 16 & 127; const int32_t far = (int16_t)i; int go = 0;
            if (op == 1) return; if (op == 0 || op == 12) ; else if (op == 2) go = 1; else if (op == 4) go = !w.scc; else if (op == 5) go = w.scc != 0; else if (op == 6) go = !w.vcc; else if (op == 7) go = w.vcc != 0; else if (op == 8) go = !w.exec; else if (op == 9) go = w.exec != 0; else g->wrong = "a jump that is not known";
            pc = (uint32_t)((int32_t)pc + 1 + (go ? far : 0)); continue;
        }
        if (i >> 23 == 0x17d) {                     /* one scalar */
            const uint32_t op = i >> 8 & 255, a = i & 255, d = i >> 16 & 127; length += a == 255;
            if (op == 3) gcn_to(g, &w, d, S(a)); else if (op == 4) gcn_to2(g, &w, d, gcn_s2(g, &w, a, next)); else if (op == 7) { const uint32_t v = ~S(a); gcn_to(g, &w, d, v); w.scc = v != 0; } else if (op == 36) { const uint64_t v = gcn_s2(g, &w, a, next), e = w.exec; w.exec = v & e; gcn_to2(g, &w, d, e); w.scc = w.exec != 0; } else g->wrong = "a scalar move that is not known";
        } else if (i >> 23 == 0x17e) {              /* scalars compared */
            const uint32_t op = i >> 16 & 127, a = S(i & 255), b = S(i >> 8 & 255); length += (i & 255) == 255 || (i >> 8 & 255) == 255; const int32_t x = (int32_t)a, y = (int32_t)b;
            switch (op) { case 0: case 6: w.scc = a == b; break; case 1: case 7: w.scc = a != b; break; case 2: w.scc = x > y; break; case 3: w.scc = x >= y; break; case 4: w.scc = x < y; break; case 5: w.scc = x <= y; break; case 8: w.scc = a > b; break; case 9: w.scc = a >= b; break; case 10: w.scc = a < b; break; case 11: w.scc = a <= b; break; default: g->wrong = "a scalar comparison that is not known"; }
        } else if (i >> 28 == 11) { const uint32_t op = i >> 23 & 31, d = i >> 16 & 127; if (op == 0) gcn_to(g, &w, d, (uint32_t)(int32_t)(int16_t)i); else g->wrong = "a scalar constant that is not known"; }
        else if (i >> 30 == 2) {                    /* two scalars */
            const uint32_t op = i >> 23 & 127, d = i >> 16 & 127, na = i & 255, nb = i >> 8 & 255; length += na == 255 || nb == 255; const uint32_t a = S(na), b = S(nb); uint32_t r = 0; int two = 0; uint64_t r2 = 0;
            switch (op) {
            case 0: r = a + b; w.scc = r < a; break; case 1: r = a - b; w.scc = b > a; break; case 2: r = a + b; w.scc = (~(a ^ b) & (a ^ r)) >> 31; break; case 3: r = a - b; w.scc = ((a ^ b) & (a ^ r)) >> 31; break;
            case 6: w.scc = (int32_t)a < (int32_t)b; r = w.scc ? a : b; break; case 7: w.scc = a < b; r = w.scc ? a : b; break; case 8: w.scc = (int32_t)a > (int32_t)b; r = w.scc ? a : b; break; case 9: w.scc = a > b; r = w.scc ? a : b; break;
            case 10: r = w.scc ? a : b; break; case 14: r = a & b; w.scc = r != 0; break; case 16: r = a | b; w.scc = r != 0; break; case 30: r = a << (b & 31); w.scc = r != 0; break; case 32: r = a >> (b & 31); w.scc = r != 0; break; case 38: r = (uint32_t)((int32_t)a * (int32_t)b); break;
            case 15: case 17: case 19: case 21: case 23: case 25: case 27: case 29: { const uint64_t x = gcn_s2(g, &w, na, next), y = gcn_s2(g, &w, nb, next); two = 1; r2 = op == 15 ? x & y : op == 17 ? x | y : op == 19 ? x ^ y : op == 21 ? x & ~y : op == 23 ? x | ~y : op == 25 ? ~(x & y) : op == 27 ? ~(x | y) : ~(x ^ y); w.scc = r2 != 0; break; }
            default: g->wrong = "scalar arithmetic that is not known"; }
            if (two) gcn_to2(g, &w, d, r2); else gcn_to(g, &w, d, r);
        } else if (i >> 27 == 0x18) {               /* memory to scalars */
            const uint32_t op = i >> 22 & 31, d = i >> 15 & 127, b = (i >> 9 & 63) * 2, offset = i & 0x100 ? (i & 255) * 4 : S(i & 255), n = 1u << (op & 7); uint64_t at = w.s[b] | (uint64_t)w.s[b + 1] << 32;
            if (op >= 8) { at &= 0xffffffffffffull; if (w.s[b + 1] >> 16 || offset + n * 4 > w.s[b + 2] || w.s[b + 3] != 0x27fac) g->wrong = "a buffer that is described wrongly"; } if ((op & 7) > 4 || op > 12) g->wrong = "a load that is not known"; if (at & 3 || at < 65536) g->wrong = "a load from nowhere";
            if (!g->wrong) for (uint32_t k = 0; k < n; ++k) gcn_to(g, &w, d + k, ((const uint32_t *)(at + offset))[k]);
        } else if (i >> 26 == 0x3c) {               /* images */
            const uint32_t op = i >> 18 & 127, mask = i >> 8 & 15, va = next & 255, vd = next >> 8 & 255, t = (next >> 16 & 31) * 4, p = (next >> 21 & 31) * 4; length = 2; const struct gcn_image im = gcn_image(g, w.s + t); if (i & 0x3c000 || g->wrong) { if (!g->wrong) g->wrong = "an image used in a way that is not known"; break; }
            if (op == 0x27) {
                if (w.s[p] != (2u | 2u << 3 | 2u << 6) || w.s[p + 1] || w.s[p + 2] != (1u << 20 | 1u << 22) || w.s[p + 3] || i & 1 << 12) g->wrong = "a sampler that is described wrongly";
                for (uint32_t l = 0; l < 64; ++l) if (w.exec >> l & 1) {
                    const float x = gcn_f(w.v[va][l]) * (float)im.width - .5f, y = gcn_f(w.v[va + 1][l]) * (float)im.height - .5f; const float cx = !(x > -1.f) ? -1.f : x > (float)im.width ? (float)im.width : x, cy = !(y > -1.f) ? -1.f : y > (float)im.height ? (float)im.height : y; const float fx = floorf(cx), fy = floorf(cy), a = cx - fx, b = cy - fy; float c[4][4];
                    for (int k = 0; k < 4; ++k) gcn_texel(&im, (int)fx + (k & 1), (int)fy + (k >> 1), c[k]);
                    for (uint32_t k = 0, o = 0; k < 4; ++k) if (mask >> k & 1) w.v[vd + o++][l] = gcn_u((c[0][k] * (1 - a) + c[1][k] * a) * (1 - b) + (c[2][k] * (1 - a) + c[3][k] * a) * b);
                }
            } else if (op == 8) {
                if (mask != 15) g->wrong = "a picture written in part";
                for (uint32_t l = 0; l < 64; ++l) if (w.exec >> l & 1) {
                    const uint32_t x = w.v[va][l], y = w.v[va + 1][l]; if (x >= im.width || y >= im.height) { g->wrong = "a pixel outside the picture"; break; } uint32_t v = 0;
                    for (uint32_t k = 0; k < 4; ++k) { float f = gcn_f(w.v[vd + k][l]); f = !(f > 0.f) ? 0.f : f > 1.f ? 1.f : f; v |= im.ten ? (uint32_t)(f * (k == 3 ? 3.f : 1023.f) + .5f) << (10 * k) : (uint32_t)(f * 255.f + .5f) << (8 * k); }
                    *gcn_pixel(&im, x, y) = v;
                }
            } else g->wrong = "an image operation that is not known";
        } else {                                    /* the 64 threads' own values */
            uint32_t op, d, n[3] = { 0, 0, 0 }, abs = 0, neg = 0, clamp = 0, omod = 0, kind, to = 106;
            if (i >> 26 == 0x34) { const uint32_t o = i >> 17 & 511; length = 2; d = i & 255; n[0] = next & 511; n[1] = next >> 9 & 511; n[2] = next >> 18 & 511; neg = next >> 29; omod = next >> 27 & 3; if (o < 256) { kind = 0; op = o; to = d; } else if (o < 320) { kind = 2; op = o - 256; } else if (o >= 384 && o < 448) { kind = 1; op = o - 384; } else { kind = 3; op = o; } if (kind == 2 && op >= 37 && op <= 42) to = i >> 8 & 127; else { abs = i >> 8 & 7; clamp = i >> 11 & 1; } }
            else if (i >> 25 == 0x3f) { kind = 1; op = i >> 9 & 255; d = i >> 17 & 255; n[0] = i & 511; }
            else if (i >> 25 == 0x3e) { kind = 0; op = i >> 17 & 255; d = 0; n[0] = i & 511; n[1] = 256 + (i >> 9 & 255); }
            else if (!(i >> 31)) { kind = 2; op = i >> 25 & 63; d = i >> 17 & 255; n[0] = i & 511; n[1] = 256 + (i >> 9 & 255); }
            else { g->wrong = "an instruction that is not known"; break; }
            if (length == 1 && n[0] == 255) length = 2;
            uint32_t literal = next; if (kind == 2 && (op == 32 || op == 33)) { length = 2; }
            uint64_t bits = 0; const uint64_t vcc = kind == 2 && op == 0 && i >> 26 == 0x34 ? gcn_s2(g, &w, n[2], 0) : w.vcc;
            if (kind == 1 && op == 2) { uint32_t l = 0; while (l < 63 && !(w.exec >> l & 1)) ++l; gcn_to(g, &w, d, n[0] >= 256 ? w.v[n[0] - 256][l] : S(n[0])); pc += length; continue; }
            for (uint32_t l = 0; l < 64 && !g->wrong; ++l) if (w.exec >> l & 1) {
                uint32_t a[3]; float f[3]; for (int k = 0; k < 3; ++k) { a[k] = n[k] >= 256 ? w.v[n[k] - 256][l] : k && !(i >> 26 == 0x34) ? 0 : gcn_s(g, &w, n[k], literal); f[k] = gcn_f(a[k]); if (abs >> k & 1) f[k] = fabsf(f[k]); if (neg >> k & 1) f[k] = -f[k]; }
                uint32_t r = 0; float q = 0; int is = 1;                /* is: the result is q */
                if (kind == 0) {
                    const uint32_t c = op & 7; int yes = 0; const int32_t x = (int32_t)a[0], y = (int32_t)a[1];
                    if (op < 16) { const float x1 = f[0], y1 = f[1]; const int lt = x1 < y1, eq = x1 == y1, gt = x1 > y1, un = isnan(x1) || isnan(y1); switch (op) { case 0: break; case 1: yes = lt; break; case 2: yes = eq; break; case 3: yes = lt || eq; break; case 4: yes = gt; break; case 5: yes = lt || gt; break; case 6: yes = gt || eq; break; case 7: yes = !un; break; case 8: yes = un; break; case 9: yes = !(gt || eq); break; case 10: yes = !(lt || gt); break; case 11: yes = !gt; break; case 12: yes = !(lt || eq); break; case 13: yes = !eq; break; case 14: yes = !lt; break; default: yes = 1; } }
                    else if (op >= 128 && op < 136) yes = c == 1 ? x < y : c == 2 ? x == y : c == 3 ? x <= y : c == 4 ? x > y : c == 5 ? x != y : c == 6 ? x >= y : c == 7;
                    else if (op >= 192 && op < 200) yes = c == 1 ? a[0] < a[1] : c == 2 ? a[0] == a[1] : c == 3 ? a[0] <= a[1] : c == 4 ? a[0] > a[1] : c == 5 ? a[0] != a[1] : c == 6 ? a[0] >= a[1] : c == 7;
                    else g->wrong = "a comparison that is not known";
                    bits |= (uint64_t)(yes != 0) << l; continue;
                }
                if (kind == 1) switch (op) {
                    case 1: r = a[0]; is = abs || neg || clamp || omod; q = f[0]; break; case 5: q = (float)(int32_t)a[0]; break; case 6: q = (float)a[0]; break; case 7: r = !(f[0] > 0) ? 0 : f[0] >= 4294967296.f ? ~0u : (uint32_t)f[0]; is = 0; break; case 8: r = isnan(f[0]) ? 0 : f[0] >= 2147483648.f ? 0x7fffffffu : f[0] < -2147483648.f ? 0x80000000u : (uint32_t)(int32_t)f[0]; is = 0; break;
                    case 32: q = f[0] - floorf(f[0]); break; case 33: q = truncf(f[0]); break; case 34: q = ceilf(f[0]); break; case 35: q = nearbyintf(f[0]); break; case 36: q = floorf(f[0]); break; case 37: q = exp2f(f[0]); break; case 39: q = log2f(f[0]); break; case 42: q = 1.f / f[0]; break; case 46: q = 1.f / sqrtf(f[0]); break; case 51: q = sqrtf(f[0]); break;
                    case 53: q = sinf((float)(f[0] * 6.283185307179586)); break; case 54: q = cosf((float)(f[0] * 6.283185307179586)); break; default: g->wrong = "a function that is not known"; }
                else if (kind == 2) switch (op) {
                    case 0: r = vcc >> l & 1 ? a[1] : a[0]; is = abs || neg; q = vcc >> l & 1 ? f[1] : f[0]; break; case 3: q = f[0] + f[1]; break; case 4: q = f[0] - f[1]; break; case 5: q = f[1] - f[0]; break; case 7: q = f[0] == 0 || f[1] == 0 ? 0 : f[0] * f[1]; break; case 8: q = f[0] * f[1]; break;
                    case 15: q = gcn_min(f[0], f[1]); break; case 16: q = gcn_max(f[0], f[1]); break; case 17: r = (int32_t)a[0] < (int32_t)a[1] ? a[0] : a[1]; is = 0; break; case 18: r = (int32_t)a[0] > (int32_t)a[1] ? a[0] : a[1]; is = 0; break; case 19: r = a[0] < a[1] ? a[0] : a[1]; is = 0; break; case 20: r = a[0] > a[1] ? a[0] : a[1]; is = 0; break;
                    case 21: r = a[0] >> (a[1] & 31); is = 0; break; case 22: r = a[1] >> (a[0] & 31); is = 0; break; case 25: r = a[0] << (a[1] & 31); is = 0; break; case 26: r = a[1] << (a[0] & 31); is = 0; break; case 27: r = a[0] & a[1]; is = 0; break; case 28: r = a[0] | a[1]; is = 0; break; case 29: r = a[0] ^ a[1]; is = 0; break;
                    case 31: q = f[0] * f[1] + gcn_f(w.v[d][l]); break; case 32: q = f[0] * gcn_f(code[pc + 1]) + f[1]; break; case 33: q = f[0] * f[1] + gcn_f(code[pc + 1]); break;
                    case 37: r = a[0] + a[1]; bits |= (uint64_t)(r < a[0]) << l; is = 0; break; case 38: r = a[0] - a[1]; bits |= (uint64_t)(a[1] > a[0]) << l; is = 0; break; case 39: r = a[1] - a[0]; bits |= (uint64_t)(a[0] > a[1]) << l; is = 0; break; default: g->wrong = "arithmetic that is not known"; }
                else switch (op) {
                    case 320: q = (f[0] == 0 || f[1] == 0 ? 0 : f[0] * f[1]) + f[2]; break; case 321: q = f[0] * f[1] + f[2]; break; case 323: r = (a[0] & 0xffffff) * (a[1] & 0xffffff) + a[2]; is = 0; break; case 331: q = fmaf(f[0], f[1], f[2]); break;
                    case 337: q = gcn_min(gcn_min(f[0], f[1]), f[2]); break; case 340: q = gcn_max(gcn_max(f[0], f[1]), f[2]); break; case 343: q = gcn_max(gcn_min(f[0], f[1]), gcn_min(gcn_max(f[0], f[1]), f[2])); break; default: g->wrong = "arithmetic with three that is not known"; }
                w.v[d][l] = is ? gcn_u(gcn_out(q, (int)clamp, omod)) : r;
            }
            if (kind == 0) { if (op & 16) g->wrong = "a comparison that turns threads off"; gcn_to2(g, &w, to, bits); } else if (kind == 2 && op >= 37 && op <= 42) gcn_to2(g, &w, to, bits);
        }
        pc += length;
    }
}
/* the commands: only those frames.c makes, in the order that console needs. A counter that is waited for has to be there; what a shader wrote has to be made
 * visible before it is read; what the game drew has to be finished. work: which of the shaders ran, on what; runs: 0 the shaders are only looked at */
struct old_gpu { struct gcn chip; const char *wrong; uint32_t reg[0x400]; uint64_t clock; int flushed, waited, fresh, jobs, runs, settled; uint64_t last; void (*work)(struct old_gpu *, uint64_t code, const uint32_t *table, uint32_t across, uint32_t down); void *user; };
static void old_run(struct old_gpu *g, const uint32_t *w, uint32_t n) {
    for (uint32_t at = 0; at < n && !g->wrong;) {
        const uint32_t h = w[at], op = h >> 8 & 255, size = (h >> 16 & 0x3fff) + 2; const uint32_t *const b = w + at + 1; if (h >> 30 != 3 || at + size > n) { g->wrong = "not a command, or one that is cut off"; return; }
        if (op == 0x76) { for (uint32_t i = 0; i + 2 < size; ++i) if (b[0] + i < 0x400) g->reg[b[0] + i] = b[1 + i]; if (!(h & 2)) g->wrong = "a setting for another kind of work"; }
        else if (op == 0x46) { if (b[0] != 0x407) g->wrong = "an event that is not known"; g->flushed = 1; }
        else if (op == 0x47) { const uint64_t to = b[1] | (uint64_t)(b[2] & 0xffff) << 32; const uint32_t kind = b[2] >> 29; if (b[0] != 0x528 || to & 7) g->wrong = "a note out of place"; else if (kind == 2) { if ((int32_t)(b[3] - *(volatile uint32_t *)to) <= 0) g->wrong = "a counter that does not rise"; *(volatile uint32_t *)to = b[3]; *(volatile uint32_t *)(to + 4) = b[4]; g->last = to; } else if (kind == 3) *(volatile uint64_t *)to = ++g->clock * 100; else g->wrong = "a note that is not known"; }
        else if (op == 0x3c) { const uint64_t to = b[1] | (uint64_t)b[2] << 32; if (b[0] != 0x13 || b[4] != ~0u || to != g->last || *(volatile uint32_t *)to != b[3]) g->wrong = "a wait that never ends"; g->waited = 1; g->fresh = 0; }
        else if (op == 0x58) { if (b[0] == 0x82003fc0) { if (!g->waited || !b[1]) g->wrong = "the game's drawing is not finished"; g->settled = 1; } else if (b[0] == 0x80c40000) g->fresh = 1; else g->wrong = "a barrier that is not known"; }
        else if (op == 0x15) {
            const uint64_t code = ((uint64_t)g->reg[0x20c] | (uint64_t)g->reg[0x20d] << 32) << 8; const uint32_t *const table = (const uint32_t *)(2ull << 32 | g->reg[0x242]);
            if (!g->flushed || !g->waited || !g->fresh || !g->settled) g->wrong = "work before what it needs is there"; if (b[2] != 1 || b[3] != 1 || g->reg[0x207] != 8 || g->reg[0x208] != 8 || g->reg[0x209] != 1 || g->reg[0x212] >> 12 != 0x2c0 || (g->reg[0x213] & 0x3e) != 6 || g->reg[0x213] & 1) g->wrong = "work that is described wrongly";
            ++g->jobs; g->waited = 0; if (!g->wrong) { if (g->work) g->work(g, code, table, b[0], b[1]); if (g->runs) for (uint32_t y = 0; y < b[1] && !g->chip.wrong; ++y) for (uint32_t x = 0; x < b[0] && !g->chip.wrong; ++x) gcn_run(&g->chip, (const uint32_t *)code, 4096, g->reg + 0x240, 3, x, y); if (g->chip.wrong) g->wrong = g->chip.wrong; }
        } else if (op != 0x10 && op != 0x79 && op != 0x2f) g->wrong = "an unknown command";   /* (nothing, and settings of the game's own) */
        at += size;
    }
}
