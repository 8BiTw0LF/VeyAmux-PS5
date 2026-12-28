/* See frames.h. The words themselves are FGNG's (fgng/). */
#include <string.h>
#include "fgng/gpu/ng_gpu.h"
#include "frames.h"

#define UP(n, to) (((n) + (to) - 1) / (to) * (to))
enum { MOST_WORDS = 8192, MOST_MARKS = 160 };

static const struct ngs_header *shader(int i) { return (const struct ngs_header *)(const void *)frames_shader[i]; }
struct making { struct ng_words w; uint32_t *first; uint32_t *marks; uint32_t marked, count; uint64_t base; };
static void mark(struct making *m, const uint32_t *word) { if (m->marked < MOST_MARKS && !m->w.overflow) m->marks[m->marked++] = (uint32_t)(word - m->first) | m->count << 16; else m->w.overflow = 1; }
static void barrier(struct making *m) {             /* what follows sees all that came before */
    uint32_t *const at = m->w.at; ++m->count; ng_emit_barrier(&m->w, m->base + FRAMES_FENCE, 0); if (!m->w.overflow) { mark(m, at + 5); mark(m, at + 12); }
}
static void finish(struct making *m) {              /* the results are in memory, for the screen and for the processor; the commands behind wait for it */
    uint32_t *at = m->w.at; ++m->count; ng_emit_done(&m->w, m->base + FRAMES_DONE, 0); if (!m->w.overflow) mark(m, at + 5);
    at = m->w.at; ng_emit_wait(&m->w, m->base + FRAMES_DONE, 0); if (!m->w.overflow) mark(m, at + 4);
}

int frames_build(uint32_t width, uint32_t height, uint64_t base, const uint64_t picture[2], int ten, unsigned char *made, struct frames *out) {
    static struct fg_plan plan; static struct ng_image image[FG_IMAGES]; uint64_t code[FG_SHADERS];
    memset(out, 0, sizeof(*out)); memset(made, 0, FRAMES_HEAD - FRAMES_MADE); memset(image, 0, sizeof(image));
    if (fg_plan_make(&plan, width, height)) return FRAMES_SIZE;
    if ((base & 0xffff) || (base + FRAMES_HEAD) >> 32 != base >> 32 || (picture[0] & 0xffff) || (picture[1] & 0xffff) || !picture[0] || !picture[1] || picture[0] == picture[1]) return FRAMES_PLACE;
    uint64_t at = base + FRAMES_HEAD;
    for (int i = 0; i < plan.images; ++i) {
        static const uint8_t formats[] = { NG_FMT_RGBA8, NG_FMT_R8, NG_FMT_R16F, NG_FMT_RGBA16F }; const struct fg_image *const p = &plan.image[i]; const enum ng_format f = p->format == FG_COLOUR && ten ? NG_FMT_RGB10A2 : (enum ng_format)formats[p->format];
        if (i < FG_WORK ? ng_image_tiled(&image[i], f, p->width, p->height) : ng_image_linear(&image[i], f, p->width, p->height)) return FRAMES_SIZE;
        if (i < FG_OURS) image[i].address = picture[i];
        else if (i < FG_WORK) { image[i].address = base + FRAMES_HEAD + (uint64_t)(i - FG_OURS) * FRAMES_PICTURE; if (image[i].bytes > FRAMES_PICTURE) return FRAMES_SIZE; at = image[i].address + FRAMES_PICTURE; }
        else { image[i].address = at; at += UP(image[i].bytes, 0x10000); }
        out->image[i] = image[i].address;
    }
    if (at > base + FRAMES_BYTES) return FRAMES_ROOM;
    /* the shaders, then for every pass its table and its numbers, then the commands */
    size_t used = 0; const size_t room = FRAMES_HEAD - FRAMES_MADE; const uint64_t here = base + FRAMES_MADE;
    for (int i = 0; i < FG_SHADERS; ++i) {
        const struct ngs_header *const s = shader(i); if (ng_shader_check(frames_shader[i], (uint32_t)(frames_shader_end[i] - frames_shader[i])) || s->address32_hi != base >> 32) return FRAMES_SHADER;
        used = UP(used, 256); if (used + s->code_bytes + 256 > room) return FRAMES_ROOM;
        memcpy(made + used, frames_shader[i] + s->header_bytes, s->code_bytes); code[i] = here + used; used += s->code_bytes + 256;    /* (the chip reads a little ahead) */
    }
    for (int c = 0; c < 2; ++c) {
        static uint32_t words[MOST_WORDS], marks[MOST_MARKS]; struct making m = { { words, words + MOST_WORDS, 0 }, words, marks, 0, 0, base }; struct frames_run *const run = &out->run[c];
        barrier(&m);                                /* the game's own drawing is finished */
        for (int i = 0; i < plan.passes[c]; ++i) {
            const struct fg_pass *const p = &plan.pass[c][i]; const struct ngs_header *const s = shader(p->shader); uint32_t entry[12]; const struct ngs_binding *b; unsigned found = 0;
            if (i == plan.first[c]) { finish(&m); run->words_first = (uint32_t)(m.w.at - words); run->marks_first = m.marked; ng_emit_stamp(&m.w, base + FRAMES_CLOCK); }
            used = UP(used, 64); const size_t table = used; used += UP(s->table_bytes, 64); const size_t numbers = used; used += sizeof(p->number); if (used > room) return FRAMES_ROOM;
            memcpy(made + numbers, p->number, sizeof(p->number));
            if ((b = ng_shader_binding(s, 0)) && b->type == NGS_UNIFORM_BUFFER) { ng_desc_uniform_buffer(entry, here + numbers, sizeof(p->number)); memcpy(made + table + b->offset, entry, 16); ++found; } else return FRAMES_SHADER;
            for (int k = 0; k < p->inputs; ++k) if ((b = ng_shader_binding(s, 1u + (unsigned)k))) { if (b->type != NGS_SAMPLED_IMAGE) return FRAMES_SHADER; ng_desc_sampled_image(entry, &image[p->input[k]], NG_BILINEAR); memcpy(made + table + b->offset, entry, 48); ++found; }
            if ((b = ng_shader_binding(s, 16)) && b->type == NGS_STORAGE_IMAGE) { ng_desc_storage_image(entry, &image[p->output]); memcpy(made + table + b->offset, entry, 32); ++found; } else return FRAMES_SHADER;
            if (found != s->binding_count || s->workgroup[0] != 8 || s->workgroup[1] != 8) { if (p->shader != FG_CUT || found != s->binding_count) return FRAMES_SHADER; }
            if (ng_emit_dispatch_ex(&m.w, s, code[p->shader], here + table, p->across, p->down, p->alone)) return FRAMES_ROOM;
            if (p->alone && i + 1 != plan.passes[c] && i + 1 != plan.first[c]) barrier(&m);
            if (i + 1 == plan.first[c]) barrier(&m);
        }
        ng_emit_stamp(&m.w, base + FRAMES_CLOCK + 8); finish(&m);
        run->words_all = (uint32_t)(m.w.at - words); run->marks_all = m.marked; run->raise = m.count;
        used = UP(used, 64); if (m.w.overflow || used + run->words_all * 4u + m.marked * 4u > room) return FRAMES_ROOM;
        memcpy(made + used, words, run->words_all * 4u); run->words = here + used; used += run->words_all * 4u;
        memcpy(made + used, marks, m.marked * 4u); run->marks = here + used; used += m.marked * 4u;
    }
    out->size = used; return FRAMES_OK;
}

/* one pass of an old screen: its numbers and table behind what is there already, its work in the list */
static int pass(struct making *m, int look, uint64_t code, const struct ng_image *from, const struct ng_image *to, unsigned char *made, size_t *used) {
    const struct ngs_header *const s = (const void *)frames_look[look]; const uint32_t number[8] = { from->width, from->height, to->width, to->height }; const uint64_t here = m->base + FRAMES_MADE; const size_t table = UP(*used, 64), numbers = table + UP(s->table_bytes, 64);
    const struct ngs_binding *const n = ng_shader_binding(s, 0), *const in = ng_shader_binding(s, 1), *const out = ng_shader_binding(s, 16); uint32_t entry[12];
    if (numbers + sizeof(number) > FRAMES_HEAD - FRAMES_MADE) return FRAMES_ROOM;
    if (!n || !in || !out || n->type != NGS_UNIFORM_BUFFER || in->type != NGS_SAMPLED_IMAGE || out->type != NGS_STORAGE_IMAGE || s->binding_count != 3 || s->workgroup[0] != 8 || s->workgroup[1] != 8) return FRAMES_SHADER;
    *used = numbers + sizeof(number); memcpy(made + numbers, number, sizeof(number));
    ng_desc_uniform_buffer(entry, here + numbers, sizeof(number)); memcpy(made + table + n->offset, entry, 16);
    ng_desc_sampled_image(entry, from, NG_BILINEAR); memcpy(made + table + in->offset, entry, 48);
    ng_desc_storage_image(entry, to); memcpy(made + table + out->offset, entry, 32);
    return ng_emit_dispatch_ex(&m->w, s, code, here + table, ng_groups(to->width, 8), ng_groups(to->height, 8), 1) ? FRAMES_ROOM : FRAMES_OK;
}
int frames_crt(int look, uint32_t width, uint32_t height, uint64_t base, const uint64_t *picture, uint32_t count, int ten, unsigned char *made, struct frames *out) {
    const enum ng_format f = ten ? NG_FMT_RGB10A2 : NG_FMT_RGBA8; struct ng_image small, whole; uint64_t code[2]; size_t used = 0; const uint64_t here = base + FRAMES_MADE;
    memset(out, 0, sizeof(*out)); memset(made, 0, FRAMES_HEAD - FRAMES_MADE);
    if (look < FRAMES_GEOM || look >= FRAMES_LOOKS || width < 1280 || width > 3840 || height < 720 || height > 2160 || !count || count > FRAMES_SETS) return FRAMES_SIZE;
    if ((base & 0xffff) || (base + FRAMES_HEAD) >> 32 != base >> 32) return FRAMES_PLACE;
    for (uint32_t i = 0; i < count; ++i) if (!picture[i] || (picture[i] & 0xffff)) return FRAMES_PLACE;
    if (ng_image_linear(&small, f, look == FRAMES_LCD ? (width * 480 / height + 1) & ~1u : 1280, 480) || ng_image_tiled(&whole, f, width, height)) return FRAMES_SIZE;     /* (as crtGrid in app/crt_looks.h) */
    small.address = out->image[0] = base + FRAMES_HEAD; out->width = small.width; out->height = small.height; out->pitch = small.pitch;
    if (FRAMES_HEAD + small.bytes > FRAMES_CRT_BYTES) return FRAMES_ROOM;
    for (int i = 0; i < 2; ++i) {
        const int k = i ? look : 0; const struct ngs_header *const s = (const void *)frames_look[k]; if (ng_shader_check(frames_look[k], (uint32_t)(frames_look_end[k] - frames_look[k])) || s->address32_hi != base >> 32) return FRAMES_SHADER;
        used = UP(used, 256); if (used + s->code_bytes + 256 > FRAMES_HEAD - FRAMES_MADE) return FRAMES_ROOM;
        memcpy(made + used, frames_look[k] + s->header_bytes, s->code_bytes); code[i] = here + used; used += s->code_bytes + 256;
    }
    for (uint32_t c = 0; c < count; ++c) {
        static uint32_t words[MOST_WORDS], marks[MOST_MARKS]; struct making m = { { words, words + MOST_WORDS, 0 }, words, marks, 0, 0, base }; struct frames_run *const run = &out->run[c]; int e;
        whole.address = picture[c]; barrier(&m); ng_emit_stamp(&m.w, base + FRAMES_CLOCK);          /* the game's own drawing is finished */
        if ((e = pass(&m, 0, code[0], &whole, &small, made, &used))) return e;
        ng_emit_stamp(&m.w, base + FRAMES_CLOCK + 8); finish(&m); run->words_first = (uint32_t)(m.w.at - words); run->marks_first = m.marked;
        barrier(&m); if ((e = pass(&m, look, code[1], &small, &whole, made, &used))) return e;
        ng_emit_stamp(&m.w, base + FRAMES_CLOCK + 8); finish(&m); run->words_all = (uint32_t)(m.w.at - words); run->marks_all = m.marked; run->raise = m.count;
        used = UP(used, 64); if (m.w.overflow || used + run->words_all * 4u + m.marked * 4u > FRAMES_HEAD - FRAMES_MADE) return FRAMES_ROOM;
        memcpy(made + used, words, run->words_all * 4u); run->words = here + used; used += run->words_all * 4u;
        memcpy(made + used, marks, m.marked * 4u); run->marks = here + used; used += m.marked * 4u;
    }
    out->size = used; return FRAMES_OK;
}

/* Some games say 10 bits a colour and store 8. With 8 the top byte is how solid the pixel is: the same everywhere. With 10 it is two such
 * bits and the upper six of a colour. */
int frames_bits(const uint32_t *p, size_t n) {
    uint32_t top = 0, two = 0, low = 0; if (n < 256) return 0;
    for (size_t i = 1; i < n; ++i) { top += p[i] >> 24 != p[0] >> 24; two += p[i] >> 30 != p[0] >> 30; low += (p[i] ^ p[i - 1]) & 0xffffff ? 1 : 0; }
    if (low < n / 16) return 0;                     /* (one flat colour) */
    if (!top) return p[0] >> 24 == 0xff ? 8 : p[0] >> 24 == 0xc0 ? 10 : 0;
    return two ? 8 : 10;
}
