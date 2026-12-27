/* See plan.h. */
#include <string.h>
#include "plan.h"

static struct fg_pass *add(struct fg_plan *p, int c, int shader, int output, uint32_t groups_of_w, uint32_t groups_of_h) {
    struct fg_pass *const s = &p->pass[c][p->passes[c]++]; memset(s, 0, sizeof(*s));
    s->shader = (uint8_t)shader; s->output = (uint8_t)output; s->alone = 1; s->across = (groups_of_w + 7) / 8; s->down = (groups_of_h + 7) / 8;
    return s;
}
static void from(struct fg_pass *s, int image) { s->input[s->inputs++] = (uint8_t)image; }

int fg_plan_make(struct fg_plan *p, uint32_t width, uint32_t height) {
    memset(p, 0, sizeof(*p)); if (width < 1280 || height < 720 || width > 3840 || height > 2160) return -1;
    int n = 0, luma[2][FG_LEVELS], field[FG_LEVELS], other[FG_LEVELS], levels = 0;
    for (; n < FG_WORK; ++n) p->image[n] = (struct fg_image){ width, height, FG_COLOUR };
    uint32_t w = (width + 3) / 4, h = (height + 3) / 4, lw[FG_LEVELS], lh[FG_LEVELS];       /* the field is a quarter of the picture at its finest */
    for (; levels < FG_LEVELS && (w < h ? w : h) >= 16; ++levels) {
        lw[levels] = w; lh[levels] = h;
        for (int c = 0; c < 2; ++c) { luma[c][levels] = n; p->image[n++] = (struct fg_image){ w, h, FG_R16F }; }
        field[levels] = n; p->image[n++] = (struct fg_image){ w, h, FG_RGBA16F }; other[levels] = n; p->image[n++] = (struct fg_image){ w, h, FG_RGBA16F };
        w = (w + 1) / 2; h = (h + 1) / 2;
    }
    const int still = n; p->image[n++] = (struct fg_image){ width, height, FG_R8 }; const int cut = n; p->image[n++] = (struct fg_image){ 1, 1, FG_R16F };
    p->images = n; if (levels < 3) return -1;
    for (int c = 0; c < 2; ++c) {
        const int now = FG_GAME + c, before = FG_GAME + 1 - c; struct fg_pass *s;
        for (int i = 0; i < levels; ++i) {
            s = add(p, c, FG_LUMA, luma[c][i], lw[i], lh[i]); from(s, i ? luma[c][i - 1] : now);
            s->number[0].u = lw[i]; s->number[1].u = lh[i]; s->number[2].u = i ? lw[i - 1] : width; s->number[3].u = i ? lh[i - 1] : height; s->number[4].u = i != 0;
        }
        p->first[c] = p->passes[c];
        s = add(p, c, FG_STILL, still, width, height); from(s, now); from(s, before); s->alone = 0;    /* (the coarsest flow does not touch it) */
        s->number[0].u = width; s->number[1].u = height; s->number[2].f = 6.f;
        for (int i = levels - 1; i >= 0; --i) {
            const int top = i == levels - 1;
            s = add(p, c, FG_FLOW, other[i], lw[i], lh[i]); from(s, luma[c][i]); from(s, luma[1 - c][i]); from(s, top ? luma[c][i] : field[i + 1]);    /* (the top has nothing coarser: not read) */
            s->number[0].u = lw[i]; s->number[1].u = lh[i]; s->number[2].u = top ? 1 : lw[i + 1]; s->number[3].u = top ? 1 : lh[i + 1]; s->number[4].u = !top; s->number[5].u = 3;
            const int times = top ? 9 : i == levels - 2 ? 3 : 1;    /* odd: it ends in field */
            for (int k = 0; k < times; ++k) { s = add(p, c, FG_FILL, k & 1 ? other[i] : field[i], lw[i], lh[i]); from(s, k & 1 ? field[i] : other[i]); s->number[0].u = lw[i]; s->number[1].u = lh[i]; s->number[2].f = .3f; }
        }
        s = add(p, c, FG_SELECT, other[0], lw[0], lh[0]); from(s, luma[c][0]); from(s, luma[1 - c][0]); from(s, field[0]); s->number[0].u = lw[0]; s->number[1].u = lh[0];
        s = add(p, c, FG_CUT, cut, 1, 1); from(s, now); from(s, before); from(s, other[0]); s->number[0].u = width; s->number[1].u = height; s->number[2].f = 4.f;
        s = add(p, c, FG_BETWEEN, FG_OURS + c, width, height); from(s, now); from(s, before); from(s, other[0]); from(s, field[1]); from(s, still); from(s, cut);
        s->number[0].u = width; s->number[1].u = height; s->number[2].f = 6.f; s->number[3].u = 3; s->number[4].f = .9f; s->number[5].f = 64.f; s->number[6].f = 8.f; s->number[7].f = .5f;
        s->number[8].f = 1.f; s->number[9].f = 4.f; s->number[10].u = lw[1]; s->number[11].u = lh[1]; s->number[12].f = .5f;
    }
    return 0;
}
