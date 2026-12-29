/* See panel.h. */
#include <stdio.h>
#include <string.h>
#include "panel.h"

void panel_add(struct panel *p, uint32_t shown, uint32_t us) {
    const uint32_t more = shown - p->last_shown, gone = us - p->last_us; const int begun = p->begun; p->last_shown = shown; p->last_us = us; p->begun = 1;
    if (!begun) return;
    if (more > 16 || gone > 1000000) { p->at = 0; memset(p->one, 0, sizeof(p->one)); return; }     /* (a new beginning) */
    p->one[p->at % PANEL_BARS].shown = more; p->one[p->at % PANEL_BARS].us = gone; ++p->at;
}
struct panel_says panel_reads(const struct panel *p) {
    struct panel_says s = { 0, 0, 0, 0 }; const uint32_t n = p->at < PANEL_BARS ? p->at : PANEL_BARS; uint64_t us = 0, shown = 0; uint32_t games = 0;
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t k = (p->at - 1 - i) % PANEL_BARS; const float each = p->one[k].shown ? (float)p->one[k].us / (float)p->one[k].shown / 1000.f : 0.f; if (each > s.most) s.most = each;
        if (us < 500000) { us += p->one[k].us; shown += p->one[k].shown; ++games; }          /* the last half second */
    }
    if (us && shown) { s.real = (float)games * 1e6f / (float)us; s.shown = (float)shown * 1e6f / (float)us; s.ms = (float)us / (float)shown / 1000.f; }
    return s;
}

/* 5 x 7 dots each: a row a byte, the left dot the highest of five bits */
static const struct { char c; unsigned char row[7]; } font[] = {
    { '0', { 14, 17, 19, 21, 25, 17, 14 } }, { '1', { 4, 12, 4, 4, 4, 4, 14 } }, { '2', { 14, 17, 1, 2, 4, 8, 31 } }, { '3', { 31, 2, 4, 2, 1, 17, 14 } }, { '4', { 2, 6, 10, 18, 31, 2, 2 } },
    { '5', { 31, 16, 30, 1, 1, 17, 14 } }, { '6', { 6, 8, 16, 30, 17, 17, 14 } }, { '7', { 31, 1, 2, 4, 8, 8, 8 } }, { '8', { 14, 17, 17, 14, 17, 17, 14 } }, { '9', { 14, 17, 17, 15, 1, 2, 12 } },
    { 'F', { 31, 16, 16, 30, 16, 16, 16 } }, { 'G', { 14, 17, 16, 23, 17, 17, 15 } }, { 'P', { 30, 17, 17, 30, 16, 16, 16 } }, { 'S', { 15, 16, 16, 14, 1, 1, 30 } }, { 'M', { 17, 27, 21, 21, 17, 17, 17 } },
    { 'A', { 14, 17, 17, 31, 17, 17, 17 } }, { 'X', { 17, 17, 10, 4, 10, 17, 17 } }, { '.', { 0, 0, 0, 0, 0, 12, 12 } }, { '-', { 0, 0, 0, 31, 0, 0, 0 } } };
static void dot(uint32_t *dots, int x, int y, int colour) { if (x < 0 || y < 0 || x >= PANEL_WIDE || y >= PANEL_HIGH) return; for (int k = 0; k < 2; ++k) if (colour >> k & 1) dots[k * 128 + y * 4 + (x >> 5)] |= 1u << (x & 31); }
static int text(uint32_t *dots, int x, int y, int colour, const char *s) {
    for (; *s; ++s, x += 6) for (unsigned i = 0; i < sizeof(font) / sizeof(font[0]); ++i) if (font[i].c == *s) for (int r = 0; r < 7; ++r) for (int b = 0; b < 5; ++b) if (font[i].row[r] >> (4 - b) & 1) dot(dots, x + b, y + r, colour);
    return x;
}
void panel_draw(const struct panel *p, const struct panel_says *says, uint32_t dots[PANEL_WORDS]) {
    enum { WHITE = 1, GREEN, MAGENTA, FOOT = 30, TALL = 11 }; char s[24]; memset(dots, 0, PANEL_WORDS * 4);
    const float real = says->real > 999.f ? 999.f : says->real, shown = says->shown > 999.f ? 999.f : says->shown, ms = says->ms > 99.f ? 99.f : says->ms, most = says->most > 99.f ? 99.f : says->most;
    snprintf(s, sizeof(s), "FPS %d", (int)(real + .5f)); text(dots, 3, 2, WHITE, s); snprintf(s, sizeof(s), "FG %d", (int)(shown + .5f)); text(dots, 68, 2, GREEN, s);
    snprintf(s, sizeof(s), "%.1f MS", (double)ms); text(dots, 3, 11, WHITE, s); snprintf(s, sizeof(s), "MAX %.1f", (double)most); text(dots, 68, 11, ms > 0.f && most > ms * 1.5f ? MAGENTA : WHITE, s);
    for (uint32_t i = 0; i < PANEL_BARS && i < p->at; ++i) {        /* the newest at the right; a dot is 25 / 11 thousandths of a second */
        const uint32_t k = (p->at - 1 - i) % PANEL_BARS; if (!p->one[k].shown) continue;
        const float each = (float)p->one[k].us / (float)p->one[k].shown / 1000.f; int tall = (int)(each * TALL / 25.f + .5f); tall = tall < 1 ? 1 : tall > TALL ? TALL : tall;
        for (int y = 0; y < tall; ++y) for (int x = 0; x < 2; ++x) dot(dots, PANEL_WIDE - 2 - (int)i * 2 + x, FOOT - y, ms > 0.f && each > ms * 1.5f ? MAGENTA : GREEN);
    }
}
