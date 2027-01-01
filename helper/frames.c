/* See frames.h. The words themselves are FGNG's (fgng/). */
#include <string.h>
#include "fgng/gpu/ng_gpu.h"
#include "frames.h"

#define UP(n, to) (((n) + (to) - 1) / (to) * (to))
enum { MOST_WORDS = 8192, MOST_MARKS = 160 };

/* A shader reaches its table by 32 bits of the address; the upper half stands in its code, in one place (s_mov_b32 s3, 2: tests/frames_test.c holds that against all of
 * them). So it can be made for any 4 GiB up to the 64th: what a game leaves free is not always in the third */
enum { HEADS = FG_SHADERS + FRAMES_LOOKS + 1, PANEL_HEAD = HEADS - 1 };
static union { struct ngs_header head; unsigned char bytes[512]; } heads[HEADS];
static const struct ngs_header *reach(int at, const unsigned char *file, const unsigned char *end, uint64_t base) {
    const struct ngs_header *const s = (const void *)file; const uint32_t hi = (uint32_t)(base >> 32); int places = 0;
    if (ng_shader_check(file, (uint32_t)(end - file)) || s->header_bytes > sizeof(heads[at]) || !hi || hi > 64) return NULL;
    for (uint32_t i = 0; i + 4 <= s->code_bytes && i < 256; i += 4) { uint32_t w; memcpy(&w, file + s->header_bytes + i, 4); places += (w & 0xff80ffffu) == 0xbe800380u + s->address32_hi; }
    if (places != 1) return NULL;
    memcpy(&heads[at], file, s->header_bytes); heads[at].head.address32_hi = hi; return &heads[at].head;
}
static void put_code(unsigned char *to, const unsigned char *file, uint64_t base) {
    const struct ngs_header *const s = (const void *)file; memcpy(to, file + s->header_bytes, s->code_bytes);
    for (uint32_t i = 0; i + 4 <= s->code_bytes && i < 256; i += 4) { uint32_t w; memcpy(&w, to + i, 4); if ((w & 0xff80ffffu) == 0xbe800380u + s->address32_hi) { w = (w & ~0xffu) | (0x80u + (uint32_t)(base >> 32)); memcpy(to + i, &w, 4); return; } }
}
static const struct ngs_header *shader(int i) { return &heads[i].head; }
struct making { struct ng_words w; uint32_t *first; uint32_t *marks; uint32_t marked, count; uint64_t base; int tight; uint32_t *tidied; };
/* The chip keeps its settings from one piece of work to the next, and most are the same for all of them: one that says what is known already goes. That is half of all the
 * words, and there are games whose lists have no room for more than 2048 at a time (Phantom Blade Zero). Only our own words are looked at, from the first on */
static void tidy(struct making *m) {
    static uint32_t value[0x400]; static unsigned char known[0x400]; uint32_t *from = m->tidied, *to = from; if (!from || m->w.overflow) return;
    if (from == m->first) memset(known, 0, sizeof(known));
    while (from < m->w.at) {
        const uint32_t size = (from[0] >> 16 & 0x3fff) + 2, set = (from[0] >> 8 & 0xff) == 0x76, reg = from[1]; int news = !set || reg + size > 0x400; if (from + size > m->w.at) { m->w.overflow = 1; return; }
        if (!news) for (uint32_t i = 0; i + 2 < size; ++i) { news |= !known[reg + i] || value[reg + i] != from[2 + i]; known[reg + i] = 1; value[reg + i] = from[2 + i]; }
        if (news) { memmove(to, from, size * 4u); to += size; }
        from += size;
    }
    m->w.at = m->tidied = to;
}
static void mark(struct making *m, const uint32_t *word) { if (m->marked < MOST_MARKS && !m->w.overflow) m->marks[m->marked++] = (uint32_t)(word - m->first) | m->count << 16; else m->w.overflow = 1; }
/* The chip reads the keys of a compressed picture through a cache of its own (Mesa's GLM); and the drawing half may still hold some of them */
enum { KEYS_TOO = 0x3000, KEYS_EVENT = 0x2e };
static void keys_out(struct making *m) { if (m->tight && m->w.at + 2 <= m->w.end) { m->w.at[0] = 0xc0004600u; m->w.at[1] = KEYS_EVENT; m->w.at += 2; } }
/* a compressed picture, as the chip's reading half wants it said (words 6 and 7; the same bits as in a game's own words, FGNG games/gta6) */
static void tighten(uint32_t *entry, const struct frames_tight *t, uint64_t keys) { entry[6] = (t->control >> 2 & 3) << 15 | (t->control >> 5 & 3) << 17 | (t->aligned ? 1u << 19 : 0) | 1u << 21 | 1u << 22 | (uint32_t)(keys >> 8 & 0xff) << 24; entry[7] = (uint32_t)(keys >> 16); }
static void barrier(struct making *m) {             /* what follows sees all that came before */
    tidy(m); uint32_t *const at = m->w.at; ++m->count; ng_emit_barrier(&m->w, m->base + FRAMES_FENCE, 0); if (!m->w.overflow) { mark(m, at + 5); mark(m, at + 12); if (m->tight) at[1] |= KEYS_TOO; }
}
static void finish(struct making *m) {              /* the results are in memory, for the screen and for the processor; the commands behind wait for it */
    tidy(m); uint32_t *at = m->w.at; ++m->count; ng_emit_done(&m->w, m->base + FRAMES_DONE, 0); if (!m->w.overflow) mark(m, at + 5);
    at = m->w.at; ng_emit_wait(&m->w, m->base + FRAMES_DONE, 0); if (!m->w.overflow) mark(m, at + 4);
}

/* the panel: its code, its numbers and dots, then a table for each picture it goes over */
enum { PANEL_NUMBERS = 0x400, PANEL_TABLES = 0x900, PANEL_TABLE = 64, PANEL_SLOTS = (FRAMES_PANEL - PANEL_TABLES) / PANEL_TABLE, PANEL_X = 128, PANEL_Y = 32 };
static int panel_on;
void frames_panel(int wanted) { panel_on = wanted; }
int frames_panel_wanted(void) { return panel_on; }
int frames_panel_lay(uint64_t base, uint64_t at, unsigned char *here, uint32_t height, int ten) {
    const struct ngs_header *const s = reach(PANEL_HEAD, frames_panel_shader, frames_panel_shader_end, base); const uint32_t scale = height < 1080 ? 2 : height / 540; const struct { uint32_t left, top, scale; float light; } number = { scale * 16, scale * 16, scale, ten ? .58f : .9f };      /* (10 bits may be HDR, where the whole of it is far too bright) */
    if (!s || s->code_bytes + 256 > PANEL_NUMBERS || s->table_bytes > PANEL_TABLE || s->binding_count != 2 || (at & 255)) return FRAMES_SHADER;
    memset(here, 0, FRAMES_PANEL); put_code(here, frames_panel_shader, base); memcpy(here + PANEL_NUMBERS, &number, sizeof(number)); return FRAMES_OK;
}
int frames_panel_draw(struct ng_words *w, uint64_t at, unsigned char *here, uint32_t slot, const struct ng_image *to, const struct frames_tight *tight, uint64_t keys) {
    const struct ngs_header *const s = shader(PANEL_HEAD); const struct ngs_binding *const n = ng_shader_binding(s, 0), *const out = ng_shader_binding(s, 16); uint32_t entry[12]; const uint32_t table = PANEL_TABLES + slot * PANEL_TABLE, scale = to->height < 1080 ? 2 : to->height / 540;
    if (slot >= PANEL_SLOTS) return FRAMES_ROOM;
    if (!n || !out || n->type != NGS_UNIFORM_BUFFER || out->type != NGS_STORAGE_IMAGE) return FRAMES_SHADER;
    ng_desc_storage_buffer(entry, at + PANEL_NUMBERS, 1040);       /* (its dots are looked up one by one: a buffer of 16 bytes a piece gives nothing but zeros then) */
    memcpy(here + table + n->offset, entry, 16);
    ng_desc_storage_image(entry, to); if (tight) { tighten(entry, tight, keys); entry[6] |= 1u << 20; } memcpy(here + table + out->offset, entry, 32);       /* (bit 20: written compressed too, AMD's GFX10.3 registers as Mesa has them) */
    return ng_emit_dispatch_ex(w, s, at, at + table, ng_groups(PANEL_X * scale, 8), ng_groups(PANEL_Y * scale, 8), 1) ? FRAMES_ROOM : FRAMES_OK;
}

int frames_build(uint32_t width, uint32_t height, uint64_t base, uint64_t far, const uint64_t *picture, uint32_t count, uint32_t own, uint32_t each, int ten, const struct frames_tight *tight, unsigned char *made, struct frames *out) {
    uint64_t keys[2];
    static struct fg_plan plan; static struct ng_image image[FG_IMAGES]; uint64_t code[FG_SHADERS];
    memset(out, 0, sizeof(*out)); memset(made, 0, FRAMES_HEAD - FRAMES_MADE); memset(image, 0, sizeof(image));
    if (fg_plan_make(&plan, width, height)) return FRAMES_SIZE;
    if ((base & 0xffff) || (base + FRAMES_HEAD) >> 32 != base >> 32) return FRAMES_PLACE;
    if (count < 2 || count > 4 || each < 1 || each > 2 || (own != count && (own != 2 || count != 3))) return FRAMES_SIZE;
    if (tight) for (uint32_t i = 0; i < count; ++i) if (!tight->keys[i] || tight->keys[i] & 255) return FRAMES_PLACE;
    for (uint32_t i = 0; i < count; ++i) if (!picture[i] || (picture[i] & 0xffff) || picture[i] == picture[(i + 1) % count]) return FRAMES_PLACE;
    const uint32_t whole = frames_picture(width, height); const uint64_t ours = far; uint64_t at = ours + (uint64_t)own * each * whole;
    for (int i = 0; i < plan.images; ++i) {
        static const uint8_t formats[] = { NG_FMT_RGBA8, NG_FMT_R8, NG_FMT_R16F, NG_FMT_RGBA16F }; const struct fg_image *const p = &plan.image[i]; const enum ng_format f = p->format == FG_COLOUR && ten ? NG_FMT_RGB10A2 : (enum ng_format)formats[p->format];
        if (i < FG_WORK ? ng_image_tiled(&image[i], f, p->width, p->height) : ng_image_linear(&image[i], f, p->width, p->height)) return FRAMES_SIZE;
        if (i < FG_OURS) image[i].address = picture[i];
        else if (i < FG_WORK) { image[i].address = ours + (uint64_t)(i - FG_OURS) * whole; if (image[i].bytes > whole) return FRAMES_SIZE; }
        else { image[i].address = at; at += UP(image[i].bytes, 0x10000); }
        out->image[i] = image[i].address;
    }
    if (at + FRAMES_HEAD > far + frames_bytes(width, height, own * each)) return FRAMES_ROOM;
    /* the shaders, then for every pass its table and its numbers, then the commands */
    size_t used = 0; const size_t room = FRAMES_HEAD - FRAMES_MADE; const uint64_t here = base + FRAMES_MADE;
    for (int i = 0; i < FG_SHADERS; ++i) {
        const struct ngs_header *const s = reach(i, frames_shader[i], frames_shader_end[i], base); if (!s) return FRAMES_SHADER;
        used = UP(used, 256); if (used + s->code_bytes + 256 > room) return FRAMES_ROOM;
        put_code(made + used, frames_shader[i], base); code[i] = here + used; used += s->code_bytes + 256;    /* (the chip reads a little ahead) */
    }
    const size_t panel = UP(used, 256); if (panel_on) { used = panel + FRAMES_PANEL; if (used > room) return FRAMES_ROOM; if (frames_panel_lay(base, here + panel, made + panel, height, ten)) return FRAMES_SHADER; out->panel = here + panel + PANEL_NUMBERS + 16; }
    for (uint32_t r = 0; r < (count & 1 ? count * 2 : count); ++r) {
        const uint32_t now = r % count, c = count & 1 ? r / count : r & 1; image[FG_GAME + c].address = picture[now]; image[FG_GAME + (c ^ 1)].address = picture[(now + count - 1) % count]; image[FG_OURS + c].address = ours + (uint64_t)(own < count ? c : now) * whole;
        if (tight) { keys[c] = tight->keys[now]; keys[c ^ 1] = tight->keys[(now + count - 1) % count]; }
        static uint32_t words[MOST_WORDS], marks[MOST_MARKS]; struct making m = { { words, words + MOST_WORDS, 0 }, words, marks, 0, 0, base, tight != NULL, words }; struct frames_run *const run = &out->run[r];
        keys_out(&m); barrier(&m);                  /* the game's own drawing is finished */
        for (int i = 0; i < plan.passes[c] + (int)each - 1; ++i) {
            const int more = i == plan.passes[c]; struct fg_pass one = plan.pass[c][more ? i - 1 : i]; const struct fg_pass *const p = &one; if (more) one.number[12].f = 2.f / 3.f; if (panel_on && p->shader == FG_BETWEEN) { const float scale = height < 1080 ? 2.f : (float)(height / 540); one.number[13].f = 16 * scale; one.number[14].f = (16 + PANEL_X) * scale; one.number[15].f = (16 + PANEL_Y) * scale; }      /* (it lies on the picture before: nothing is made from it) */ const struct ngs_header *const s = shader(p->shader); uint32_t entry[12]; const struct ngs_binding *b; unsigned found = 0;
            if (i == plan.first[c]) { finish(&m); run->words_first = (uint32_t)(m.w.at - words); run->marks_first = m.marked; ng_emit_stamp(&m.w, base + FRAMES_CLOCK); }
            used = UP(used, 64); const size_t table = used; used += UP(s->table_bytes, 64); const size_t numbers = used; used += sizeof(p->number); if (used > room) return FRAMES_ROOM;
            memcpy(made + numbers, p->number, sizeof(p->number)); if (i + 1 == plan.passes[c]) out->when[r] = here + numbers + 48;
            if ((b = ng_shader_binding(s, 0)) && b->type == NGS_UNIFORM_BUFFER) { ng_desc_uniform_buffer(entry, here + numbers, sizeof(p->number)); memcpy(made + table + b->offset, entry, 16); ++found; } else return FRAMES_SHADER;
            for (int k = 0; k < p->inputs; ++k) if ((b = ng_shader_binding(s, 1u + (unsigned)k))) { if (b->type != NGS_SAMPLED_IMAGE) return FRAMES_SHADER; ng_desc_sampled_image(entry, &image[p->input[k]], NG_BILINEAR); if (tight && p->input[k] < FG_OURS) tighten(entry, tight, keys[p->input[k]]); memcpy(made + table + b->offset, entry, 48); ++found; }
            if ((b = ng_shader_binding(s, 16)) && b->type == NGS_STORAGE_IMAGE) { struct ng_image to = image[p->output]; if (more) to.address += (uint64_t)own * whole; ng_desc_storage_image(entry, &to); memcpy(made + table + b->offset, entry, 32); ++found; } else return FRAMES_SHADER;
            if (found != s->binding_count || s->workgroup[0] != 8 || s->workgroup[1] != 8) { if (p->shader != FG_CUT || found != s->binding_count) return FRAMES_SHADER; }
            if (ng_emit_dispatch_ex(&m.w, s, code[p->shader], here + table, p->across, p->down, p->alone)) return FRAMES_ROOM;
            if (p->alone && i + 1 < plan.passes[c] && i + 1 != plan.first[c]) barrier(&m);
            if (i + 1 == plan.first[c]) barrier(&m);
            if (i + 1 < plan.passes[c]) continue;
            if (panel_on) {
                struct ng_image to = image[FG_OURS + c]; if (more) to.address += (uint64_t)own * whole;
                barrier(&m); if (frames_panel_draw(&m.w, here + panel, made + panel, r * 3 + (more ? 1 : 0), &to, NULL, 0) || (!more && frames_panel_draw(&m.w, here + panel, made + panel, r * 3 + 2, &image[FG_GAME + c], tight, tight ? keys[c] : 0))) return FRAMES_ROOM;
                if (tight) barrier(&m);             /* (the keys too) */
            }
            ng_emit_stamp(&m.w, base + FRAMES_CLOCK + 8); finish(&m);
            run->words_more = (uint32_t)(m.w.at - words); run->marks_more = m.marked; if (!more) { run->words_all = run->words_more; run->marks_all = run->marks_more; }
        }
        run->raise = m.count;
        used = UP(used, 64); if (m.w.overflow || used + run->words_more * 4u + m.marked * 4u > room) return FRAMES_ROOM;
        memcpy(made + used, words, run->words_more * 4u); run->words = here + used; used += run->words_more * 4u;
        memcpy(made + used, marks, m.marked * 4u); run->marks = here + used; used += m.marked * 4u;
    }
    out->size = used; return FRAMES_OK;
}

/* one pass of an old screen: its numbers and table behind what is there already, its work in the list */
static int pass(struct making *m, int look, uint64_t code, const struct ng_image *from, const struct ng_image *to, const struct frames_tight *tight, uint64_t keys, unsigned char *made, size_t *used) {
    const struct ngs_header *const s = &heads[FG_SHADERS + look].head; const uint32_t number[8] = { from->width, from->height, to->width, to->height }; const uint64_t here = m->base + FRAMES_MADE; const size_t table = UP(*used, 64), numbers = table + UP(s->table_bytes, 64);
    const struct ngs_binding *const n = ng_shader_binding(s, 0), *const in = ng_shader_binding(s, 1), *const out = ng_shader_binding(s, 16); uint32_t entry[12];
    if (numbers + sizeof(number) > FRAMES_HEAD - FRAMES_MADE) return FRAMES_ROOM;
    if (!n || !in || !out || n->type != NGS_UNIFORM_BUFFER || in->type != NGS_SAMPLED_IMAGE || out->type != NGS_STORAGE_IMAGE || s->binding_count != 3 || s->workgroup[0] != 8 || s->workgroup[1] != 8) return FRAMES_SHADER;
    *used = numbers + sizeof(number); memcpy(made + numbers, number, sizeof(number));
    ng_desc_uniform_buffer(entry, here + numbers, sizeof(number)); memcpy(made + table + n->offset, entry, 16);
    ng_desc_sampled_image(entry, from, NG_BILINEAR); if (tight) tighten(entry, tight, keys); memcpy(made + table + in->offset, entry, 48);
    ng_desc_storage_image(entry, to); memcpy(made + table + out->offset, entry, 32);
    return ng_emit_dispatch_ex(&m->w, s, code, here + table, ng_groups(to->width, 8), ng_groups(to->height, 8), 1) ? FRAMES_ROOM : FRAMES_OK;
}
/* tight: of compressed pictures, and then the large one is ours, behind the rest of the block; peek: only the small one */
static int smaller(int look, uint32_t width, uint32_t height, uint64_t base, uint64_t far, const uint64_t *picture, uint32_t count, int ten, const struct frames_tight *tight, int peek, unsigned char *made, struct frames *out) {
    const enum ng_format f = ten ? NG_FMT_RGB10A2 : NG_FMT_RGBA8; struct ng_image small, whole; uint64_t code[2] = { 0 }; size_t used = 0; const uint64_t here = base + FRAMES_MADE;
    memset(out, 0, sizeof(*out)); memset(made, 0, FRAMES_HEAD - FRAMES_MADE);
    if (look < FRAMES_GEOM || look >= FRAMES_LOOKS || width < 1280 || width > 3840 || height < 720 || height > 2160 || !count || count > FRAMES_SETS) return FRAMES_SIZE;
    if ((base & 0xffff) || (base + FRAMES_HEAD) >> 32 != base >> 32) return FRAMES_PLACE;
    for (uint32_t i = 0; i < count; ++i) if (!picture[i] || (picture[i] & 0xffff)) return FRAMES_PLACE;
    if (ng_image_linear(&small, f, look == FRAMES_LCD ? (width * 480 / height + 1) & ~1u : 1280, 480) || ng_image_tiled(&whole, f, width, height)) return FRAMES_SIZE;     /* (as crtGrid in app/crt_looks.h) */
    small.address = out->image[0] = base + FRAMES_HEAD; out->width = small.width; out->height = small.height; out->pitch = small.pitch;
    if (FRAMES_HEAD + small.bytes > FRAMES_CRT_BYTES) return FRAMES_ROOM;
    for (int i = 0; i < (peek ? 1 : 2); ++i) {
        const int k = i ? look : 0; const struct ngs_header *const s = reach(FG_SHADERS + k, frames_look[k], frames_look_end[k], base); if (!s) return FRAMES_SHADER;
        used = UP(used, 256); if (used + s->code_bytes + 256 > FRAMES_HEAD - FRAMES_MADE) return FRAMES_ROOM;
        put_code(made + used, frames_look[k], base); code[i] = here + used; used += s->code_bytes + 256;
    }
    const size_t panel = UP(used, 256); const int over = panel_on && !peek; if (over) { used = panel + FRAMES_PANEL; if (used > FRAMES_HEAD - FRAMES_MADE) return FRAMES_ROOM; if (frames_panel_lay(base, here + panel, made + panel, height, ten)) return FRAMES_SHADER; out->panel = here + panel + PANEL_NUMBERS + 16; }
    for (uint32_t c = 0; c < count; ++c) {
        static uint32_t words[MOST_WORDS], marks[MOST_MARKS]; struct making m = { { words, words + MOST_WORDS, 0 }, words, marks, 0, 0, base, tight != NULL, words }; struct frames_run *const run = &out->run[c]; int e;
        whole.address = picture[c]; keys_out(&m); barrier(&m); ng_emit_stamp(&m.w, base + FRAMES_CLOCK);          /* the game's own drawing is finished */
        if ((e = pass(&m, 0, code[0], &whole, &small, tight, tight ? tight->keys[c] : 0, made, &used))) return e;
        ng_emit_stamp(&m.w, base + FRAMES_CLOCK + 8); finish(&m); run->words_first = (uint32_t)(m.w.at - words); run->marks_first = m.marked;
        if (!peek) {
            if (tight) whole.address = far + (uint64_t)c * frames_picture(width, height);
            barrier(&m); if ((e = pass(&m, look, code[1], &small, &whole, NULL, 0, made, &used))) return e;
            if (over) { barrier(&m); if (frames_panel_draw(&m.w, here + panel, made + panel, c, &whole, NULL, 0)) return FRAMES_ROOM; }
            ng_emit_stamp(&m.w, base + FRAMES_CLOCK + 8); finish(&m);
        }
        run->words_all = (uint32_t)(m.w.at - words); run->marks_all = m.marked; run->words_more = run->words_all; run->marks_more = run->marks_all; run->raise = m.count;
        used = UP(used, 64); if (m.w.overflow || used + run->words_all * 4u + m.marked * 4u > FRAMES_HEAD - FRAMES_MADE) return FRAMES_ROOM;
        memcpy(made + used, words, run->words_all * 4u); run->words = here + used; used += run->words_all * 4u;
        memcpy(made + used, marks, m.marked * 4u); run->marks = here + used; used += m.marked * 4u;
    }
    if (peek) for (uint32_t c = count; c < FRAMES_PROGRAMS; ++c) out->run[c] = out->run[c % count];
    out->size = used; return FRAMES_OK;
}
int frames_crt(int look, uint32_t width, uint32_t height, uint64_t base, uint64_t far, const uint64_t *picture, uint32_t count, int ten, const struct frames_tight *tight, unsigned char *made, struct frames *out) { return smaller(look, width, height, base, far, picture, count, ten, tight, 0, made, out); }
int frames_peek(uint32_t width, uint32_t height, uint64_t base, const uint64_t *picture, uint32_t count, int ten, const struct frames_tight *tight, unsigned char *made, struct frames *out) { return smaller(FRAMES_GEOM, width, height, base, 0, picture, count, ten, tight, 1, made, out); }

int frames_alone(uint32_t width, uint32_t height, uint64_t base, const uint64_t *picture, uint32_t count, int ten, unsigned char *made, struct frames *out) {
    struct ng_image whole; const uint64_t here = base + FRAMES_MADE; size_t used = FRAMES_PANEL; memset(out, 0, sizeof(*out)); memset(made, 0, FRAMES_HEAD - FRAMES_MADE);
    if (width < 1280 || width > 3840 || height < 720 || height > 2160 || !count || count > FRAMES_SETS || ng_image_tiled(&whole, ten ? NG_FMT_RGB10A2 : NG_FMT_RGBA8, width, height)) return FRAMES_SIZE;
    if ((base & 0xffff) || (base + FRAMES_HEAD) >> 32 != base >> 32) return FRAMES_PLACE;
    for (uint32_t i = 0; i < count; ++i) if (!picture[i] || (picture[i] & 0xffff)) return FRAMES_PLACE;
    if (frames_panel_lay(base, here, made, height, ten)) return FRAMES_SHADER;
    out->panel = here + PANEL_NUMBERS + 16;
    for (uint32_t c = 0; c < count; ++c) {
        static uint32_t words[MOST_WORDS], marks[MOST_MARKS]; struct making m = { { words, words + MOST_WORDS, 0 }, words, marks, 0, 0, base, 0, words }; struct frames_run *const run = &out->run[c];
        whole.address = picture[c]; barrier(&m); ng_emit_stamp(&m.w, base + FRAMES_CLOCK); ng_emit_stamp(&m.w, base + FRAMES_CLOCK + 8); finish(&m); run->words_first = (uint32_t)(m.w.at - words); run->marks_first = m.marked;
        ng_emit_stamp(&m.w, base + FRAMES_CLOCK); if (frames_panel_draw(&m.w, here, made, c, &whole, NULL, 0)) return FRAMES_ROOM;
        ng_emit_stamp(&m.w, base + FRAMES_CLOCK + 8); finish(&m); run->words_more = run->words_all = (uint32_t)(m.w.at - words); run->marks_more = run->marks_all = m.marked; run->raise = m.count;
        used = UP(used, 64); if (m.w.overflow || used + run->words_all * 4u + m.marked * 4u > FRAMES_RING - FRAMES_MADE) return FRAMES_ROOM;
        memcpy(made + used, words, run->words_all * 4u); run->words = here + used; used += run->words_all * 4u;
        memcpy(made + used, marks, m.marked * 4u); run->marks = here + used; used += m.marked * 4u;
    }
    out->size = used; return FRAMES_OK;
}

/* ---- a PS4 game: its chip's commands are of an older kind (AMD GFX7). What they are and in which order they work on that console is known from VCFG
 * (vcfg-labs, MIT), how a picture lies in memory from OpenGNM (MIT) and AMD's public documents. The shaders are the same source, compiled for that chip */
uint64_t frames_old_at(const struct frames_old *as, uint32_t x, uint32_t y) {
    if (!as->tiled) return ((uint64_t)y * as->pitch + x) * 4;
    /* pieces of 8 x 8 pixels, spread over 8 or 16 channels (`pipe`) and 16 or 8 banks; a group of 128 x 64 or 128 x 128 pixels has each of them twice, once */
    const uint32_t tx = x / 8, ty = y / 8;
#define BIT(v, n) ((v) >> (n) & 1u)
    if (as->neo) {
        const uint32_t pipe = (BIT(tx, 1) ^ BIT(ty, 0)) | (BIT(tx, 0) ^ BIT(ty, 1)) << 1 | (BIT(tx, 2) ^ BIT(ty, 3)) << 2 | (BIT(tx, 3) ^ BIT(ty, 2)) << 3, bx = tx / 16, by = ty / 2;
        const uint32_t bank = (BIT(bx, 0) ^ BIT(by, 2)) | (BIT(bx, 1) ^ BIT(by, 1) ^ BIT(by, 2)) << 1 | (BIT(bx, 2) ^ BIT(by, 0)) << 2; const uint64_t group = (uint64_t)(y / 128) * (as->pitch / 128) + x / 128;
        return (group * 2 + ty % 2) << 15 | bank << 12 | pipe << 8;
    }
    const uint32_t pipe = (BIT(tx, 0) ^ BIT(ty, 0) ^ BIT(tx, 1)) | (BIT(tx, 1) ^ BIT(ty, 1)) << 1 | (BIT(tx, 2) ^ BIT(ty, 2)) << 2, bx = tx / 8;
    const uint32_t bank = (BIT(bx, 0) ^ BIT(ty, 3)) | (BIT(bx, 1) ^ BIT(ty, 2) ^ BIT(ty, 3)) << 1 | (BIT(bx, 2) ^ BIT(ty, 1)) << 2 | (BIT(bx, 3) ^ BIT(ty, 0)) << 3; const uint64_t group = (uint64_t)(y / 64) * (as->pitch / 128) + x / 128;
    return group << 15 | bank << 11 | pipe << 8;
}
#define PACKET(op, body, compute) (0xc0000000u | (uint32_t)((body) - 1) << 16 | (uint32_t)(op) << 8 | (uint32_t)(compute) << 1)
static void put_words(struct making *m, const uint32_t *w, size_t n) { if ((size_t)(m->w.end - m->w.at) < n) { m->w.overflow = 1; return; } memcpy(m->w.at, w, n * 4); m->w.at += n; }
#define PUT(m, ...) do { const uint32_t put_[] = { __VA_ARGS__ }; put_words(m, put_, sizeof(put_) / 4); } while (0)
static void old_note(struct making *m, uint64_t at, uint32_t kind) { PUT(m, PACKET(0x47, 5, 0), 0x528, (uint32_t)at, kind << 29 | (uint32_t)(at >> 32 & 0xffff), 0, 0); }     /* at the end of all work before it: kind 2 the counter, 3 the clock */
static void old_wait(struct making *m, uint64_t at) {                  /* everything before it is finished, and what comes behind sees it */
    ++m->count; uint32_t *w = m->w.at; old_note(m, at, 2); if (!m->w.overflow) mark(m, w + 4);
    w = m->w.at; PUT(m, PACKET(0x3c, 6, 0), 0x13, (uint32_t)at, (uint32_t)(at >> 32), 0, 0xffffffffu, 10); if (!m->w.overflow) mark(m, w + 4);
}
static void old_fresh(struct making *m) { PUT(m, PACKET(0x58, 6, 0), 0x80c40000, 1, 0, 0, 0, 10); }        /* the shaders' caches: what is written goes to memory, what was read is forgotten */
/* All of the chip may work on it. A game sets that at the beginning of its own lists, but nothing says it still is so where ours stand alone: with none of its parts allowed the chip waits for ever */
static void old_ready(struct making *m) { PUT(m, PACKET(0x76, 4, 1), 0x204, 0, 0, 0, PACKET(0x76, 4, 1), 0x215, 0x170, 0xffffffffu, 0xffffffffu, PACKET(0x76, 3, 1), 0x219, 0xffffffffu, 0xffffffffu); }
static void old_image(uint32_t t[8], uint64_t at, uint32_t width, uint32_t height, uint32_t pitch, int ten, int tiled, int neo) {
    t[0] = (uint32_t)(at >> 8); t[1] = (uint32_t)(at >> 40 & 0xff) | (ten ? 9u : 10u) << 20; t[2] = (width - 1) | (height - 1) << 14; t[3] = 4u | 5u << 3 | 6u << 6 | 7u << 9 | (tiled ? 10u : 8u) << 20 | 9u << 28; t[4] = (pitch - 1) << 13; t[5] = 0; t[6] = tiled && neo ? 1u << 24 : 0; t[7] = 0;
}
struct old_picture { uint64_t at; uint32_t width, height, pitch; int ten, tiled, neo; };
static int old_pass(struct making *m, int look, uint64_t code, const struct old_picture *from, const struct old_picture *to, unsigned char *made, size_t *used, size_t room) {
    const struct ngs_header *const s = (const void *)frames_old_look[look]; const uint32_t number[8] = { from->width, from->height, to->width, to->height }; const uint64_t here = m->base + FRAMES_MADE; const size_t table = UP(*used, 256), numbers = table + UP(s->table_bytes, 256);
    const struct ngs_binding *const n = ng_shader_binding(s, 0), *const in = ng_shader_binding(s, 1), *const out = ng_shader_binding(s, 16); uint32_t entry[12] = { 0 };
    if (numbers + 256 > room) return FRAMES_ROOM;
    if (!n || !in || !out || n->type != NGS_UNIFORM_BUFFER || in->type != NGS_SAMPLED_IMAGE || out->type != NGS_STORAGE_IMAGE || s->binding_count != 3 || s->workgroup[0] != 8 || s->workgroup[1] != 8 || s->wave_size != 64 || s->user_words != 3 || s->table_user_word != 2) return FRAMES_SHADER;
    *used = numbers + 256; memcpy(made + numbers, number, sizeof(number));
    const uint32_t buffer[4] = { (uint32_t)(here + numbers), (uint32_t)((here + numbers) >> 32) & 0xffff, sizeof(number), 0x00027fac }; memcpy(made + table + n->offset, buffer, 16);
    old_image(entry, from->at, from->width, from->height, from->pitch, from->ten, from->tiled, from->neo); entry[8] = 2u | 2u << 3 | 2u << 6; entry[9] = 0; entry[10] = 1u << 20 | 1u << 22; entry[11] = 0; memcpy(made + table + in->offset, entry, 48);     /* (its nearest edge outside, smooth between pixels) */
    old_image(entry, to->at, to->width, to->height, to->pitch, to->ten, to->tiled, to->neo); memcpy(made + table + out->offset, entry, 32);
    PUT(m, PACKET(0x76, 3, 1), 0x20c, (uint32_t)(code >> 8), (uint32_t)(code >> 40), PACKET(0x76, 3, 1), 0x212, s->rsrc1, s->rsrc2, PACKET(0x76, 4, 1), 0x207, 8, 8, 1, PACKET(0x76, 4, 1), 0x240, 0, 0, (uint32_t)(here + table),
        PACKET(0x15, 4, 1), ng_groups(to->width, 8), ng_groups(to->height, 8), 1, 1);
    return m->w.overflow ? FRAMES_ROOM : FRAMES_OK;
}
struct old_panel { uint64_t code, numbers; uint32_t scale; };     /* the small panel: numbers and dots once, a table for each picture it goes over */
static int old_panel_lay(struct old_panel *p, uint64_t base, uint32_t height, int ten, unsigned char *made, size_t *used, size_t room, uint64_t *dots) {
    const struct ngs_header *const s = (const void *)frames_old_shader[FG_SHADERS + 1]; const uint64_t here = base + FRAMES_MADE; if (ng_shader_check(frames_old_shader[FG_SHADERS + 1], (uint32_t)(frames_old_shader_end[FG_SHADERS + 1] - frames_old_shader[FG_SHADERS + 1])) || s->address32_hi != base >> 32) return FRAMES_SHADER;
    const size_t code = UP(*used, 256), numbers = UP(code + s->code_bytes + 256, 64); if (numbers + 1040 > room) return FRAMES_ROOM;
    p->scale = height < 1080 ? 2 : height / 540; const struct { uint32_t left, top, scale; float light; } number = { p->scale * 16, p->scale * 16, p->scale, ten ? .58f : .9f };
    memcpy(made + code, frames_old_shader[FG_SHADERS + 1] + s->header_bytes, s->code_bytes); memcpy(made + numbers, &number, sizeof(number)); p->code = here + code; p->numbers = here + numbers; *dots = here + numbers + 16; *used = numbers + 1040; return FRAMES_OK;
}
static int old_panel_draw(struct making *m, const struct old_panel *p, const struct old_picture *to, unsigned char *made, size_t *used, size_t room) {
    const struct ngs_header *const s = (const void *)frames_old_shader[FG_SHADERS + 1]; const struct ngs_binding *const n = ng_shader_binding(s, 0), *const out = ng_shader_binding(s, 16); const size_t table = UP(*used, 64); uint32_t entry[8];
    if (!n || !out || n->type != NGS_UNIFORM_BUFFER || out->type != NGS_STORAGE_IMAGE || s->binding_count != 2 || s->user_words != 3 || s->table_user_word != 2) return FRAMES_SHADER;
    if (table + s->table_bytes > room) return FRAMES_ROOM;
    *used = table + s->table_bytes; const uint32_t buffer[4] = { (uint32_t)p->numbers, (uint32_t)(p->numbers >> 32) & 0xffff, 1040, 0x00027fac }; memcpy(made + table + n->offset, buffer, 16);
    old_image(entry, to->at, to->width, to->height, to->pitch, to->ten, to->tiled, to->neo); memcpy(made + table + out->offset, entry, 32);
    PUT(m, PACKET(0x76, 3, 1), 0x20c, (uint32_t)(p->code >> 8), (uint32_t)(p->code >> 40), PACKET(0x76, 3, 1), 0x212, s->rsrc1, s->rsrc2, PACKET(0x76, 4, 1), 0x207, 8, 8, 1, PACKET(0x76, 4, 1), 0x240, 0, 0, (uint32_t)(m->base + FRAMES_MADE + table),
        PACKET(0x15, 4, 1), ng_groups(PANEL_X * p->scale, 8), ng_groups(PANEL_Y * p->scale, 8), 1, 1);
    return m->w.overflow ? FRAMES_ROOM : FRAMES_OK;
}
int frames_crt_old(int look, const struct frames_old *as, uint64_t base, const uint64_t *picture, uint32_t count, unsigned char *made, struct frames *out) {
    uint64_t code[2]; size_t used = 0; const uint64_t here = base + FRAMES_MADE; const size_t room = FRAMES_RING - FRAMES_MADE;
    memset(out, 0, sizeof(*out)); memset(made, 0, FRAMES_HEAD - FRAMES_MADE);
    if (look < FRAMES_GEOM || look >= FRAMES_LOOKS || as->width < 1280 || as->width > 3840 || as->height < 720 || as->height > 2160 || as->pitch < as->width || as->pitch > 4096 || as->pitch % (as->tiled ? 128 : 64) || !count || count > FRAMES_SETS) return FRAMES_SIZE;
    if ((base & 0xffff) || (base + FRAMES_HEAD) >> 32 != base >> 32) return FRAMES_PLACE;
    for (uint32_t i = 0; i < count; ++i) if (!picture[i] || (picture[i] & 0xff) || (as->tiled && picture[i] & 0x7fff) || picture[i] >> 40) return FRAMES_PLACE;
    struct old_picture small = { base + FRAMES_HEAD, look == FRAMES_LCD ? (as->width * 480 / as->height + 1) & ~1u : 1280, 480, 0, as->ten, 0, 0 }; small.pitch = UP(small.width, 64);
    out->image[0] = small.at; out->width = small.width; out->height = small.height; out->pitch = small.pitch; if (FRAMES_HEAD + (uint64_t)small.pitch * small.height * 4 > FRAMES_CRT_BYTES) return FRAMES_ROOM;
    for (int i = 0; i < 2; ++i) {
        const int k = i ? look : 0; const struct ngs_header *const s = (const void *)frames_old_look[k]; if (ng_shader_check(frames_old_look[k], (uint32_t)(frames_old_look_end[k] - frames_old_look[k])) || s->address32_hi != base >> 32) return FRAMES_SHADER;
        used = UP(used, 256); if (used + s->code_bytes + 256 > room) return FRAMES_ROOM;
        memcpy(made + used, frames_old_look[k] + s->header_bytes, s->code_bytes); code[i] = here + used; used += s->code_bytes + 256;
    }
    struct old_panel panel; if (panel_on) { const int e = old_panel_lay(&panel, base, as->height, as->ten, made, &used, room, &out->panel); if (e) return e; }
    for (uint32_t c = 0; c < count; ++c) {
        static uint32_t words[MOST_WORDS], marks[MOST_MARKS]; struct making m = { { words, words + MOST_WORDS, 0 }, words, marks, 0, 0, base, 0, NULL }; struct frames_run *const run = &out->run[c]; int e;
        const struct old_picture whole = { picture[c], as->width, as->height, as->pitch, as->ten, as->tiled, as->neo }; const uint64_t bytes = (uint64_t)as->pitch * UP(as->height, 128) * 4;
        PUT(&m, PACKET(0x46, 1, 0), 0x407); old_ready(&m); old_wait(&m, base + FRAMES_FENCE);         /* the game's own work is finished, and what it drew is in memory */
        PUT(&m, PACKET(0x58, 6, 0), 0x82003fc0, (uint32_t)(bytes >> 8), 0, (uint32_t)(picture[c] >> 8), (uint32_t)(picture[c] >> 40), 10); old_fresh(&m); old_note(&m, base + FRAMES_CLOCK, 3);
        if ((e = old_pass(&m, 0, code[0], &whole, &small, made, &used, room))) return e;
        old_note(&m, base + FRAMES_CLOCK + 8, 3); old_wait(&m, base + FRAMES_DONE); old_fresh(&m); run->words_first = (uint32_t)(m.w.at - words); run->marks_first = m.marked;
        if ((e = old_pass(&m, look, code[1], &small, &whole, made, &used, room))) return e;
        if (panel_on) { old_wait(&m, base + FRAMES_FENCE); old_fresh(&m); if ((e = old_panel_draw(&m, &panel, &whole, made, &used, room))) return e; }
        old_note(&m, base + FRAMES_CLOCK + 8, 3); old_wait(&m, base + FRAMES_DONE); old_fresh(&m); run->words_all = (uint32_t)(m.w.at - words); run->marks_all = m.marked; run->words_more = run->words_all; run->marks_more = run->marks_all; run->raise = m.count;
        used = UP(used, 64); if (m.w.overflow || used + run->words_all * 4u + m.marked * 4u > room) return FRAMES_ROOM;
        memcpy(made + used, words, run->words_all * 4u); run->words = here + used; used += run->words_all * 4u;
        memcpy(made + used, marks, m.marked * 4u); run->marks = here + used; used += m.marked * 4u;
    }
    out->size = used; return FRAMES_OK;
}
int frames_alone_old(const struct frames_old *as, uint64_t base, const uint64_t *picture, uint32_t count, unsigned char *made, struct frames *out) {
    size_t used = 0; const uint64_t here = base + FRAMES_MADE; const size_t room = FRAMES_RING - FRAMES_MADE; memset(out, 0, sizeof(*out)); memset(made, 0, FRAMES_HEAD - FRAMES_MADE);
    if (as->width < 1280 || as->width > 3840 || as->height < 720 || as->height > 2160 || as->pitch < as->width || as->pitch > 4096 || as->pitch % (as->tiled ? 128 : 64) || !count || count > FRAMES_SETS) return FRAMES_SIZE;
    if ((base & 0xffff) || (base + FRAMES_HEAD) >> 32 != base >> 32) return FRAMES_PLACE;
    for (uint32_t i = 0; i < count; ++i) if (!picture[i] || (picture[i] & 0xff) || (as->tiled && picture[i] & 0x7fff) || picture[i] >> 40) return FRAMES_PLACE;
    struct old_panel panel; int e = old_panel_lay(&panel, base, as->height, as->ten, made, &used, room, &out->panel); if (e) return e;
    for (uint32_t c = 0; c < count; ++c) {
        static uint32_t words[MOST_WORDS], marks[MOST_MARKS]; struct making m = { { words, words + MOST_WORDS, 0 }, words, marks, 0, 0, base, 0, NULL }; struct frames_run *const run = &out->run[c];
        const struct old_picture whole = { picture[c], as->width, as->height, as->pitch, as->ten, as->tiled, as->neo }; const uint64_t bytes = (uint64_t)as->pitch * UP(as->height, 128) * 4;
        PUT(&m, PACKET(0x46, 1, 0), 0x407); old_ready(&m); old_wait(&m, base + FRAMES_FENCE); PUT(&m, PACKET(0x58, 6, 0), 0x82003fc0, (uint32_t)(bytes >> 8), 0, (uint32_t)(picture[c] >> 8), (uint32_t)(picture[c] >> 40), 10); old_fresh(&m);
        old_note(&m, base + FRAMES_CLOCK, 3); old_note(&m, base + FRAMES_CLOCK + 8, 3); old_wait(&m, base + FRAMES_DONE); old_fresh(&m); run->words_first = (uint32_t)(m.w.at - words); run->marks_first = m.marked;
        if ((e = old_panel_draw(&m, &panel, &whole, made, &used, room))) return e;
        old_note(&m, base + FRAMES_CLOCK + 8, 3); old_wait(&m, base + FRAMES_DONE); old_fresh(&m); run->words_more = run->words_all = (uint32_t)(m.w.at - words); run->marks_more = run->marks_all = m.marked; run->raise = m.count;
        used = UP(used, 64); if (m.w.overflow || used + run->words_all * 4u + m.marked * 4u > room) return FRAMES_ROOM;
        memcpy(made + used, words, run->words_all * 4u); run->words = here + used; used += run->words_all * 4u;
        memcpy(made + used, marks, m.marked * 4u); run->marks = here + used; used += m.marked * 4u;
    }
    out->size = used; return FRAMES_OK;
}

/* a piece of memory as an image for that chip: the pictures as above, what we work with row by row */
static void old_entry(uint32_t t[8], const struct old_picture *p, int format) {
    static const uint32_t kinds[4] = { 0, 1u, 2u | 7u << 6, 12u | 7u << 6 }; old_image(t, p->at, p->width, p->height, p->pitch, p->ten, p->tiled, p->neo); if (format == FG_COLOUR) return;
    t[1] = (t[1] & 0xff) | kinds[format] << 20; if (format != FG_RGBA16F) t[3] = (t[3] & ~0xfffu) | 4u | 1u << 9;       /* (one number: the others are 0, 0 and 1) */
}
static int old_job(struct making *m, int shader, uint64_t code, const uint32_t *number, size_t bytes, const struct old_picture *const *in, const uint8_t *format, int inputs, const struct old_picture *to, int as, uint32_t across, uint32_t down, unsigned char *made, size_t *used, size_t room, size_t *numbers_at) {
    const struct ngs_header *const s = (const void *)frames_old_shader[shader]; const uint64_t here = m->base + FRAMES_MADE; const size_t table = UP(*used, 64), numbers = table + UP(s->table_bytes, 64); uint32_t entry[12] = { 0 }; unsigned found = 2;
    const struct ngs_binding *const n = ng_shader_binding(s, 0), *const out = ng_shader_binding(s, 16); if (numbers + UP(bytes, 64) > room) return FRAMES_ROOM;
    if (!n || !out || n->type != NGS_UNIFORM_BUFFER || out->type != NGS_STORAGE_IMAGE || s->wave_size != 64 || s->user_words != 3 || s->table_user_word != 2 || s->workgroup[2] != 1) return FRAMES_SHADER;
    *used = numbers + UP(bytes, 64); *numbers_at = numbers; memcpy(made + numbers, number, bytes);
    const uint32_t buffer[4] = { (uint32_t)(here + numbers), (uint32_t)((here + numbers) >> 32) & 0xffff, (uint32_t)bytes, 0x00027fac }; memcpy(made + table + n->offset, buffer, 16);
    for (int k = 0; k < inputs; ++k) { const struct ngs_binding *const b = ng_shader_binding(s, 1u + (unsigned)k); if (!b) continue; if (b->type != NGS_SAMPLED_IMAGE) return FRAMES_SHADER; old_entry(entry, in[k], format[k]); entry[8] = 2u | 2u << 3 | 2u << 6; entry[9] = 0; entry[10] = 1u << 20 | 1u << 22; entry[11] = 0; memcpy(made + table + b->offset, entry, 48); ++found; }
    old_entry(entry, to, as); memcpy(made + table + out->offset, entry, 32); if (found != s->binding_count) return FRAMES_SHADER;
    PUT(m, PACKET(0x76, 3, 1), 0x20c, (uint32_t)(code >> 8), (uint32_t)(code >> 40), PACKET(0x76, 3, 1), 0x212, s->rsrc1, s->rsrc2, PACKET(0x76, 4, 1), 0x207, s->workgroup[0], s->workgroup[1], 1, PACKET(0x76, 4, 1), 0x240, 0, 0, (uint32_t)(here + table),
        PACKET(0x15, 4, 1), across, down, 1, 1);
    return m->w.overflow ? FRAMES_ROOM : FRAMES_OK;
}
int frames_build_old(const struct frames_old *as, int large, uint64_t base, uint64_t far, const uint64_t *picture, uint32_t count, unsigned char *made, struct frames *out) {
    static struct fg_plan plan; static struct old_picture image[FG_IMAGES]; uint64_t code[FG_SHADERS + 1]; const uint64_t here = base + FRAMES_MADE; const size_t room = FRAMES_RING - FRAMES_MADE; size_t used = 0;
    memset(out, 0, sizeof(*out)); memset(made, 0, FRAMES_HEAD - FRAMES_MADE); memset(image, 0, sizeof(image));
    if (as->width < 1280 || as->width > 3840 || as->height < 720 || as->height > 2160 || as->pitch < as->width || as->pitch > 4096 || as->pitch % (as->tiled ? 128 : 64) || count < 2 || count > 4 || fg_plan_make(&plan, as->width, as->height)) return FRAMES_SIZE;
    const uint32_t high = large ? frames_large_height(as->width, as->height) : 0; if (large && !high) return FRAMES_SIZE;
    if ((base & 0xffff) || (far & 0xffff) || (base + FRAMES_HEAD) >> 32 != base >> 32) return FRAMES_PLACE;
    for (uint32_t i = 0; i < count; ++i) if (!picture[i] || (picture[i] & 0xff) || (as->tiled && picture[i] & 0x7fff) || picture[i] >> 40 || picture[i] == picture[(i + 1) % count]) return FRAMES_PLACE;
    const uint32_t whole = frames_old_picture(as->pitch, as->height), big = large ? frames_old_picture(FRAMES_LARGE, high) : 0; uint64_t at = far + (uint64_t)(large ? 1 : count) * whole; const uint64_t larges = at; at += (uint64_t)(large ? count * 2 : 0) * big;
    for (int i = 0; i < plan.images; ++i) {
        const struct fg_image *const p = &plan.image[i]; struct old_picture *const o = &image[i]; static const uint8_t bytes[4] = { 4, 1, 2, 8 };
        if (i < FG_WORK) { *o = (struct old_picture){ i < FG_OURS ? picture[i] : far + (uint64_t)(large ? 0 : i - FG_OURS) * whole, as->width, as->height, as->pitch, as->ten, as->tiled, as->neo }; continue; }
        *o = (struct old_picture){ at, p->width, p->height, UP(p->width, p->format == FG_R8 ? 256 : p->format == FG_R16F ? 128 : 64), 0, 0, 0 }; at += UP((uint64_t)o->pitch * o->height * bytes[p->format], 0x1000);
    }
    if (at + FRAMES_HEAD > far + frames_old_bytes(as->width, as->height, as->pitch, count, large)) return FRAMES_ROOM;
    for (int i = 0; i < FG_IMAGES; ++i) out->image[i] = image[i].at;
    out->width = large ? FRAMES_LARGE : 0; out->height = high; out->pitch = out->width; out->large = large ? larges : 0;
    for (int i = 0; i < FG_SHADERS + large; ++i) {
        const struct ngs_header *const s = (const void *)frames_old_shader[i]; if (ng_shader_check(frames_old_shader[i], (uint32_t)(frames_old_shader_end[i] - frames_old_shader[i])) || s->address32_hi != base >> 32) return FRAMES_SHADER;
        used = UP(used, 256); if (used + s->code_bytes + 256 > room) return FRAMES_ROOM;
        memcpy(made + used, frames_old_shader[i] + s->header_bytes, s->code_bytes); code[i] = here + used; used += s->code_bytes + 256;
    }
    const uint32_t alone = frames_old_alone(count); struct old_panel panel; if (panel_on) { const int e = old_panel_lay(&panel, base, large ? high : as->height, as->ten, made, &used, room, &out->panel); if (e) return e; }
    for (uint32_t r = 0; r < alone + (large || panel_on ? count : 0); ++r) {
        const int only = r >= alone; const uint32_t now = only ? r - alone : r % count, c = only ? 0 : count & 1 ? r / count : r & 1; image[FG_GAME + c].at = picture[now]; image[FG_GAME + (c ^ 1)].at = picture[(now + count - 1) % count]; image[FG_OURS + c].at = far + (uint64_t)(large ? 0 : now) * whole; size_t numbers; int e;
        static uint32_t words[MOST_WORDS], marks[MOST_MARKS]; struct making m = { { words, words + MOST_WORDS, 0 }, words, marks, 0, 0, base, 0, NULL }; struct frames_run *const run = &out->run[r]; const uint8_t colour = FG_COLOUR;
        PUT(&m, PACKET(0x46, 1, 0), 0x407); old_ready(&m); old_wait(&m, base + FRAMES_FENCE); PUT(&m, PACKET(0x58, 6, 0), 0x82003fc0, whole >> 8, 0, (uint32_t)(picture[now] >> 8), (uint32_t)(picture[now] >> 40), 10); old_fresh(&m); old_note(&m, base + FRAMES_CLOCK, 3);      /* as in frames_crt_old */
        for (int i = 0; i <= plan.passes[c]; ++i) {
            const int end = i == plan.passes[c]; const struct old_picture shown = large ? (struct old_picture){ larges + (uint64_t)(now + (end ? 0 : count)) * big, FRAMES_LARGE, high, FRAMES_LARGE, as->ten, as->tiled, as->neo } : image[(end ? FG_OURS : FG_GAME) + c];
            if (large && (!i || end)) {                        /* the game's own first, then the one in between */
                const struct old_picture *const from = &image[(end ? FG_OURS : FG_GAME) + c]; const uint32_t number[8] = { as->width, as->height, shown.width, shown.height };
                if ((e = old_job(&m, FG_SHADERS, code[FG_SHADERS], number, sizeof(number), &from, &colour, 1, &shown, FG_COLOUR, ng_groups(shown.width, 8), ng_groups(shown.height, 8), made, &used, room, &numbers))) return e;
                if (panel_on || !(end || only)) { old_wait(&m, base + FRAMES_FENCE); old_fresh(&m); }
            }
            if (panel_on && (end || (!i && (large || only)))) {      /* over what is shown; over the game's own, where that is it, only once everything is made from it */
                if (!large && end) { old_wait(&m, base + FRAMES_FENCE); old_fresh(&m); if ((e = old_panel_draw(&m, &panel, &image[FG_GAME + c], made, &used, room))) return e; old_wait(&m, base + FRAMES_FENCE); old_fresh(&m); }
                if ((e = old_panel_draw(&m, &panel, &shown, made, &used, room))) return e;
                if (!end && !only) { old_wait(&m, base + FRAMES_FENCE); old_fresh(&m); }
            }
            if (only) { old_note(&m, base + FRAMES_CLOCK + 8, 3); old_wait(&m, base + FRAMES_DONE); old_fresh(&m); run->words_first = run->words_all = (uint32_t)(m.w.at - words); run->marks_first = run->marks_all = m.marked; break; }
            if (i == plan.first[c] || end) { old_note(&m, base + FRAMES_CLOCK + 8, 3); old_wait(&m, base + FRAMES_DONE); old_fresh(&m); if (end) { run->words_all = (uint32_t)(m.w.at - words); run->marks_all = m.marked; break; } run->words_first = (uint32_t)(m.w.at - words); run->marks_first = m.marked; }
            const struct fg_pass *const p = &plan.pass[c][i]; const struct old_picture *in[FG_INPUTS]; uint8_t format[FG_INPUTS]; uint32_t number[sizeof(p->number) / 4]; memcpy(number, p->number, sizeof(number));
            if (panel_on && !large && p->shader == FG_BETWEEN) { const float at[3] = { 16.f * (float)panel.scale, (float)((16 + PANEL_X) * panel.scale), (float)((16 + PANEL_Y) * panel.scale) }; memcpy(&number[13], at, sizeof(at)); }      /* (it lies on the picture before) */
            for (int k = 0; k < p->inputs; ++k) { in[k] = &image[p->input[k]]; format[k] = plan.image[p->input[k]].format; }
            if ((e = old_job(&m, p->shader, code[p->shader], number, sizeof(number), in, format, p->inputs, &image[p->output], plan.image[p->output].format, p->across, p->down, made, &used, room, &numbers))) return e;
            if (i + 1 == plan.passes[c]) out->when[r] = here + numbers + 48;
            if (i + 1 != plan.first[c] && (i + 1 != plan.passes[c] || large)) { old_wait(&m, base + FRAMES_FENCE); old_fresh(&m); }
        }
        run->raise = m.count; used = UP(used, 64); if (m.w.overflow || used + run->words_all * 4u + m.marked * 4u > room) return FRAMES_ROOM;
        memcpy(made + used, words, run->words_all * 4u); run->words = here + used; used += run->words_all * 4u;
        memcpy(made + used, marks, m.marked * 4u); run->marks = here + used; used += m.marked * 4u;
    }
    out->size = used; return FRAMES_OK;
}

/* Some games say 10 bits a colour and store 8. With 8 the top byte is how solid the pixel is, with 10 it is two such bits and the upper six
 * of a colour. Some games leave anything at all there (MARVEL Tokon), so when that does not tell, the colours do: read the right way,
 * neighbours are alike. Four pixels in a row lie side by side in memory */
static uint32_t unlike(const uint32_t *p, size_t n, int bits) {       /* how far apart neighbours are, of 100000 */
    const uint32_t most = (1u << bits) - 1; uint64_t sum = 0, count = 0;
    for (size_t i = 0; i + 4 <= n; i += 4) for (int x = 1; x < 4; ++x) for (int k = 0; k < 3; ++k) { const uint32_t a = p[i + (size_t)x] >> (bits * k) & most, b = p[i + (size_t)x - 1] >> (bits * k) & most; sum += a > b ? a - b : b - a; ++count; }
    return (uint32_t)(sum * 100000 / (count * most));
}
int frames_bits(const uint32_t *p, size_t n) {
    uint32_t top = 0, two = 0, low = 0; if (n < 256) return 0;
    for (size_t i = 1; i < n; ++i) { top += p[i] >> 24 != p[0] >> 24; two += p[i] >> 30 != p[0] >> 30; low += (p[i] ^ p[i - 1]) & 0xffffff ? 1 : 0; }
    if (low < n / 16) return 0;                     /* (one flat colour) */
    if (!top) return p[0] >> 24 == 0xff ? 8 : p[0] >> 24 == 0xc0 ? 10 : 0;
    if (!two) return 10;
    const uint32_t eight = unlike(p, n, 8), ten = unlike(p, n, 10); return eight * 8 > ten * 13 ? 10 : ten * 8 > eight * 13 ? 8 : 0;
}
