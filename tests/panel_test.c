/* The small panel: what it reads out of a game's pictures, and that its dots stay where they belong. With an argument it is printed. */
#include <stdio.h>
#include <string.h>
#include "../helper/panel.h"
static int bad; static void check(int ok, const char *what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
static struct panel p; static uint32_t dots[PANEL_WORDS];
static struct panel_says play(uint32_t count, uint32_t us, int each, int step, int slow) { memset(&p, 0, sizeof(p)); for (int i = 0; i < 200; ++i) { panel_add(&p, count, us); count += (uint32_t)each; us += (uint32_t)(i == 180 ? slow : step); } const struct panel_says s = panel_reads(&p); panel_draw(&p, &s, dots); return s; }
static int about(float a, float b) { return a > b * .98f && a < b * 1.02f; }
int main(int argc, char **argv) {
    (void)argv; struct panel_says s = play(5, 1000, 2, 16667, 16667); check(about(s.real, 60) && about(s.shown, 120) && about(s.ms, 8.33f) && about(s.most, 8.33f), "60 a second, 120 with ours");
    s = play(0xffffff00u, 0xffff0000u, 3, 25000, 25000); check(about(s.real, 40) && about(s.shown, 120), "40 and 120, as both counts go round");
    s = play(5, 1000, 2, 16667, 50000); check(about(s.most, 25.f) && s.shown < 119, "one that stays too long is seen");
    int lit[3] = { 0, 0, 0 }; for (int y = 0; y < PANEL_HIGH; ++y) { for (int x = 0; x < PANEL_WIDE; ++x) { const int c = (int)(dots[y * 4 + x / 32] >> (x & 31) & 1) | (int)(dots[128 + y * 4 + x / 32] >> (x & 31) & 1) << 1; if (c) ++lit[c - 1]; if (argc > 1) putchar(" #o@"[c]); } if (argc > 1) putchar('\n'); }
    check(lit[0] > 100 && lit[1] > 200 && lit[2] > 10, "all three colours are used");
    memset(&p, 0, sizeof(p)); panel_add(&p, 7, 7); s = panel_reads(&p); panel_draw(&p, &s, dots); check(s.real == 0 && s.shown == 0, "nothing yet: no numbers made up"); return bad != 0;
}
