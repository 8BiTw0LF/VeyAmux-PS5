/* See lossless.h. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "lossless.h"
#include "fgng/gpu/ng_gpu.h"
#include "fgng/gpu/ng_graph.h"

#define UP(v, a) (((v) + (a) - 1) & ~(uint64_t)((a) - 1))
enum { FIXED = 0x10000, PROGRAM_WORDS = 0x7000, PROGRAM_MARKS = 2048, MOST = 0x4000000 };
enum { NO_FOLDER = 1, NO_PACK, NOT_READ, NO_ROOM, TWO_STATES, TOO_BIG };
static unsigned char *file; static size_t file_bytes; static struct ng_graph graph; static struct lossless as; static int state = NO_PACK;
#define PROGRAM_BYTES UP(PROGRAM_WORDS * 4u + PROGRAM_MARKS * 4u, 0x1000)

const char *lossless_why(int e) {
    static char other[64];
    switch (e) { case 0: return "ready"; case NO_FOLDER: return "the folder is not there"; case NO_PACK: return "no pack (.ngp) in the folder"; case NOT_READ: return "the pack could not be read"; case NO_ROOM: return "no memory to read it"; case TWO_STATES: return "a pack of a kind that is not known"; case TOO_BIG: return "a pack larger than there is room for"; case -100: return "a pack for another size of picture"; default: snprintf(other, sizeof(other), "the pack is damaged or of another version (%d)", e); return other; }
}
int lossless_open_memory(void *from, size_t bytes, struct lossless *out) {
    const struct ngp_header *const h = from; free(file); file = from; file_bytes = bytes; memset(&as, 0, sizeof(as));
    if ((state = ng_graph_check(file, bytes)) != 0) return state;
    if (h->states > 2) return state = TWO_STATES;
    if ((state = ng_graph_open(&graph, file, bytes, h->frame_w, h->frame_h, 2, LOSSLESS_PROGRAMS, 0x10000)) != 0) return state;
    uint32_t most[NGP_LIST_KINDS] = { 0, 0 }; for (uint32_t i = 0; i < h->list_count; ++i) { const uint32_t n = ng_graph_list_words(&graph, i, 0); uint32_t *const of = &most[graph.lists[i].kind]; if (n > *of) *of = n; }
    if (most[NGP_REAL] + 2 * most[NGP_ADDED_LIST] + 256 > PROGRAM_WORDS) return state = TOO_BIG;
    const uint64_t reach = UP(FIXED + UP(graph.fixed_bytes, 0x1000) + FRAMES_PANEL + LOSSLESS_PROGRAMS * PROGRAM_BYTES, 0x10000); if (reach > 0x4000000 || graph.images_bytes > 0x60000000ull) return state = TOO_BIG;
    as.width = h->frame_w; as.height = h->frame_h; as.reach = reach < FRAMES_CRT_BYTES ? FRAMES_CRT_BYTES : (uint32_t)reach; as.images = UP(graph.images_bytes, 0x10000) + 4ull * LOSSLESS_ROOM; if (out) *out = as;
    return state = 0;
}
int lossless_open(const char *folder, struct lossless *out, char *name, size_t size) {
    DIR *const all = opendir(folder); if (!all) return state = NO_FOLDER;
    int said = NO_PACK; const struct dirent *e; if (size) name[0] = 0;
    while (said && (e = readdir(all)) != NULL) {
        const size_t n = strlen(e->d_name); if (n < 5 || e->d_name[0] == '.' || strcasecmp(e->d_name + n - 4, ".ngp") != 0) continue;
        char path[512]; snprintf(path, sizeof(path), "%s/%s", folder, e->d_name); if (size) snprintf(name, size, "%s", e->d_name);
        FILE *const f = fopen(path, "rb"); if (!f) { said = NOT_READ; continue; }
        fseek(f, 0, SEEK_END); const long bytes = ftell(f); rewind(f); void *to = NULL;
        if (bytes <= 0 || bytes > MOST || posix_memalign(&to, 64, (size_t)bytes) != 0) { said = bytes > 0 && bytes <= MOST ? NO_ROOM : NOT_READ; fclose(f); continue; }
        const size_t got = fread(to, 1, (size_t)bytes, f); fclose(f); if (got != (size_t)bytes) { free(to); said = NOT_READ; continue; }
        said = lossless_open_memory(to, got, out);
    }
    closedir(all); return state = said;
}
/* its shaders are made for one 4 GiB; the word that says so is changed, as in frames.c. Only if every one of them has exactly one such word */
static int reach_to(uint32_t hi) {
    if (hi == graph.address32_hi) return 1;
    if (!hi || hi > 64) return 0;
    for (int change = 0; change < 2; ++change) for (uint32_t i = 0; i < graph.pack->shader_count; ++i) {
        struct ngs_header *const s = (void *)(file + graph.shaders[i].at); int places = 0;
        for (uint32_t k = 0; k + 4 <= s->code_bytes && k < 256; k += 4) { uint32_t w; memcpy(&w, (unsigned char *)s + s->header_bytes + k, 4); if ((w & 0xff80ffffu) != 0xbe800380u + graph.address32_hi) continue; ++places; if (change) { w = (w & ~0xffu) | (0x80u + hi); memcpy((unsigned char *)s + s->header_bytes + k, &w, 4); break; } }
        if (places != 1) return 0;
        if (change) s->address32_hi = hi;
    }
    graph.address32_hi = hi; return 1;
}
struct making { struct ng_words w; uint32_t *first, *marks; uint32_t marked, count; uint64_t base; };
static void mark(struct making *m, const uint32_t *word) { if (m->marked < PROGRAM_MARKS && !m->w.overflow) m->marks[m->marked++] = (uint32_t)(word - m->first) | m->count << 16; else m->w.overflow = 1; }
static void barrier(struct making *m) { uint32_t *const at = m->w.at; ++m->count; ng_emit_barrier(&m->w, m->base + FRAMES_FENCE, 0); if (!m->w.overflow) { mark(m, at + 5); mark(m, at + 12); } }
static void finish(struct making *m) { uint32_t *at = m->w.at; ++m->count; ng_emit_done(&m->w, m->base + FRAMES_DONE, 0); if (!m->w.overflow) mark(m, at + 5); at = m->w.at; ng_emit_wait(&m->w, m->base + FRAMES_DONE, 0); if (!m->w.overflow) mark(m, at + 4); }

int lossless_build(uint64_t base, uint64_t far, const uint64_t *picture, uint32_t count, uint32_t each, int ten, unsigned char *made, struct frames *out, uint64_t *lists) {
    memset(out, 0, sizeof(*out)); if (state) return FRAMES_SHADER;
    if (count < 2 || count > 4 || each < 1 || each > 2) return FRAMES_SIZE;
    if ((base & 0xffff) || (far & 0xffff) || base >> 32 != (base + as.reach - 1) >> 32) return FRAMES_PLACE;
    for (uint32_t i = 0; i < count; ++i) if (!picture[i] || (picture[i] & 0xffff) || picture[i] == picture[(i + 1) % count]) return FRAMES_PLACE;
    if (!reach_to((uint32_t)(base >> 32))) return FRAMES_SHADER;
    const uint32_t whole = frames_picture(as.width, as.height), states = graph.pack->states; const uint64_t fixed = base + FIXED, images = far + (uint64_t)count * each * whole; unsigned char *const cpu = made + FIXED - FRAMES_MADE;
    memset(made, 0, as.reach - FRAMES_MADE); if (ng_graph_place(&graph, cpu, fixed, images) != 0) return FRAMES_PLACE;
    *lists = images + UP(graph.images_bytes, 0x10000); out->image[FG_OURS] = far; out->image[FG_GAME] = picture[0]; out->size = FIXED - FRAMES_MADE + (size_t)UP(graph.fixed_bytes, 0x1000);
    struct ng_image one; if (ng_image_tiled(&one, ten ? NG_FMT_RGB10A2 : NG_FMT_RGBA8, as.width, as.height) || one.bytes > whole) return FRAMES_SIZE;
    const size_t panel = FIXED - FRAMES_MADE + (size_t)UP(graph.fixed_bytes, 0x1000); const uint64_t over = base + FRAMES_MADE + panel; if (frames_panel_wanted()) { if (frames_panel_lay(base, over, made + panel, as.height, ten)) return FRAMES_SHADER; out->panel = over + 0x410; }
    const uint32_t programs = count & 1 ? count * 2 : count; static uint32_t words[PROGRAM_WORDS], marks[PROGRAM_MARKS];
    for (uint32_t r = 0; r < programs; ++r) {       /* (hook.c takes them in turn: r, and with three pictures r + 3 every second time) */
        const uint32_t now = r % count, half = count & 1 ? r / count : r & 1; struct ng_image newer = one, older = one, ours[2] = { one, one }; const float phase[2] = { .5f, 2.f / 3.f };
        newer.address = picture[now]; older.address = picture[(now + count - 1) % count]; ours[0].address = far + (uint64_t)now * whole; ours[1].address = ours[0].address + (uint64_t)(each - 1) * count * whole;
        graph.frames = 1; graph.state = (half + 1) % states; graph.place = (r + LOSSLESS_PROGRAMS - 1) % LOSSLESS_PROGRAMS;
        const struct ng_graph_io io = { &newer, &older, &ours[0], ours, phase, each }; const uint32_t all = ng_graph_frame(&graph, cpu, fixed, &io); if (!all || graph.place != r) return FRAMES_SHADER;
        out->when[r] = fixed + graph.ring_at + (uint64_t)r * graph.ring_step + graph.pack->phase_at; if (graph.pack->phase_at == NGP_NONE) return FRAMES_SHADER;
        struct making m = { { words, words + PROGRAM_WORDS, 0 }, words, marks, 0, 0, base }; struct frames_run *const run = &out->run[r];
        barrier(&m); ng_emit_stamp(&m.w, base + FRAMES_CLOCK);       /* (all of it counts, not only what makes the picture) */
        for (uint32_t i = 0; i < all; ++i) {
            const uint32_t added = i < graph.frame_real ? 0 : (i - graph.frame_real) / graph.frame_added + 1;
            if (i == graph.frame_real) { finish(&m); run->words_first = (uint32_t)(m.w.at - words); run->marks_first = m.marked; }
            uint32_t *const at = m.w.at; const uint32_t before = graph.barrier_no; if (ng_graph_emit(&graph, fixed, i, &m.w, 0) != 0) return FRAMES_ROOM;
            if (graph.barrier_no != before) { ++m.count; const uint64_t fence = base + FRAMES_FENCE; at[3] = at[10] = (uint32_t)fence; at[4] = at[11] = (uint32_t)(fence >> 32); mark(&m, at + 5); mark(&m, at + 12); }     /* (its barriers count as ours do) */
            if (i + 1 == graph.frame_real) barrier(&m);
            if (!added || (i + 1 - graph.frame_real) % graph.frame_added) continue;
            if (out->panel) { barrier(&m); if (frames_panel_draw(&m.w, over, made + panel, r * 3 + (added > 1 ? 1 : 0), &ours[added - 1], NULL, 0) || (added == 1 && frames_panel_draw(&m.w, over, made + panel, r * 3 + 2, &newer, NULL, 0))) return FRAMES_ROOM; }
            ng_emit_stamp(&m.w, base + FRAMES_CLOCK + 8); finish(&m); run->words_more = (uint32_t)(m.w.at - words); run->marks_more = m.marked; if (added == 1) { run->words_all = run->words_more; run->marks_all = run->marks_more; }
        }
        run->raise = m.count; if (m.w.overflow || !run->words_all) return FRAMES_ROOM;
        const size_t used = FIXED - FRAMES_MADE + (size_t)UP(graph.fixed_bytes, 0x1000) + FRAMES_PANEL + r * PROGRAM_BYTES; memcpy(made + used, words, run->words_more * 4u); memcpy(made + used + PROGRAM_WORDS * 4u, marks, m.marked * 4u);
        run->words = base + FRAMES_MADE + used; run->marks = run->words + PROGRAM_WORDS * 4u; out->size = used + PROGRAM_BYTES;
    }
    return out->size <= as.reach - FRAMES_MADE ? FRAMES_OK : FRAMES_ROOM;
}
