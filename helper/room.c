/* See room.h. */
#include <string.h>
#include "room.h"

#define PAGE 0x4000ull
#define MARGIN 64u                                  /* kept free behind the program's own last byte */
enum { LOAD = 1, LOCKED_LATER = 0x6474e552 };       /* the second: read-only once the program is linked */
enum { RUN = 1, WRITE = 2 };
struct part { uint32_t type, flags; uint64_t file, at, physical, in_file, size, align; };

static uint64_t page_end(uint64_t at) { return (at + PAGE - 1) & ~(PAGE - 1); }

static int parts_of(const unsigned char *head, size_t size, struct part *parts, int *n, uint64_t *lowest) {
    static const unsigned char elf[4] = { 0x7f, 'E', 'L', 'F' }, wrapped[2][4] = { { 0x4f, 0x15, 0x3d, 0x1d }, { 0x54, 0x14, 0xf5, 0xee } };
    uint64_t table; uint16_t count = 0, each; size_t at = 0;
    if (size < 64) return -1;
    if (memcmp(head, wrapped[0], 4) == 0 || memcmp(head, wrapped[1], 4) == 0) { memcpy(&count, head + 24, 2); at = 32u + 32u * (size_t)count; }
    if (at + 64 > size || memcmp(head + at, elf, 4) != 0) return -2;
    memcpy(&table, head + at + 32, 8); memcpy(&each, head + at + 54, 2); memcpy(&count, head + at + 56, 2);
    if (each != sizeof(*parts) || !count || count > 64 || table > size || at + table + (size_t)count * sizeof(*parts) > size) return -3;
    memcpy(parts, head + at + table, (size_t)count * sizeof(*parts)); *n = count;
    uint64_t first = ~0ull; for (int k = 0; k < count; ++k) if (parts[k].type == LOAD && parts[k].size && parts[k].flags && parts[k].at < first) first = parts[k].at;
    if (first == ~0ull) first = 0;
    first &= ~(PAGE - 1); for (int k = 0; k < count; ++k) if (parts[k].at >= first) parts[k].at -= first;       /* (from here on: from where the program begins) */
    if (lowest) *lowest = first;
    return 0;
}
/* what is left of the last page behind a part, if nothing else is there */
static int locked_later(const struct part *parts, int count, const struct part *p) { for (int k = 0; k < count; ++k) if (parts[k].type == LOCKED_LATER && parts[k].size && p->at >= parts[k].at && p->at < parts[k].at + parts[k].size) return 1; return 0; }
static struct room behind(const struct part *parts, int count, int i) {
    const struct part *const p = &parts[i]; const uint64_t end = p->at + p->size, first = ((end + MARGIN - 1) & ~(uint64_t)(MARGIN - 1)) + MARGIN, last = page_end(end);
    for (int k = 0; k < count; ++k) if (parts[k].type == LOAD && k != i && parts[k].flags && parts[k].size && parts[k].at < last && parts[k].at + parts[k].size > end) return (struct room){ 0, 0 };   /* (a part without flags stays in the file) */
    return first < last ? (struct room){ first, last - first } : (struct room){ 0, 0 };
}
uint64_t room_lowest(const unsigned char *head, size_t size) { struct part parts[64]; int count = 0; uint64_t first = 0; return parts_of(head, size, parts, &count, &first) == 0 ? first : 0; }
int room_others(const unsigned char *head, size_t size, struct room *out, int most) {
    struct part parts[64]; int count = 0, n = 0; if (parts_of(head, size, parts, &count, NULL) != 0) return 0;
    for (int only = 0; only < 2; ++only) for (int i = 0; i < count && n < most; ++i) {
        const struct part *const p = &parts[i]; if (p->type != LOAD || !p->size || p->at + p->size < p->at || !p->flags || (p->flags & RUN) || (p->flags & WRITE ? 0 : 1) != only || locked_later(parts, count, p)) continue;     /* (that one is made read-only while the program starts, whatever was allowed before: ours could not be run there any more) */
        const struct room r = behind(parts, count, i); if (r.size) out[n++] = r;
    }
    return n;
}
int room_find(const unsigned char *head, size_t size, struct room *code, struct room *data) {
    struct part parts[64]; int count = 0; memset(code, 0, sizeof(*code)); memset(data, 0, sizeof(*data));
    const int e = parts_of(head, size, parts, &count, NULL); if (e != 0) return e;
    for (int i = 0; i < count; ++i) {
        const struct part *const p = &parts[i];
        if (p->type != LOAD || !p->size || p->at + p->size < p->at || !(p->flags & (RUN | WRITE)) || (p->flags & (RUN | WRITE)) == (RUN | WRITE)) continue;
        const int taken = locked_later(parts, count, p);
        const struct room r = behind(parts, count, i); struct room *const to = p->flags & RUN ? code : data;
        if (!taken && r.size > to->size) *to = r;
    }
    return code->size && data->size ? 0 : -4;
}
