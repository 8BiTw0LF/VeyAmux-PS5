/* See hook.h. The first half runs inside the game, on its own threads: it is copied there as it is, so it may use nothing outside
 * itself (no text, no tables, no compiler-made calls; tests/run.sh checks). The second half puts it there. */
#include <signal.h>
#include <stddef.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <ps5/kernel.h>
#include "hook.h"
#include "pt/pt.h"

#define THERE __attribute__((section("vey_hook"), noinline, used))
#define PART static inline __attribute__((always_inline))
extern const unsigned char __start_vey_hook[], __stop_vey_hook[];
#define PLACEHOLDER 0x5a48594556484f5aull           /* replaced by the page's address */
PART struct hook *page_of(void) { uint64_t p; __asm__ volatile("movabsq %1, %0" : "=r"(p) : "i"(PLACEHOLDER)); return (struct hook *)p; }

typedef uint64_t (*flip_fn)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
typedef int32_t (*register_fn)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
struct commands { uint32_t *bottom, *top, *up, *down; };
#define WORDS 192u

PART void line_out(uint64_t at) { __asm__ volatile("clflush (%0)\n\tmfence" : : "r"(at) : "memory"); }

/* waits until everything the game drew is in memory: the fence is written when it is, and the GPU holds until then (FGNG, ng_emit_barrier) */
PART uint32_t barrier(volatile uint32_t *w, uint32_t n, uint64_t fence, uint32_t value) {
    w[n++] = 0xc0064900u; w[n++] = 0x0000c52du; w[n++] = 0x20000000u; w[n++] = (uint32_t)fence; w[n++] = (uint32_t)(fence >> 32); w[n++] = value; w[n++] = 0; w[n++] = 0;
    w[n++] = 0xc0079300u; w[n++] = 0x06000115u; w[n++] = (uint32_t)fence; w[n++] = (uint32_t)(fence >> 32); w[n++] = value; w[n++] = 0; w[n++] = 0xffffffffu; w[n++] = 0xffffffffu; w[n++] = 0x40u;
    return n;
}
/* fills memory with one colour, through the GPU's second cache; last: what follows waits for all of them (Mesa, radv_cs_emit_cp_dma) */
PART uint32_t fill(volatile uint32_t *w, uint32_t n, uint64_t at, uint32_t bytes, uint32_t colour, int last) {
    w[n++] = 0xc0055000u; w[n++] = 2u << 29 | 3u << 20 | (last ? 1u << 31 : 0); w[n++] = colour; w[n++] = 0; w[n++] = (uint32_t)at; w[n++] = (uint32_t)(at >> 32); w[n++] = bytes;
    return n;
}
/* the cache goes out to memory, where the screen reads it, and the marker says that we are done (FGNG, ng_emit_done) */
PART uint32_t finish(volatile uint32_t *w, uint32_t n, uint64_t marker, uint32_t value) {
    w[n++] = 0xc0064900u; w[n++] = 0x0030c528u; w[n++] = 0x20000000u; w[n++] = (uint32_t)marker; w[n++] = (uint32_t)(marker >> 32); w[n++] = value; w[n++] = 0; w[n++] = 0;
    return n;
}

THERE static uint64_t hook_flip(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    struct hook *const s = page_of(); const uint32_t index = (uint32_t)c; struct commands *const to = (struct commands *)a;
    ++s->flips; s->index = index; s->mode = (uint32_t)d; s->handle = (uint32_t)b;
    if (s->memory) { line_out(s->memory + 128); s->done = *(volatile uint32_t *)(s->memory + 128); }
    if (s->show && s->memory && to && index < HOOK_BUFFERS) {
        const struct hook_buffer *const g = &s->buffers[index]; const uint32_t kind = (uint32_t)(g->format >> 56);
        /* the screen's layout is tiles of 64 KiB, 128 x 128 pixels of 4 bytes, row after row: whole tiles can be filled in one go,
         * whatever the order of the pixels in them */
        if (!g->data || (g->data & 0xffff) || g->handle != (uint32_t)b || (kind != 0x80 && kind != 0x81) || g->tiling == 1 || g->width < 1280 || g->width > 3840 || g->height < 720 || g->height > 2176) ++s->unfit;
        else {
            const uint32_t columns = (g->width + 127) / 128, rows = (g->height + 127) / 128, wide = columns / 2, high = rows / 2, left = (columns - wide) / 2, top = (rows - high) / 2;
            const uint32_t head = kind == 0x80 ? 0xfff55c8bu : 0xe58499c2u, body = kind == 0x80 ? 0xff201818u : 0xc6418060u, number = s->drawn + 1;
            volatile uint32_t words[WORDS]; uint32_t n = barrier(words, 0, s->memory, number);
            for (uint32_t y = 0; y < high; ++y) n = fill(words, n, g->data + ((uint64_t)(top + y) * columns + left) * 0x10000u, wide * 0x10000u, y ? body : head, y + 1 == high);
            n = finish(words, n, s->memory + 128, number);
            if (to->bottom > to->up || to->up > to->down) ++s->no_room;
            else {
                uint32_t *const room = ((uint32_t *(*)(void *, uint32_t))s->fn_nop)(to, n); const int64_t took = room ? to->up - room : -1;
                if (took != (int64_t)n && took != (int64_t)n + 1) ++s->no_room;     /* (what was taken stays an empty command) */
                else {
                    for (uint32_t i = 0; i < n; ++i) ((volatile uint32_t *)room)[i] = words[i];
                    if (took == (int64_t)n + 1) ((volatile uint32_t *)room)[n] = 0xffff1000u;
                    s->drawn = number;
                }
            }
        }
    }
    return ((flip_fn)s->fn_flip)(a, b, c, d, e, f);
}

THERE static uint64_t hook_register(uint64_t handle, uint64_t set, uint64_t start, uint64_t buffers, uint64_t count, uint64_t attribute, uint64_t a7, uint64_t a8) {
    struct hook *const s = page_of();
    const int32_t said = ((register_fn)s->fn_register)(handle, set, start, buffers, count, attribute, a7, a8);
    s->register_said = (uint32_t)said;
    if (said >= 0 && buffers && attribute) {
        const volatile uint64_t *const all = (const volatile uint64_t *)buffers, *const about = (const volatile uint64_t *)attribute;
        for (uint32_t i = 0; i < 8; ++i) s->attribute[i] = about[i];
        for (uint32_t i = 0; i < (uint32_t)count && (uint32_t)start + i < HOOK_BUFFERS && (uint32_t)start < HOOK_BUFFERS; ++i) {
            volatile struct hook_buffer *const g = &s->buffers[(uint32_t)start + i];
            g->data = 0; g->meta = all[i * 4 + 1]; g->format = about[4]; g->handle = (uint32_t)handle; g->width = (uint32_t)(about[1] >> 32); g->height = (uint32_t)about[2];
            g->tiling = (uint32_t)(about[0] >> 32); g->dcc = (uint32_t)about[6]; g->set = (uint32_t)set; g->data = all[i * 4];
        }
    }
    if (++s->registers == 1) {                      /* 64 KiB for the GPU's two marks, while the game still has room */
        int64_t physical = 0; void *at = 0; const int64_t end = ((int64_t (*)(void))s->fn_size)();
        int32_t e = ((int32_t (*)(int64_t, int64_t, uint64_t, uint64_t, int32_t, int64_t *))s->fn_alloc)(0, end, 0x10000, 0x10000, 12, &physical);
        if (e == 0) e = ((int32_t (*)(void **, uint64_t, int32_t, int32_t, int64_t, uint64_t))s->fn_map)(&at, 0x10000, 0x33, 0, physical, 0x10000);
        s->memory_said = e;
        if (e == 0 && at) { for (uint32_t i = 0; i < 32; ++i) ((volatile uint64_t *)at)[i] = 0; for (uint32_t i = 0; i < 256; i += 64) line_out((uint64_t)at + i); s->memory = (uint64_t)at; }
    }
    return (uint64_t)(int64_t)said;
}

/* ---- this side */
static intptr_t function(pid_t pid, const char *const *libraries, const char *name) {
    for (; *libraries; ++libraries) { uint32_t h = 0; if (kernel_dynlib_handle(pid, *libraries, &h) != 0) continue; const intptr_t a = kernel_dynlib_dlsym(pid, h, name); if (a) return a; }
    return 0;
}
static int put_pointer(pid_t game, uint64_t at, uint64_t was, uint64_t to) {    /* 0: it holds `to` now */
    const intptr_t page = (intptr_t)(at & ~(uint64_t)0x3fff); uint64_t now = 0;
    if (pt_copyout(game, (intptr_t)at, &now, 8) != 0 || now != was) return -1;
    const int old = kernel_get_vmem_protection(game, (intptr_t)at, 8);
    if (kernel_mprotect(game, page, 0x4000, PROT_READ | PROT_WRITE) != 0) return -2;
    int e = pt_copyin(game, &to, (intptr_t)at, 8); now = 0;
    if (e != 0 || pt_copyout(game, (intptr_t)at, &now, 8) != 0 || now != to) { kernel_proc_copyin(game, &to, (intptr_t)at, 8); now = 0; e = pt_copyout(game, (intptr_t)at, &now, 8) == 0 && now == to ? 0 : -3; }
    kernel_mprotect(game, page, 0x4000, old > 0 ? old : PROT_READ);
    return e;
}
int hook_enter(pid_t game, const struct hook_place *place, uint64_t *page, int *detail) {
    static const char *const kernel[] = { "libkernel.sprx", "libkernel_sys.sprx", "libkernel_web.sprx", NULL }, *const agc[] = { "libSceAgc.sprx", "libSceAgc.native.sprx", NULL }, *const video[] = { "libSceVideoOut.sprx", "libSceVideoOut.native.sprx", NULL };
    unsigned char code[0x4000]; const size_t size = (size_t)(__stop_vey_hook - __start_vey_hook); int at = 1; *detail = 0;
    if (size > sizeof(code)) return 1;
    if (pt_attach(game) != 0) return 2;             /* from here on the game stands still */
    do {
        struct hook s; memset(&s, 0, sizeof(s)); s.magic = HOOK_MAGIC; s.memory_said = -1;
        at = 3; if (pt_copyout(game, (intptr_t)place->flip, &s.fn_flip, 8) != 0 || pt_copyout(game, (intptr_t)place->set, &s.fn_register, 8) != 0 || !s.fn_flip || !s.fn_register) break;
        s.fn_nop = (uint64_t)function(game, agc, "sceAgcCbNop"); s.fn_size = (uint64_t)function(game, kernel, "sceKernelGetDirectMemorySize");
        s.fn_alloc = (uint64_t)function(game, kernel, "sceKernelAllocateDirectMemory"); s.fn_map = (uint64_t)function(game, kernel, "sceKernelMapDirectMemory");
        at = 4; *detail = (s.fn_nop ? 0 : 1) + (s.fn_size ? 0 : 2) + (s.fn_alloc ? 0 : 4) + (s.fn_map ? 0 : 8);
        /* the pointers must be the console's own functions: filled in already, and nobody else's hook */
        if ((uint64_t)function(game, agc, "sceAgcDcbSetFlip") != s.fn_flip) *detail |= 16;
        if ((uint64_t)function(game, video, "sceVideoOutRegisterBuffers2") != s.fn_register) *detail |= 32;
        if (*detail) break;
        at = 5; const intptr_t data = pt_mmap(game, 0, 0x8000, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0); if (data <= 0) { *detail = (int)data; break; }
        int marks = 0; memcpy(code, __start_vey_hook, size);
        for (size_t i = 0; i + 8 <= size; ++i) { uint64_t v; memcpy(&v, code + i, 8); if (v == PLACEHOLDER) { v = (uint64_t)data; memcpy(code + i, &v, 8); ++marks; } }
        at = 6; *detail = marks; if (marks != 2) break;
        at = 7; *detail = 0; if (pt_copyin(game, &s, data, sizeof(s)) != 0 || pt_copyin(game, code, data + 0x4000, size) != 0) break;
        at = 8; if (kernel_mprotect(game, data + 0x4000, 0x4000, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) break;
        const uint64_t base = (uint64_t)data + 0x4000 - (uint64_t)(uintptr_t)__start_vey_hook, flip = base + (uint64_t)(uintptr_t)hook_flip, set = base + (uint64_t)(uintptr_t)hook_register;
        at = 9; if ((*detail = put_pointer(game, place->set, s.fn_register, set)) != 0) break;
        at = 10; if ((*detail = put_pointer(game, place->flip, s.fn_flip, flip)) != 0) { put_pointer(game, place->set, set, s.fn_register); break; }
        *page = (uint64_t)data; at = 0;
    } while (0);
    if (pt_detach(game, 0) != 0 && !at) at = 11;
    kill(game, SIGCONT);
    return at;
}
int hook_look(pid_t game, uint64_t page, struct hook *out) { return kernel_proc_copyout(game, (intptr_t)page, out, sizeof(*out)) == 0 && out->magic == HOOK_MAGIC; }
int hook_show(pid_t game, uint64_t page, int on) {
    uint64_t magic = 0; uint32_t v = on != 0, back = 2; const intptr_t at = (intptr_t)(page + offsetof(struct hook, show));
    if (kernel_proc_copyout(game, (intptr_t)page, &magic, 8) != 0 || magic != HOOK_MAGIC) return -1;
    return kernel_proc_copyin(game, &v, at, 4) == 0 && kernel_proc_copyout(game, at, &back, 4) == 0 && back == v ? 0 : -1;
}
