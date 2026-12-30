/* helper/room.c: where room is left over, from the heads of made-up programs, a real one, and broken ones. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../helper/room.h"
struct part { uint32_t type, flags; uint64_t file, at, physical, in_file, size, align; };
static unsigned char b[0x2000]; static int bad;
static void check(int ok, const char *what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
static size_t make(int wrapped, const struct part *p, uint16_t n) {
    memset(b, 0, sizeof(b)); size_t at = 0; if (wrapped) { memcpy(b, wrapped == 1 ? "\x4f\x15\x3d\x1d" : "\x54\x14\xf5\xee", 4); b[24] = 12; at = 32 + 12 * 32; }
    const uint64_t table = 64; const uint16_t each = 56; memcpy(b + at, "\x7f" "ELF", 4); memcpy(b + at + 32, &table, 8); memcpy(b + at + 54, &each, 2); memcpy(b + at + 56, &n, 2); memcpy(b + at + 64, p, n * sizeof(*p)); return at + 64 + n * sizeof(*p);
}
int main(int argc, char **argv) {
    struct room c, d; const size_t all = sizeof(b);
    /* like GTA VI, as FGNG describes it: code up to 8f69300, data up to e7c5xxx */
    const struct part g[] = { { 1, 1, 0, 0, 0, 0x8f692f1, 0x8f692f1, 0x4000 }, { 1, 4, 0, 0x8f6c000, 0, 0x1000000, 0x1000000, 0x4000 }, { 1, 6, 0, 0xa3e8000, 0, 0x6000, 0x6000, 0x4000 }, { 0x6474e552, 4, 0, 0xa3e8000, 0, 0x6000, 0x8000, 1 }, { 1, 6, 0, 0xa3f0000, 0, 0x1000, 0x43d5a10, 0x4000 }, { 1, 0, 0, 0xe7c5a18, 0, 0x9000, 0x9000, 0x4000 }, { 0x61000001, 4, 0, 0xa3f0000, 0, 0x60, 0x60, 8 } };
    for (int w = 0; w < 3; ++w) { make(w, g, 7); const int e = room_find(b, all, &c, &d); check(e == 0 && c.at == 0x8f69340 && c.at + c.size == 0x8f6c000 && d.at == 0xe7c5a80 && d.at + d.size == 0xe7c8000, w ? "a big game in Sony's wrapping" : "a big game: behind its code, and behind its data"); }
    { struct room o[8]; make(1, g, 7); const int k = room_others(b, all, o, 8); int fine = k == 1; for (int i = 0; i < k; ++i) { fine &= !(o[i].at >= 0xa3e8000 && o[i].at < 0xa3f0000) && o[i].size && o[i].size < 0x4000 && !((o[i].at + o[i].size) & 0x3fff) && o[i].at != 0x8f69340; } check(fine && room_others(b, all, o, 1) == 1, "behind every other part too, never the code"); for (int i = 0; i < k; ++i) printf("     %llx %llu\n", (unsigned long long)o[i].at, (unsigned long long)o[i].size); }
    { struct part o[7]; memcpy(o, g, sizeof(g)); for (int i = 0; i < 7; ++i) o[i].at += 0x400000; make(1, o, 7); check(room_lowest(b, all) == 0x400000 && room_find(b, all, &c, &d) == 0 && c.at == 0x8f69340 && d.at == 0xe7c5a80, "an older PS4 game, made for one place: the rooms count from where it begins"); make(1, g, 7); check(!room_lowest(b, all), "and one that can lie anywhere"); }
    struct part x[7]; memcpy(x, g, sizeof(g)); x[1].at = 0x8f69300; make(1, x, 7); check(room_find(b, all, &c, &d) != 0, "something else lies right behind the code: no room is claimed");
    memcpy(x, g, sizeof(g)); x[0].size = x[0].in_file = 0x8f6c000; make(1, x, 7); check(room_find(b, all, &c, &d) != 0, "code that fills its last page: no room");
    memcpy(x, g, sizeof(g)); x[4].type = 0; make(1, x, 7); check(room_find(b, all, &c, &d) != 0 && !d.size, "pointers that are locked later are never taken for data");
    memcpy(x, g, sizeof(g)); x[4].at = ~0ull - 5; make(1, x, 7); check(room_find(b, all, &c, &d) != 0, "a size that runs over the end");
    const size_t n = make(1, g, 7); int fine = 1; for (size_t k = 0; k < n; ++k) { unsigned char *const s = malloc(k ? k : 1); memcpy(s, b, k); fine &= room_find(s, k, &c, &d) != 0; free(s); } check(fine, "a head that is cut short, at every length");
    srand(1); for (int i = 0; i < 200000; ++i) { make(i % 3, g, 7); for (int k = 0; k < 4; ++k) b[(size_t)rand() % n] = (unsigned char)rand(); unsigned char *const s = malloc(n); memcpy(s, b, n); if (room_find(s, n, &c, &d) == 0 && (((c.at + c.size) | (d.at + d.size)) & 0x3fff || c.size > 0x4000 || d.size > 0x4000)) fine = 0; free(s); } check(fine, "200000 damaged heads");
    if (argc > 1) { FILE *f = fopen(argv[1], "rb"); if (f) { memset(b, 0, sizeof(b)); const size_t got = fread(b, 1, sizeof(b), f); fclose(f); check(room_find(b, got, &c, &d) == 0, "VeyAmux's own program"); printf("     code %llx %llu, data %llx %llu\n", (unsigned long long)c.at, (unsigned long long)c.size, (unsigned long long)d.at, (unsigned long long)d.size); } }
    return bad != 0;
}
