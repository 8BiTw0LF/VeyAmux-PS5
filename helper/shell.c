/* See shell.h. The first function runs inside the shell: it is copied there as it is, so it may use nothing outside itself. */
#include <signal.h>
#include <stddef.h>
#include <string.h>
#include <sys/mman.h>
#include <ps5/kernel.h>
#include "shell.h"

extern const unsigned char __start_vey_shell[], __stop_vey_shell[];
#define PLACEHOLDER 0x5a4c4c4548535f5aull           /* replaced by the address of the notes */
typedef uint64_t (*call_fn)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);

__attribute__((section("vey_shell"), noinline, used)) static uint64_t shell_info(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    uint64_t p; __asm__ volatile("movabsq %1, %0" : "=r"(p) : "i"(PLACEHOLDER)); struct shell_notes *const s = (struct shell_notes *)p;
    const uint64_t said = ((call_fn)s->original)(a, b, c, d, e, f); const volatile char *const title = (const volatile char *)a; volatile uint32_t *const w = (volatile uint32_t *)((s->fourth ? d : c) + SHELL_FROM);
    ++s->calls;
    if ((int32_t)said < 0 || !a || (uint64_t)w == SHELL_FROM || !s->title[0]) return said;
    for (uint32_t i = 0; i < 9; ++i) if (title[i] != s->title[i]) return said;
    uint32_t at = 0, found = 0;
    for (uint32_t i = 0; i < s->words; ++i) s->seen[i] = w[i];
    for (uint32_t i = 0; i + 3 <= s->words; ++i) {
        if (w[i] != s->has[0] || w[i + 1] != s->has[1] || w[i + 2] != s->has[2]) continue;
        if (i == s->expected) { at = i + 1; found = 1; break; }
        if (s->has[0] | s->has[1] | s->has[2]) { at = i + 1; ++found; }         /* (three zeros could be anything) */
    }
    if (found == 1) { const uint32_t was = w[at + 1]; s->before = was; w[at + 1] = s->after = shell_wanted(was); s->at = at; }
    ++s->asked;
    return said;
}

/* the call, by what is around it */
struct pattern { const char *text; uint32_t call, fourth, expected, words; };
static const struct pattern patterns[] = {
    { "49 8b 57 10 48 8b bd ? ? ? ? 4c 8d 73 10 48 8d 75 ? 4c 89 f1 e8 ? ? ? ? 41 89 c7", 22, 1, 0x214, 40 },         /* 14.40 to 14.42 (illusionyy/ps-patch-system #55, kildahldev; one match on a retail 14.42) */
    { "49 8b 55 10 48 8b bd ? ? ? ? 48 8b 8d ? ? ? ? 48 8d 75 ? e8 ? ? ? ? 41 89 c6", 22, 1, 0x214, 30 },         /* from 12.00 on */
    { "49 8b 55 10 48 8b bd ? ? ? ? 48 8d 75 ? 4c 89 e1 e8 ? ? ? ? 41 89 c6", 18, 1, 0x1f4, 30 },                 /* 11 */
    { "48 8b 85 ? ? ? ? 48 8d 75 ? 4c 89 ef 4c 89 ? 48 8b 50 10 e8 ? ? ? ? 41 89", 21, 1, 0x26c, 48 },            /* 9.00 to 10.60 */
    { "e8 ? ? ? ? 48 8b 85 ? ? ? ? 4c 89 ? ? 89 ? 48 8b 70 10 e8", 22, 0, 0x26c, 48 },                            /* 3.00 to 8.60 */
    { "49 8b 76 10 4c 89 ef 4c 89 e2 e8 ? ? ? ? 85 c0 0f 89", 10, 0, 0x26c, 48 },                                  /* 7 */
};
enum { PATTERNS = sizeof(patterns) / sizeof(patterns[0]), LONGEST = 40, PIECE = 0x10000 };
static int hex(char c) { return c <= '9' ? c - '0' : c - 'a' + 10; }
static int bytes_of(const char *t, int16_t *out) { int n = 0; while (*t) { if (*t == ' ') ++t; else if (*t == '?') { out[n++] = -1; ++t; } else { out[n++] = (int16_t)(hex(t[0]) << 4 | hex(t[1])); t += 2; } } return n; }

static struct { pid_t pid; uint64_t call, stub, notes, original; const struct pattern *as; unsigned char was[5], now[5]; uint64_t base; size_t size; int in; } o;
int shell_is_open(void) { return o.in; }
#ifdef __linux__
int shell_forget(void); int shell_forget(void) { memset(&o, 0, sizeof(o)); return 0; }        /* (for the test: a helper that knows nothing) */
#endif

static void aim(unsigned char *call, uint64_t at, uint64_t to) { const int32_t far = (int32_t)((int64_t)to - (int64_t)(at + 5)); call[0] = 0xe8; memcpy(call + 1, &far, 4); }
static uint64_t aimed(const unsigned char *call, uint64_t at) { int32_t far; memcpy(&far, call + 1, 4); return at + 5 + (uint64_t)(int64_t)far; }
/* Only read, while the shell runs on. SHELL_IN: exactly one place was found */
static int find(const struct shell_place *p, int *detail) {
    static unsigned char b[LONGEST + PIECE]; static int16_t want[PATTERNS][LONGEST]; int length[PATTERNS], found[PATTERNS] = { 0 }; uint64_t where[PATTERNS] = { 0 };
    for (int k = 0; k < PATTERNS; ++k) length[k] = bytes_of(patterns[k].text, want[k]);
    size_t kept = 0; const uint64_t end = p->code.at;
    for (uint64_t at = p->base; at < end;) {
        const size_t n = end - at < PIECE ? (size_t)(end - at) : PIECE;
        if (hook_get(p->pid, at, b + kept, n) != 0) { *detail = (int)((at - p->base) >> 16); return SHELL_READ; }
        const size_t all = kept + n;
        for (int k = 0; k < PATTERNS; ++k) for (size_t i = 0; i + (size_t)length[k] <= all; ++i) {
            if (b[i] != want[k][0] || i + (size_t)length[k] <= kept) continue;     /* (the second: already seen with the piece before) */
            int j = 1; while (j < length[k] && (want[k][j] < 0 || b[i + (size_t)j] == want[k][j])) ++j;
            if (j == length[k]) { ++found[k]; where[k] = at - kept + i + patterns[k].call; }
        }
        const size_t keep = all < LONGEST ? all : LONGEST; memmove(b, b + all - keep, keep); kept = keep; at += n;
    }
    *detail = 0;
    for (int k = 0; k < PATTERNS; ++k) { *detail = *detail << 4 | (found[k] > 15 ? 15 : found[k]); if (found[k] > 1) break; if (found[k]) { o.call = where[k]; o.as = &patterns[k]; return SHELL_IN; } }
    return SHELL_CALL;
}
/* its code may be read and written for now; what it was before, -1: no. Never from 14.00 on: what cannot be read there may be locked by the hypervisor (careful.h) */
static int allow(pid_t pid, uint64_t base, size_t size) { if ((kernel_get_fw_version() >> 16) >= 0x1400) return -1; const int was = kernel_get_vmem_protection(pid, (intptr_t)base, 16); return was < 0 || kernel_mprotect(pid, (intptr_t)base, size, PROT_READ | PROT_WRITE | PROT_EXEC) != 0 ? -1 : was; }
/* does the call lead to a piece of ours from before (VeyAmux was started anew meanwhile)? Then: where it led first */
static uint64_t ours(const struct shell_place *p, uint64_t to) {
    unsigned char b[0x100]; struct shell_notes n; if (to < p->code.at || to + sizeof(b) > p->code.at + p->code.size || hook_get(p->pid, to, b, sizeof(b)) != 0) return 0;
    for (size_t i = 0; i + 8 <= sizeof(b); ++i) { uint64_t v; memcpy(&v, b + i, 8); if (v >= p->data.at && v < p->data.at + p->data.size && hook_get(p->pid, v, &n, 16) == 0 && n.magic == SHELL_MAGIC) return n.original; }
    return 0;
}
static int go_in(const struct shell_place *p, const char *title, const uint32_t has[3], int *detail) {
    const size_t size = (size_t)(__stop_vey_shell - __start_vey_shell); unsigned char code[0x200], b[5]; struct shell_notes n; int e, marks = 0;
    if (o.pid != p->pid || !o.call) { memset(&o, 0, sizeof(o)); e = find(p, detail); if (e != SHELL_IN) return e; o.pid = p->pid; }
    if (hook_get(p->pid, o.call, b, 5) != 0 || b[0] != 0xe8) { *detail = b[0]; return SHELL_READ; }
    uint64_t to = aimed(b, o.call); const uint64_t before = ours(p, to); if (before) to = before;
    if (to < p->base || to >= p->code.at) { *detail = (int)(to - p->base); return SHELL_OTHER; }
    *detail = (int)size; if (size > sizeof(code)) return SHELL_ROOM;
    if (!o.stub) {
        struct hook_room code_room[HOOK_ROOMS] = { p->code }, data_room[HOOK_ROOMS] = { p->data };
        const uint64_t stub = hook_space(p->pid, code_room, PROT_EXEC, size, 1, detail), notes = stub ? hook_space(p->pid, data_room, PROT_WRITE, sizeof(n), 0, detail) : 0; if (!notes) return SHELL_ROOM;
        o.stub = stub; o.notes = notes;
    }
    memcpy(code, __start_vey_shell, size); for (size_t i = 0; i + 8 <= size; ++i) { uint64_t v; memcpy(&v, code + i, 8); if (v == PLACEHOLDER) { memcpy(code + i, &o.notes, 8); ++marks; } }
    if (marks != 1) return SHELL_ROOM;
    memset(&n, 0, sizeof(n)); n.magic = SHELL_MAGIC; n.original = to; memcpy(n.title, title, 9); memcpy(n.has, has, sizeof(n.has)); n.fourth = o.as->fourth; n.expected = (o.as->expected - SHELL_FROM) / 4; n.words = o.as->words;
    aim(o.was, o.call, to); aim(o.now, o.call, o.stub + ((uint64_t)(uintptr_t)shell_info - (uint64_t)(uintptr_t)__start_vey_shell)); o.original = to;
    const int64_t far = (int64_t)o.stub - (int64_t)o.call; if (far > 0x7ffff000 || far < -0x7ffff000) return SHELL_ROOM;
    if (hook_hold(p->pid) != HOOK_IN) { *detail = 0; return SHELL_HOLD; }
    e = SHELL_WRITE; unsigned char still[5]; *detail = 1;
    o.base = p->base; o.size = (size_t)(p->code.at + p->code.size - p->base);
    if (hook_get(p->pid, o.call, still, 5) == 0 && memcmp(still, b, 5) == 0 && ++*detail && hook_put(p->pid, o.notes, &n, sizeof(n)) == 0 && ++*detail && hook_put(p->pid, o.stub, code, size) == 0 && ++*detail) {
        if (hook_put(p->pid, o.call, o.now, 5) == 0) { e = SHELL_IN; o.in = 1; } else hook_put(p->pid, o.call, o.was, 5);
    }
    hook_free(p->pid);
    return e;
}
/* The shell's code can be run; whether it can be read and written from here depends on the firmware. If not, its pages are allowed it for as long
 * as this takes (the tools named in shell.h do so for good), before firmware 14 */
int shell_open(const struct shell_place *p, const char *title, const uint32_t has[3], int *detail) {
    *detail = 0; if (o.in && !shell_close()) return SHELL_HOLD;
    if (strlen(title) != 9 || p->code.at <= p->base || !p->code.size || !p->data.size) return SHELL_ROOM;
    int e = go_in(p, title, has, detail); if (e != SHELL_READ && e != SHELL_WRITE) return e;
    const size_t size = (size_t)(p->code.at + p->code.size - p->base); const int may = allow(p->pid, p->base, size); if (may < 0) return e;
    e = go_in(p, title, has, detail); kernel_mprotect(p->pid, (intptr_t)p->base, size, may);
    if (e == SHELL_IN) *detail = 100;
    return e;
}
int shell_look(struct shell_notes *out) { return o.in && hook_get(o.pid, o.notes, out, sizeof(*out)) == 0 && out->magic == SHELL_MAGIC; }
int shell_close(void) {
    if (!o.in) return 1;
    if (!hook_alive(o.pid)) { o.in = 0; return 1; }
    if (hook_hold(o.pid) != HOOK_IN) return 0;
    int ok = 0, may = -1;
    for (int turn = 0; turn < 2 && !ok; ++turn) {
        unsigned char b[5]; if (turn && (may = allow(o.pid, o.base, o.size)) < 0) break;
        ok = hook_get(o.pid, o.call, b, 5) == 0 && (memcmp(b, o.now, 5) != 0 || hook_put(o.pid, o.call, o.was, 5) == 0);      /* (if it is another tool's by now, it is left) */
    }
    if (may >= 0) kernel_mprotect(o.pid, (intptr_t)o.base, o.size, may);
    hook_free(o.pid); if (ok) o.in = 0;
    return ok;
}
