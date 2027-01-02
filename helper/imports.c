/* See imports.h. The tables' layout is that of ps5-payload-dev/sdk, crt/kernel.h (John Tornblom, GPL-3.0). */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ps5/kernel.h>
#include "imports.h"
#include "careful.h"

const char *const import_names[FLIP_KINDS] = { "sceAgcDcbSetFlip", "sceVideoOutSubmitFlip", "sceVideoOutSubmitEopFlip", "sceGnmSubmitAndFlipCommandBuffers",
    "sceGnmSubmitAndFlipCommandBuffersForWorkload", "sceVideoOutRegisterBuffers", "sceVideoOutRegisterBuffers2", "scePadReadState", "sceVideoOutSetFlipRate", "sceVideoOutGetFlipStatus",
    "sceAgcDriverSubmitDcb", "sceAgcDriverSubmitMultiDcbs", "sceAgcDriverSubmitCommandBuffer", "sceAgcDriverSubmitMultiCommandBuffers",
    "sceKernelGetDirectMemorySize", "sceKernelAvailableDirectMemorySize", "sceKernelAllocateDirectMemory", "sceKernelAllocateMainDirectMemory",
    "sceVideoOutIsFlipPending", "sceVideoOutConfigureOutput", "sceVideoOutWaitVblank", "sceVideoOutAddFlipEvent", "sceVideoOutAddVblankEvent", "sceVideoOutGetVblankStatus",
    "sceKernelMapDirectMemory", "sceKernelMapDirectMemory2", "sceKernelMapNamedDirectMemory", "sceKernelMemoryPoolExpand", "sceKernelMemoryPoolReserve", "sceKernelMemoryPoolCommit", "sceKernelMemoryPoolBatch",
    "sceKernelBatchMap", "sceKernelBatchMap2", "sceKernelReleaseDirectMemory", "sceKernelMapFlexibleMemory", "sceKernelMapNamedFlexibleMemory", "sceGnmSubmitCommandBuffers", "sceGnmMapComputeQueue", "sceGnmDingDong", "_init_env", "atexit" };
static const char *const codes[FLIP_KINDS] = { "YUeqkyT7mEQ", "U46NwOiJpys", "j8xl+92A0q4", "xbxNatawohc", "Ga6r7H6Y0RI", "w3BY+tAEiQY", "rKBUtgRrtbk", "YndgXqQVV7c", "CBiu4mCE1DA", "SbU3dwp80lQ", "UglJIZjGssM", "6UzEidRZwkg", "b4fpgH5ZXxQ", "Fj7r9EHzF38", "pO96TwzOm5E", "C0f7TJcbfac", "rTXw65xmLIA", "B+vc2AO2Zrc", "zgXifHT9ErY", "w0hLuNarQxY", "j6RaAUlaLv0", "HXzjK9yI30k", "Xru92wHJRmg", "1FZBKy8HeNU",
    "L-Q3LEjIbgA", "BQQniolj9tQ", "NcaWUxfMNIQ", "qCSfqDILlns", "pU-QydtGcGY", "Vzl66WmfLvk", "YN878uKRBbE", "2SKEx6bSq-4", "kBJzF8x4SyE", "MBuItvba6z8", "IWIBBdTHit4", "mL8NDH86iQI", "zwY0YV91TTI", "29oKvKXzEZo", "bX5IbRvECXk", "bzQExy189ZI", "8G2LB+A3rzg" };

struct tables { uint64_t next, prev, sysvec; uint32_t refs; uint64_t size, symbols, symbols_size, names, names_size, calls, calls_size, others, others_size; };
struct module { uint64_t next, path, unused[2]; uint32_t refs; uint64_t handle, base, size, text_size, data, data_size; };
#define TABLES_AT 0x148                             /* where a module names its tables */
#define LIST_AT 0x3e8                               /* where a process names its modules */
struct symbol { uint32_t name; uint8_t info, other; uint16_t section; uint64_t value, size; };
struct relocation { uint64_t at, info; int64_t add; };
#define JUMP_SLOT 7u
#define GLOB_DAT 6u
#define ADDRESS 1u

#ifndef IMPORTS_LOWEST
#define IMPORTS_LOWEST 0xffff800000000000ull        /* the kernel's half: anything below is not a table of its */
#endif
static int get(uint64_t at, void *to, size_t size) { return at >= IMPORTS_LOWEST && at + size > at && kernel_copyout((intptr_t)at, to, size) == 0 ? 0 : -1; }
static void *whole(uint64_t at, uint64_t size, uint64_t most) {
    if (!size || size > most) return NULL;
    char *all = malloc(size + 1); if (!all) return NULL;
    if (get(at, all, size) != 0) { free(all); return NULL; }
    all[size] = 0; return all;
}

/* the slots of the wanted symbols in one table; where[k]: the symbol's numbers (a program may name a function twice, once for each library it could come from, and use only one of them), all 0: not wanted or found already */
enum { TWICE = 4 };
static uint64_t lowest;                             /* where the game's program wants to lie (imports.h) */
void imports_lowest(uint64_t at) { lowest = at; }
static void placed(struct module *m, int n) { if (!n && !m->base) m->base = lowest; }        /* such a program lies where it wants to, and the console notes no place for it at all: 0 (seen in Watch Dogs and Another World) */
static void look(uint64_t at, uint64_t size, uint32_t where[FLIP_KINDS][TWICE], uint64_t slots[FLIP_KINDS]) {
    enum { ROOM = 2048 }; struct relocation *some = malloc(ROOM * sizeof(*some)); if (!some) return;
    size = size / sizeof(*some) * sizeof(*some); if (size > (96u << 20)) size = 0;
    for (uint64_t done = 0; done < size;) {
        const uint64_t part = size - done < ROOM * sizeof(*some) ? size - done : ROOM * sizeof(*some); int left = 0;
        if (get(at + done, some, part) != 0) break;
        for (uint64_t i = 0; i < part / sizeof(*some); ++i) {
            const uint32_t type = (uint32_t)some[i].info, symbol = (uint32_t)(some[i].info >> 32);
            if (!symbol || (type != JUMP_SLOT && type != GLOB_DAT && type != ADDRESS)) continue;
            for (int k = 0; k < FLIP_KINDS; ++k) for (int q = 0; q < TWICE; ++q) if (where[k][q] == symbol) { slots[k] = some[i].at; memset(where[k], 0, sizeof(where[k])); }
        }
        for (int k = 0; k < FLIP_KINDS; ++k) left |= where[k][0] != 0;
        if (!left) break;
        done += part;
    }
    free(some);
}

static int consoles(const char *path) { return strstr(path, "/common/lib/") || strstr(path, "/common_ex/lib/") || strstr(path, "/priv/lib/") || strstr(path, "/priv_ex/lib/"); }
static int owned(const char *path) { const size_t n = strlen(path); return n > 4 && strcmp(path + n - 4, ".prx") == 0 && !consoles(path) && strncmp(path, "/system", 7) != 0; }     /* (.sprx is the console's, and many games share it) */
static void short_name(const char *path, char module[64]) { const char *last = strrchr(path, '/'); snprintf(module, 64, "%s", last ? last + 1 : path); }
/* the next of the console's modules, 0: no more */
static int console_next(uint64_t *at, struct module *m, char path[256]) {
    for (int n = 0; n < 512; ++n) { if (get(*at, at, sizeof(*at)) != 0 || !*at || get(*at, m, sizeof(*m)) != 0) return 0; memset(path, 0, 256); if (get(m->path, path, 255) == 0 && consoles(path) && m->base + m->size > m->base) return 1; }
    return 0;
}
/* where this module has it (as `at`, when it has it more than once), 0: it does not */
static uint64_t has(uint64_t of, const struct module *m, const char *code, uint64_t at) {
    uint64_t tables, found = 0; struct tables t; if (get(of + TABLES_AT, &tables, sizeof(tables)) != 0 || get(tables, &t, sizeof(t)) != 0) return 0;
    struct symbol *symbols = whole(t.symbols, t.symbols_size, 64u << 20); char *names = symbols ? whole(t.names, t.names_size, 64u << 20) : NULL;
    if (names) for (uint32_t i = 1; i < t.symbols_size / sizeof(*symbols) && !(found && (!at || found == at)); ++i) if (symbols[i].value && symbols[i].name < t.names_size && t.names_size - symbols[i].name >= 11 && !strncmp(names + symbols[i].name, code, 11)) found = m->base + symbols[i].value;
    free(names); free(symbols); return found;
}
static const char *code_of(const char *name) { for (int k = 0; k < FLIP_KINDS; ++k) if (!strcmp(name, import_names[k])) return codes[k]; return NULL; }
static uint64_t list_of(pid_t pid) { const intptr_t process = kernel_get_proc(pid); uint64_t at = 0; return process && get((uint64_t)process + LIST_AT, &at, sizeof(at)) == 0 ? at : 0; }
int imports_console(pid_t pid, uint64_t value, const char *name, char module[64]) {
    uint64_t at = list_of(pid); struct module m; char path[256]; const char *const code = code_of(name); module[0] = 0;
    for (int n = 0; at && n < 512 && console_next(&at, &m, path); ++n) if (value >= m.base && value < m.base + m.size) { short_name(path, module); return code && has(at, &m, code, value) == value ? 2 : 1; }
    return 0;
}
uint64_t imports_function(pid_t pid, const char *name, char module[64]) {
    uint64_t at = list_of(pid), found = 0; struct module m; char path[256]; const char *const code = code_of(name); module[0] = 0;
    for (int n = 0; at && code && n < 512 && !found && console_next(&at, &m, path); ++n) if ((found = has(at, &m, code, 0)) != 0) short_name(path, module);
    return found;
}
void imports_consoles(pid_t pid, const char *const *words, char *to, size_t size) {
    uint64_t at = list_of(pid); struct module m; char path[256], name[64]; size_t used = 0; to[0] = 0;
    for (int n = 0; at && n < 512 && console_next(&at, &m, path); ++n) { short_name(path, name); for (int w = 0; words[w]; ++w) if (strstr(name, words[w])) { if (used < size) used += (size_t)snprintf(to + used, size - used, " %s", name); break; } }
}
int imports_own(pid_t pid, struct own *out, int most) {
    const intptr_t process = kernel_get_proc(pid); uint64_t at = 0; int found = 0;
    if (!process || get((uint64_t)process + LIST_AT, &at, sizeof(at)) != 0) return 0;
    for (int n = 0; n < 512 && found < most; ++n) {
        struct module m; char path[256] = { 0 };
        if (get(at, &at, sizeof(at)) != 0 || !at || get(at, &m, sizeof(m)) != 0) break;
        placed(&m, n); if (!n) strcpy(path, "eboot.bin"); else if (get(m.path, path, sizeof(path) - 1) != 0 || !owned(path)) continue;
        const char *from = path, *k; for (const char *p = path; (k = strstr(p, "app0/")) != NULL; p = k + 5) from = k + 5;
        if (from == path && (k = strrchr(path, '/')) != NULL) from = k + 1;
        if (strstr(from, "..") || strlen(from) >= sizeof(out->path)) continue;
        memset(&out[found], 0, sizeof(*out)); memcpy(out[found].path, from, strlen(from)); out[found++].base = m.base;
    }
    return found;
}

int imports_search(pid_t pid, uint64_t target[FLIP_KINDS][IMPORTS_TWINS], struct import *out, int most, unsigned *read, unsigned *dark) {
    enum { PIECE = 0x10000, PAGE = 0x4000, MOST = 64 << 20 }; const intptr_t process = kernel_get_proc(pid); uint64_t at = 0; int found = 0; *read = *dark = 0;
    if (!process || get((uint64_t)process + LIST_AT, &at, sizeof(at)) != 0) return -1;
    uint64_t *const some = malloc(PIECE); if (!some) return -1;
    for (int n = 0; n < 512 && found < most; ++n) {
        struct module m; char path[256] = { 0 };
        if (get(at, &at, sizeof(at)) != 0 || !at || get(at, &m, sizeof(m)) != 0) break;
        if (get(m.path, path, sizeof(path) - 1) != 0) path[0] = 0;
        placed(&m, n); if ((!n && m.handle) || (n && !owned(path)) || m.base + m.size < m.base) continue;
        const int known = m.data_size && m.data >= m.base && m.data < m.base + m.size && m.data_size <= m.base + m.size - m.data;      /* (else all of it; what is code is never read: careful.h) */
        uint64_t from = known ? m.data : m.base, size = known ? m.data_size : m.size; from = (from + 7) & ~7ull; size = size > MOST ? MOST : size & ~7ull;
        for (uint64_t done = 0; done < size && found < most;) {
            uint64_t part = PIECE - (from + done) % PIECE; if (part > size - done) part = size - done;
            int ok = careful_read(pid, from + done, some, part) == 0;
            if (!ok && part > PAGE) { part = PAGE - (from + done) % PAGE; ok = careful_read(pid, from + done, some, part) == 0; }        /* (a page of it may not be there: the others are) */
            *(ok ? read : dark) += (unsigned)(part >> 10);
            for (uint64_t i = 0; ok && i < part / 8 && found < most; ++i) for (int k = 0; some[i] && k < FLIP_KINDS; ++k) if (some[i] == target[k][0] || some[i] == target[k][1]) {
                struct import *const o = &out[found++]; memset(o, 0, sizeof(*o)); o->kind = k; o->base = m.base; o->size = m.size; o->slot = from + done + i * 8; o->raw = o->slot - m.base; o->target = some[i]; o->linked = 1;
                const char *last = strrchr(path, '/'); last = last ? last + 1 : path; const size_t length = strlen(last) < sizeof(o->module) ? strlen(last) : sizeof(o->module) - 1; memcpy(o->module, last, length); break;
            }
            done += part;
        }
    }
    free(some); return found;
}

int imports_find(pid_t pid, struct import *out, int most, int *modules, int which) {
    const intptr_t process = kernel_get_proc(pid); uint64_t at = 0; int found = 0; *modules = 0;
    if (!process || get((uint64_t)process + LIST_AT, &at, sizeof(at)) != 0) return -1;
    for (int n = 0; n < 512; ++n) {
        if (which == IMPORTS_PROGRAM && n) break;
        struct module m; struct tables t; uint64_t tables = 0; char path[256] = { 0 };
        if (get(at, &at, sizeof(at)) != 0) return n ? found : -1;
        if (!at) break;
        if (get(at, &m, sizeof(m)) != 0) return n ? found : -1;
        placed(&m, n); if (which == IMPORTS_PROGRAM && m.handle) return -1;
        if (get(m.path, path, sizeof(path) - 1) != 0) path[0] = 0;
        if (which == IMPORTS_OWN && n && !owned(path)) continue;
        if (get(at + TABLES_AT, &tables, sizeof(tables)) != 0 || get(tables, &t, sizeof(t)) != 0) continue;
        ++*modules;
        struct symbol *symbols = whole(t.symbols, t.symbols_size, 64u << 20); char *names = symbols ? whole(t.names, t.names_size, 64u << 20) : NULL;
        uint32_t where[FLIP_KINDS][TWICE] = { { 0 } }; uint64_t slots[FLIP_KINDS] = { 0 }; int wanted[FLIP_KINDS] = { 0 }, any = 0;
        if (names) for (uint32_t i = 1; i < t.symbols_size / sizeof(*symbols); ++i) {
            if (symbols[i].value || symbols[i].name >= t.names_size || t.names_size - symbols[i].name < 11) continue;   /* (with a value: its own, not an import) */
            const char *name = names + symbols[i].name;
            for (int k = 0; k < FLIP_KINDS; ++k) if (wanted[k] < TWICE && strncmp(name, codes[k], 11) == 0 && (name[11] == 0 || name[11] == '#')) { where[k][wanted[k]++] = i; any = 1; }
        }
        free(names); free(symbols); if (!any) continue;
        look(t.calls, t.calls_size, where, slots);
        any = 0; for (int k = 0; k < FLIP_KINDS; ++k) any |= where[k][0] != 0;
        if (any) look(t.others, t.others_size, where, slots);          /* (a big game's second table is long: only when needed) */
        for (int k = 0; k < FLIP_KINDS && found < most; ++k) if (wanted[k]) {
            struct import *const o = &out[found++]; memset(o, 0, sizeof(*o)); o->kind = k; o->base = m.base;
            const char *last = strrchr(path, '/'); last = last ? last + 1 : path; const size_t length = strlen(last) < sizeof(o->module) ? strlen(last) : sizeof(o->module) - 1; memcpy(o->module, last, length);
            o->system = consoles(path);
            const uint64_t from = n ? 0 : lowest; o->raw = slots[k]; o->size = m.size;
            if (slots[k] > from && slots[k] - from < m.size) {
                o->slot = m.base + (slots[k] - from);
                if (careful_read(pid, o->slot, &o->target, sizeof(o->target)) != 0) o->target = 0;
                o->linked = o->target && (o->target < m.base || o->target >= m.base + m.size);
            }
        }
    }
    return found;
}
