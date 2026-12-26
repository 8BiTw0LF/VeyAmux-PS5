/* See room.h. */
#include <string.h>
#include "room.h"

#define PAGE 0x4000ull
#define MARGIN 64u                                  /* kept free behind the program's own last byte */
enum { LOAD = 1, LOCKED_LATER = 0x6474e552 };       /* the second: read-only once the program is linked */
enum { RUN = 1, WRITE = 2 };
struct part { uint32_t type, flags; uint64_t file, at, physical, in_file, size, align; };

static uint64_t page_end(uint64_t at) { return (at + PAGE - 1) & ~(PAGE - 1); }

int room_find(const unsigned char *head, size_t size, struct room *code, struct room *data) {
    static const unsigned char elf[4] = { 0x7f, 'E', 'L', 'F' }, wrapped[2][4] = { { 0x4f, 0x15, 0x3d, 0x1d }, { 0x54, 0x14, 0xf5, 0xee } };
    struct part parts[64]; uint64_t table; uint16_t count = 0, each; size_t at = 0;
    memset(code, 0, sizeof(*code)); memset(data, 0, sizeof(*data));
    if (size < 64) return -1;
    if (memcmp(head, wrapped[0], 4) == 0 || memcmp(head, wrapped[1], 4) == 0) { memcpy(&count, head + 24, 2); at = 32u + 32u * (size_t)count; }
    if (at + 64 > size || memcmp(head + at, elf, 4) != 0) return -2;
    memcpy(&table, head + at + 32, 8); memcpy(&each, head + at + 54, 2); memcpy(&count, head + at + 56, 2);
    if (each != sizeof(*parts) || !count || count > 64 || table > size || at + table + (size_t)count * sizeof(*parts) > size) return -3;
    memcpy(parts, head + at + table, (size_t)count * sizeof(*parts));
    for (int i = 0; i < count; ++i) {
        const struct part *const p = &parts[i];
        if (p->type != LOAD || !p->size || p->at + p->size < p->at || !(p->flags & (RUN | WRITE)) || (p->flags & (RUN | WRITE)) == (RUN | WRITE)) continue;
        const uint64_t end = p->at + p->size, first = ((end + MARGIN - 1) & ~(uint64_t)(MARGIN - 1)) + MARGIN, last = page_end(end); int taken = 0;
        for (int k = 0; k < count && !taken; ++k) {
            const struct part *const o = &parts[k]; if (!o->size) continue;
            if (o->type == LOCKED_LATER && p->at >= o->at && p->at < o->at + o->size) taken = 1;
            if (o->type == LOAD && k != i && o->flags && o->at < last && o->at + o->size > end) taken = 1;   /* (a part without flags stays in the file) */
        }
        struct room *const to = p->flags & RUN ? code : data;
        if (!taken && first < last && last - first > to->size) { to->at = first; to->size = last - first; }
    }
    return code->size && data->size ? 0 : -4;
}
