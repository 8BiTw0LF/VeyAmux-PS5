/* See director.h. */
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <ps5/kernel.h>
#include "careful.h"
#include "director.h"
#include "fgng/gpu/ng_gpu.h"
#include "frames.h"
#include "hook.h"
#include "panel.h"

enum { LOOK, PEEK, BITS, LAYOUT, SEND, CHECK, WORK, CLOCK, COMPARE, SHOW, WATCH, ASIDE, THIRDS, ONLY, LOAD, REST, OVER };
#ifndef LOOKS
#define LOOKS 900                                   /* a second or so each: a game can be dark for long while it starts */
#endif
#define SLOWEST 24.f                                /* pictures a second: below that, what lies between two of them cannot be made out (Another World: 8 to 20) */
enum { ALONE = 99 };                                /* `look`: only the small panel */
enum { PLACES = 32 };                               /* where an old screen's small picture is compared */
enum { SAMPLES = 16, TRIES = 90, PICTURES = 120 };
static struct {
    pid_t game; uint64_t data; director_say say; int look, state, asked, tries, free, ten, strikes, slow, fast; uint32_t ask, part, sets, flips, made, ending, own_flips; unsigned own_ms;
    unsigned age, clock, seconds; float usual, slow_at, sum[2][3], far, light, rough[2]; float beside[2][2][3]; int even, three, blind, poor, crawls; unsigned hold, held; uint32_t few; int no_room, stage_of; uint64_t v2; director_put put; int sure, learned, quick, again, gauge, doubt, panel, panel_busy; unsigned panel_ms; uint32_t seen; unsigned gauge_ms; uint64_t gauge_at; float time; int tune, soon, waits; int neo, screen, wish, before, probe, way, same, stage, alike, said_wait; float ways[4][2]; uint32_t pace; struct frames_old as, whole; int fg, may_more; struct frames frames; struct hook h; unsigned rests, brief, since;
} d;
static unsigned char made[FRAMES_HEAD - FRAMES_MADE], came[HOOK_CHUNK]; static uint32_t pixels[SAMPLES * HOOK_CHUNK / 4];

static void say(const char *format, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *format, ...) { char text[400] = "fg: "; va_list a; va_start(a, format); vsnprintf(text + 4, sizeof(text) - 4, format, a); va_end(a); d.say(text); }
static void go(int state) { d.state = state; d.asked = 0; d.part = 0; d.age = 0; d.clock = 0; d.flips = d.h.flips; }

/* a request to the game's thread; 1 when it has been answered. Called again with the same request until then */
static int door(uint32_t kind, uint64_t at, const void *bytes, uint32_t size, uint64_t v0, uint64_t v1) {
    if (!d.asked) {
        struct { uint32_t kind, size; uint64_t at, value[5]; } head = { kind, size, at, { v0, v1, d.v2, 0, 0 } };
        _Static_assert(offsetof(struct door, kind) == 8 && offsetof(struct door, said) == 8 + sizeof(head), "the head of a request");
        if (d.h.door.ask != d.h.door.answered) return 0;            /* (the one before it) */
        d.ask = d.h.door.ask + 1;
        if ((bytes && hook_send(d.game, d.data, offsetof(struct hook, door) + offsetof(struct door, bytes), bytes, size) != 0) || hook_send(d.game, d.data, offsetof(struct hook, door) + 8, &head, sizeof(head)) != 0 ||
            hook_send(d.game, d.data, offsetof(struct hook, door) + offsetof(struct door, ask), &d.ask, 4) != 0) return 0;
        d.asked = 1; return 0;
    }
    if (d.h.door.answered != d.ask) return 0;
    d.asked = 0; if (kind == DOOR_GET) memcpy(came, (const void *)(uintptr_t)d.h.door.bytes, size);
    return 1;
}
/* Only what the chip does not have yet is sent, a piece at a time, and read back. 1: all of it is there */
static unsigned char sent[FRAMES_HEAD - FRAMES_MADE]; static struct panel panel; static uint32_t dots[PANEL_WORDS]; static struct panel_says says; static unsigned says_ms;
static struct { int way; float rough; unsigned long long mark; } known;
static int deliver(void) {
    for (;;) {
        const size_t at = (size_t)(d.part / 2) * HOOK_CHUNK; if (at >= d.frames.size) return 1;
        const size_t left = d.frames.size - at; const uint32_t n = left < HOOK_CHUNK ? (uint32_t)left : HOOK_CHUNK;
        if (!(d.part & 1) && !d.asked && d.same && !memcmp(sent + at, made + at, n)) { d.part += 2; continue; }
        if (!door(d.part & 1 ? DOOR_GET : DOOR_PUT, d.h.block + FRAMES_MADE + at, d.part & 1 ? NULL : made + at, n, 0, 0)) return 0;
        if (d.part & 1 && memcmp(came, made + at, n) != 0) return -1;
        memcpy(sent + at, made + at, n); ++d.part; if (d.part / 2 * HOOK_CHUNK >= d.frames.size) return 1;
        return 0;
    }
}
/* a list of our own, if the game's is too short (hook.h) */
static void allow_own(void) {
    const uint32_t own = !d.h.old && !d.h.missed && d.frames.size <= FRAMES_RING - FRAMES_MADE, room = HOOK_OWN_ROOM; const uint64_t at = d.h.block + FRAMES_RING;
    if (at != d.h.own_at || room != d.h.own_room) { const uint32_t no = 0; hook_send(d.game, d.data, offsetof(struct hook, own), &no, sizeof(no)); hook_send(d.game, d.data, offsetof(struct hook, own_at), &at, sizeof(at)); hook_send(d.game, d.data, offsetof(struct hook, own_room), &room, sizeof(room)); d.h.own = 0; }
    if (own != d.h.own) hook_send(d.game, d.data, offsetof(struct hook, own), &own, sizeof(own)); }
static int run(uint32_t how) { return hook_send(d.game, d.data, offsetof(struct hook, run), &how, 4); }
/* a PS4 game: are pairs shown, or only its own pictures (made large, if that is wanted)? */
static int pairs(int yes) { const uint32_t fg = (uint32_t)yes; d.fg = yes; return d.h.fg == fg ? 0 : hook_send(d.game, d.data, offsetof(struct hook, fg), &fg, sizeof(fg)); }
/* a PS4 game's chip that is not done: how far did it come? */
static void chip_said(void) {
    uint32_t at[3] = { 0, 0, 0 }; uint64_t clock[2] = { 0, 0 }; const int e = careful_read(d.game, d.h.block + FRAMES_FENCE, &at[0], 4) | careful_read(d.game, d.h.block + FRAMES_DONE, &at[1], 4) | careful_read(d.game, d.h.block + FRAMES_READ, &at[2], 4) | careful_read(d.game, d.h.block + FRAMES_CLOCK, clock, 16);
    say("the chip: %u works given, the last to stage %u; it stands at %u, done %u, of %u; begun %llx, ended %llx (%d); queue %d read to %u, rung %u times", d.h.made, d.h.stage, at[0], at[1], d.h.value, (unsigned long long)clock[0], (unsigned long long)clock[1], e, d.h.lane, at[2], d.h.rung);
}
static void over(const char *why, long number) {
    run(0); say("%s (%ld); the game runs on without it", why, number); go(OVER); d.ending = d.free; }     /* (then the game's own pace again) */

static uint64_t sample(uint64_t picture, uint32_t i, uint32_t width, uint32_t height) {    /* places spread over a picture */
    const uint64_t size = (uint64_t)((width + 127) / 128) * ((height + 127) / 128) * 0x10000; return picture + (size * (2 * i + 1) / (2 * SAMPLES) & ~(uint64_t)(HOOK_CHUNK - 1));
}
static void not_taken(void) { if (d.h.give_said == OLD_SLOW) { chip_said(); over("the chip was not done with ours in time", (long)d.h.made); } else over("the console did not take our commands", (long)d.h.give_said); }
static void add(float sum[3], const unsigned char *at) {
    for (uint32_t i = 0; i < HOOK_CHUNK / 4; ++i) { uint32_t v; memcpy(&v, at + i * 4, 4); for (int k = 0; k < 3; ++k) sum[k] += d.ten ? (float)(v >> (10 * k) & 1023) / 1023.f : (float)(v >> (8 * k) & 255) / 255.f; }
}
static uint32_t width(void) { return (uint32_t)(d.h.attribute[1] >> 32); }
static uint32_t height(void) { return (uint32_t)d.h.attribute[2]; }

static struct frames_tight tight(int way) { return (struct frames_tight){ (const uint64_t *)(uintptr_t)d.h.meta, (uint32_t)d.h.attribute[6], !(way & 2) }; }
/* how unlike each other neighbours are, and how bright they are, in a row of n pixels: a picture is smooth, one that is read the wrong way is not */
static void rough_of(const unsigned char *at, uint32_t n, int ten, float *rough, float *light) {
    float before[3] = { 0 }; for (uint32_t p = 0; p < n; ++p) { uint32_t v; memcpy(&v, at + p * 4, 4); for (int k = 0; k < 3; ++k) { const float now = ten ? (float)(v >> (10 * k) & 1023) / 1023.f : (float)(v >> (8 * k) & 255) / 255.f; if (p) *rough += (now > before[k] ? now - before[k] : before[k] - now) / (3.f * (float)(n - 1)); *light += now / (3.f * (float)n); before[k] = now; } }
}
/* the same place in a picture of the game, wherever it lies: 8 x 8 pixels, or 8 of a row; *count: how many there are */
static uint64_t place(uint32_t x, uint32_t y, uint32_t *count) { *count = d.h.old && !d.as.tiled ? 8 : 64; return d.h.data[0] + (d.h.old ? frames_old_at(&d.as, x, y) : ng_tiled_offset(width(), x, y)); }
static void average(float sum[3], uint32_t n) { sum[0] = sum[1] = sum[2] = 0; for (uint32_t p = 0; p < n; ++p) { uint32_t v; memcpy(&v, came + p * 4, 4); for (int k = 0; k < 3; ++k) sum[k] += (d.ten ? (float)(v >> (10 * k) & 1023) / 1023.f : (float)(v >> (8 * k) & 255) / 255.f) / (float)n; } }
/* The pace. The console shows a picture for (pace + 1) refreshes, at most 4. The game's wish was made for a screen of 60 Hz; once it runs at 120 there are twice
 * as many, unless the game saw that and asked anew (twice: 2). own: as the game wants it alone; shared: with ours in between, half as long each. A game that wants 40 (every third refresh of 120) gets
 * two of ours for one of its own (`three`), each picture one refresh; without the memory for that, one of ours and no fixed pace */
static uint64_t own(void) { const int w = d.h.wish; return (uint64_t)(w < 0 ? 0 : d.h.twice != 1 ? w : w && !d.h.old ? 3 : 1); }      /* (a PS4 game's library knows no 3: hook.c's old_slow) */
static uint64_t shared(void) { const int w = d.h.wish; return (uint64_t)(!d.three && d.h.twice && (w > (d.h.twice == 2 ? 2 : 0) || (d.usual < 36.f && !(d.h.twice == 2 && w == 2)))); }
/* Ours are shown at once, the game's own as long as nothing new comes. So the time from the picture before to ours is longer than from ours to the next when the game does not
 * fill its pace (50 a second on 120 Hz: 11.7 and 8.3 ms), and ours has to be of that moment, not of the middle */
static float moment(float now) {
    const float stays = (float)(d.pace + 1) / (d.h.twice ? 120.f : 60.f), t = 1.f - (d.three ? 2.f : 1.f) * stays * now, least = d.three ? .2f : .5f, most = d.three ? .4f : .7f;
    return t < least ? least : t > most ? most : t; }
static uint32_t part_of(uint32_t whole, uint32_t i) { return (whole * i / PLACES + whole / (2 * PLACES)) & ~7u; }
/* an old screen: is the small picture the game's, place by place? In a PS4 game also: is the one that will be shown, ours or the game's made large? 1: compared, *far: how far apart on average, *light: how bright */
static int alike(float *far, float *light) {
    const uint32_t i = d.part / 2, small = d.part & 1, x = part_of(width(), (i * 7 + 3) % PLACES), y = part_of(height(), i); float *const sum = d.sum[small];
    uint32_t n; const uint64_t whole = place(x, y, &n), at = small ? d.frames.image[0] + ((uint64_t)((y + (n > 8 ? 4 : 0)) * d.frames.height / height()) * d.frames.pitch + (x + 4) * d.frames.width / width()) * 4 : whole;
    uint64_t from = at; if (small && !d.look) from = (d.h.large ? d.frames.large + (uint64_t)d.h.count * frames_old_picture(d.whole.pitch, d.whole.height) : d.frames.image[FG_OURS]) + frames_old_at(&d.whole, (x * d.whole.width / width()) & ~7u, (y * d.whole.height / height()) & ~7u);
    else if (small) n = 1;
    if (!door(DOOR_GET, from, NULL, n * 4, 0, 0)) return 0;
    if (!d.part) d.far = d.light = 0;
    average(sum, n);
    if (small) for (int k = 0; k < 3; ++k) { const float a = d.sum[0][k], b = d.sum[1][k]; d.far += (a > b ? a - b : b - a) / (3 * PLACES); d.light += a / PLACES; }
    if (++d.part < 2 * PLACES) return 0;
    *far = d.far; *light = d.light; return 1;
}

/* A PS4 game's pictures lie as on a PS4 or as on a PS4 Pro. The console can be asked, and the picture itself is: two pieces beside each other are more alike than two
 * that are not. 1: told, d.as.neo; 0: not yet, or once more */
static int laid(void) {
    const uint32_t i = d.part, neo = i & 1, right = i >> 1 & 1, k = i / 4, x = part_of(width(), (k * 7 + 3) % PLACES), y = part_of(height(), k); uint32_t n; d.as.neo = (int)neo;
    const uint64_t at = place(x + right * 8, y, &n); if (!door(DOOR_GET, at, NULL, n * 4, 0, 0)) return 0;
    if (!i) d.rough[0] = d.rough[1] = 0;
    average(d.beside[neo][right], n); if (right) for (int c = 0; c < 3; ++c) { const float a = d.beside[neo][0][c] - d.beside[neo][1][c]; d.rough[neo] += (a < 0 ? -a : a) / (3 * PLACES); }
    return ++d.part == 4 * PLACES;
}

void director_files(director_put put) { d.put = put; }
void director_begin(pid_t game, uint64_t data, int look, director_say told) { if (d.put) d.put(NULL, 0, 0); memset(&d, 0, sizeof(d)); memset(&known, 0, sizeof(known)); d.look = look; d.game = game; d.data = data; d.say = told; }

/* what a game's pictures are like; the same again: what was found out holds */
static unsigned long long mark_of(void) { unsigned long long m = 14695981039346656037ull; const uint64_t all[] = { d.h.attribute[1] >> 32, d.h.attribute[2], d.h.attribute[4], d.h.attribute[6], d.h.count, (uint64_t)d.blind }; for (size_t i = 0; i < sizeof(all) / sizeof(all[0]); ++i) m = (m ^ all[i]) * 1099511628211ull; return m; }
void director_known(const char *text) { if (!text || sscanf(text, "%d %f %llx", &known.way, &known.rough, &known.mark) != 3 || known.way < 0 || known.way > 3) memset(&known, 0, sizeof(known)); }
const char *director_learned(void) {
    static char text[64]; if (d.look || d.learned != 1 || (d.h.old && !d.as.tiled)) return NULL;
    d.learned = 2; const int way = d.h.old ? d.as.neo != 0 : d.blind ? d.way : d.ten; if (known.mark == mark_of() && known.way == way) return NULL;
    snprintf(text, sizeof(text), "%d %.4f %llx", way, (double)d.rough[0], mark_of()); return text;
}
/* the work is laid out and sent. what: how it is known what its pictures are like */
static int lay_out(void) {
    const struct frames_tight t = tight(d.way), *const keys = d.h.tight ? &t : NULL;
    const int e = d.look == ALONE ? frames_alone(width(), height(), d.h.block, (const uint64_t *)(uintptr_t)d.h.data, d.h.count, d.ten, made, &d.frames) : d.look ? frames_crt(d.look, width(), height(), d.h.block, d.h.far, (const uint64_t *)(uintptr_t)d.h.data, d.h.count, d.ten, keys, made, &d.frames) : frames_build(width(), height(), d.h.block, d.h.far, (const uint64_t *)(uintptr_t)d.h.data, d.h.count, d.h.ours, d.h.each, d.ten, keys, made, &d.frames);
    if (e) { over("the work could not be laid out", e); return 1; }
    d.time = .5f; d.tune = 0; d.tries = 0; d.stage_of = 0; say("the work: %zu bytes, %u commands", d.frames.size, d.frames.run[0].words_all); go(d.put ? LOAD : SEND); d.own_flips = d.h.flips; d.own_ms = 0; return 1;
}
/* a game that is known: a dark picture tells nothing, and need not; one that is not alike three times is looked at anew. 1: that was all */
static int settled(int dark, int far) {
    if (!d.sure || (!dark && !far)) return 0;
    if (dark) { go(SHOW); return 1; }
    if (++d.tries < 3) { go(COMPARE); return 1; }
    say("not as it was the last time: looked at anew"); run(0); d.sure = 0; memset(&known, 0, sizeof(known)); d.tries = d.way = d.same = d.stage = 0; memset(d.ways, 0, sizeof(d.ways)); go(d.blind ? PEEK : BITS); return 1;
}
/* The screen may have gone back to 60 Hz (a game may do that; and the console may say yes and stay there): every picture of pace p then stays (p + 1) of 60, so that
 * the game stands at half its speed. now: its pictures a second, per: how many are shown for each, pace: as the console has it */
static int like_60(float now, uint32_t per, uint64_t pace) { const float hz = now * (float)per * (float)(pace + 1); return d.h.twice && now < d.usual * .8f && hz > 50.f && hz < 68.f; }
/* so it is measured: how often is it drawn? */
static int doubt(float now) { d.doubt = 1; d.gauge = 0; d.slow_at = now; return 1; }
/* it is asked for 120 again, twice at most: if it has them, nothing changes. 1: asked */
static int again_120(float now) {
    if (d.again >= 2) return 0;
    ++d.again; d.screen = 0; say("the game makes %.1f of %.1f: the screen may be back at 60 Hz (the game set it up %u times, to %u last), so it is asked for 120 again", (double)now, (double)d.usual, d.h.outputs, d.h.output_mode); go(SHOW); return 1;
}
/* the screen counts as one of 60 Hz from now on, or of 120 after all */
static int counts_as(uint32_t twice) {
    if (hook_send(d.game, d.data, offsetof(struct hook, twice), &twice, sizeof(twice)) != 0) return 0;
    d.h.twice = twice; d.screen = twice ? 2 : 1; say(twice ? "the screen has 120 Hz after all" : "the screen stays at 60 Hz, whatever the console says"); d.again = twice ? 9 : 2; return 1;
}
void director_panel(int wanted) { d.panel = wanted; frames_panel(wanted); memset(&panel, 0, sizeof(panel)); says_ms = 0; }
/* the panel says how it goes now: ten times a second, its numbers four times. 1: its dots are on their way, and nothing else is until they are there */
static int panel_step(unsigned ms) {
    if (!d.panel || !d.frames.panel || !d.h.fn_look) return 0;
    if (!d.h.gauge) { const uint32_t yes = 1; hook_send(d.game, d.data, offsetof(struct hook, gauge), &yes, sizeof(yes)); d.seen = d.h.seen_at; return 0; }
    if (d.h.seen_at - d.seen > 31) d.seen = d.h.seen_at - 31;
    for (; d.seen != d.h.seen_at; ++d.seen) panel_add(&panel, d.h.seen[d.seen & 31][0], d.h.seen[d.seen & 31][1]);
    d.panel_ms += ms; says_ms += ms;
    if (!d.panel_busy) {
        if (d.state != WATCH || d.asked || d.panel_ms < 100 || d.gauge == 1 || d.probe) return 0;
        if (says_ms >= 250) { says = panel_reads(&panel); says_ms = 0; }
        panel_draw(&panel, &says, dots); d.panel_busy = 1; d.panel_ms = 0;
    }
    if (!door(DOOR_PUT, d.frames.panel, dots, sizeof(dots), 0, 0)) return 1;
    d.panel_busy = 0; return 0;
}
static int step(unsigned ms);
int director_step(unsigned ms) { const int more = step(ms); return more == 2 && d.panel ? 1 : more; }
static int step(unsigned ms) {
    static const char *const why[] = { "this console lacks something it takes", "its pictures are of another kind (how many, or another format)", "its pictures are compressed", "it leaves too little memory", "the console gave no memory", "the console gave no place for the memory", "" };
    if (!d.say) return 0;
    if (!hook_look(d.game, d.data, &d.h)) return hook_alive(d.game) ? 1 : 0;
    d.age += ms; d.clock += ms;
    if (d.state > LOOK && d.state < OVER && (d.h.sets != d.sets || (!d.h.first && d.look >= 0))) { say("the game set up its pictures anew"); go(LOOK); if (d.h.three) { const uint32_t no = 0; hook_send(d.game, d.data, offsetof(struct hook, three), &no, sizeof(no)); } d.three = d.even = 0; d.usual = 0; d.stage = 0; d.alike = 0; d.said_wait = 0; d.panel_busy = 0; }
    if (d.state > LOOK && d.state < OVER && panel_step(ms)) return 1;
    switch (d.state) {
    case LOOK:
        if (d.free) { if (door(DOOR_CALL, d.h.fn_rate, NULL, 0, d.h.handle, own())) d.free = 0; return 1; }     /* (the game's own pace, until ours are there again) */
        if (!d.h.sets || !d.h.flips || d.h.registers != d.h.entered) {
            if (d.age > 8000 && !d.said_wait) { d.said_wait = 1; say("still in the first look after 8 s: sets %u, flips %u, registered %u/%u, mode %u, %u buffers", d.h.sets, d.h.flips, d.h.registers, d.h.entered, d.h.mode, d.h.count); }
            return 1;
        }
        if (d.h.old) {                              /* a PS4 game: by which call does it show its pictures? */
            if (d.h.flips < 128) return 1;
            if (d.look >= 0 && !d.h.lane && d.h.block && d.h.ways[2] > d.h.ways[0] + d.h.ways[1] && d.age < 15000) return 1;       /* (veyamuxd.c looks for the calls) */
            if (d.h.fn_neo && !d.neo) { if (!door(DOOR_CALL, d.h.fn_neo, NULL, 0, 0, 0)) return 1; d.neo = d.h.door.said == 1 ? 2 : 1; say("%s", d.neo > 1 ? "it runs as on a PS4 Pro" : "it runs as on a PS4"); }
            say("shown by %u, %u and %u calls; %u lists, the last of %u words, the console's place %u from its end, there %08x %08x %08x %08x, at the end %08x %08x %08x %08x", d.h.ways[0], d.h.ways[1], d.h.ways[2], d.h.lists, d.h.words, d.h.place, d.h.ends[0], d.h.ends[1], d.h.ends[2], d.h.ends[3], d.h.ends[4], d.h.ends[5], d.h.ends[6], d.h.ends[7]);
            if (d.look >= 0 && d.h.ways[2] > d.h.ways[0] + d.h.ways[1]) { if (!d.h.fn_give && d.h.lane <= 0) { d.sets = d.h.sets; over("this PS4 game asks for its pictures itself, and the console has no call for ours", (long)d.h.ways[2]); return 1; } if (!d.h.lane) { const int32_t none = -1; if (hook_send(d.game, d.data, offsetof(struct hook, lane), &none, sizeof(none)) != 0) return 1; d.h.lane = none; }      /* (not later either: the work is laid out for one or the other) */
                say("it asks for its pictures itself: ours go to the chip %s (%d, %08x)", d.h.lane > 0 ? "by a queue of their own" : "as lists of their own, behind its own", d.h.lane, (unsigned)d.h.lane_said); }
        }
        const int may = d.h.block && d.h.first ? kernel_get_vmem_protection(d.game, (intptr_t)d.h.data[0], 16) : 0; if (d.h.block && d.h.first && (may < 0 || !(may & PROT_READ)) && d.age < 5000 && !(known.mark && (d.blind = 1, known.mark == mark_of()))) return 1;     /* (a game that starts may not have laid them out yet) */
        d.sets = d.h.sets; if (d.look < 0) { say("nothing is drawn in this game: only a screen of 120 Hz (offered: %d; the calls for the screen here: %x)", d.h.offers, d.h.more_calls); go(ONLY); return 1; }
        d.poor = d.h.block_why == BLOCK_FEW || d.h.only == BLOCK_FEW;
        if (d.h.only) { say("no frame generation here: %s. The panel alone, in %u KiB%s (of the other kind of memory %llu MiB are there)", why[d.h.only < BLOCK_TAKEN ? d.h.only : BLOCK_FEW], d.h.bytes >> 10, d.h.flex ? " of the other kind" : "", (unsigned long long)d.h.left_of >> 20); if (!d.look) d.look = ALONE; }
        if (d.h.want & (OLD_FRAMES | OLD_LARGE)) say("wanted:%s%s; large ones %s (%08x); the calls for the screen here: %x", d.h.want & OLD_FRAMES ? " frame generation" : "", d.h.want & OLD_LARGE ? " large pictures" : "", d.h.large ? "accepted" : d.h.refused ? "refused" : "not used", (unsigned)d.h.refused, d.h.more_calls);
        say("memory: %s%s; block %llx (%08x), 120 Hz offered %d set %08x, our pictures %08x from %u, %u for each%s", d.h.block_why < BLOCK_TAKEN ? why[d.h.block_why] : "taken", d.h.flex ? " of the other kind" : "", (unsigned long long)d.h.block, (unsigned)d.h.block_said, d.h.offers, (unsigned)d.h.configured, (unsigned)d.h.joined, d.h.first, d.h.each, d.h.turns ? ", two that take turns" : d.h.loan ? ", in the game's own picture that comes next" : "");
        if (!d.look && d.h.block && !d.h.fn_rate) { over("the console has no pace to give", 0); return 1; }
        if (!d.h.block || !d.h.first) { over(d.look ? "an old screen is not for this game yet" : "frame generation is not for this game yet", d.h.block ? d.h.joined : (long)d.h.block_why); return 1; }
        /* pictures the processor may not read are looked at by the chip, as compressed ones are */
        d.blind = d.h.tight || (!d.h.old && may < 0) || (!d.h.old && !(may & PROT_READ)); if (d.h.old && (may < 0 || !(may & PROT_READ))) { over("its pictures cannot be read", may); return 1; }
        if (d.blind && !d.h.tight) say("its pictures cannot be read by the processor (%x): the chip looks at them", (unsigned)may);
        if (!d.h.old && !d.look && known.mark && known.mark == mark_of() && !d.sure) { d.sure = 1; d.way = known.way; d.ten = known.way & 1; d.rough[0] = known.rough; say("known from the last time: %d bits a colour%s", d.ten ? 10 : 8, d.h.tight ? known.way & 2 ? ", the keys plainly" : ", the keys as the drawing half lays them" : ""); return lay_out(); }
        if (d.blind && d.h.bytes < FRAMES_CRT_BYTES) { over("too little memory for the chip to look at them", (long)d.h.bytes); return 1; }
        d.tries = 0; if (!d.h.old && d.blind) { d.way = 0; d.same = 0; memset(d.ways, 0, sizeof(d.ways)); if (d.h.tight) say("its pictures are compressed (%x; the first at %llx, its keys at %llx; %llx)", (unsigned)d.h.attribute[6], (unsigned long long)d.h.data[0], (unsigned long long)d.h.meta[0], (unsigned long long)d.h.clear); go(PEEK); return 1; }
        if (!d.h.old) { go(BITS); return 1; }
        d.ten = (uint32_t)(d.h.attribute[4] >> 32) >> 24 == 0x88; d.as = (struct frames_old){ width(), height(), (uint32_t)d.h.attribute[1], !(d.h.attribute[0] >> 32), 0, d.ten, d.h.lane > 0 }; go(LAYOUT); return 1;
    case PEEK: {                                    /* compressed pictures cannot be read from here, so the chip makes them small in each way they may lie: 8 or 10 bits, and two for the keys. One of them looks like a picture */
        enum { ROWS = 24, LONG = 64 };
        if (!d.stage) {
            if (!d.asked && !d.part && d.age < (d.way || d.tries ? 0u : 1000u)) return 1;
            if (!d.part && !d.asked) { const struct frames_tight t = tight(d.way); const int e = frames_peek(width(), height(), d.h.block, (const uint64_t *)(uintptr_t)d.h.data, d.h.count, d.way & 1, d.h.tight ? &t : NULL, made, &d.frames); if (e) { over("the work could not be laid out", e); return 1; } }
            const int there = deliver(); if (there < 0) { over("what was sent did not arrive whole", d.part); return 1; }
            if (!there) return 1;
            d.same = 1; allow_own(); if (hook_send(d.game, d.data, offsetof(struct hook, program), d.frames.run, sizeof(d.frames.run)) != 0 || run(1) != 0) { over("it could not be started", 0); return 1; }
            go(PEEK); d.stage = 1; d.made = d.h.made; return 1;
        }
        if (d.stage == 1) {
            if (d.h.full) { over("the game has no room for our commands", (long)d.h.made); return 1; }
            if (d.h.made - d.made < 8) { if (d.age > 15000) over("the chip does not keep up", (long)d.h.late); return 1; }
            run(0); go(PEEK); d.stage = 2; d.made = d.h.flips; return 1;
        }
        if (d.stage == 2) { if (d.h.flips - d.made < 6) return 1; go(PEEK); d.stage = 3; return 1; }        /* (nothing of it is at work any more) */
        const uint32_t i = d.part; if (!door(DOOR_GET, d.frames.image[0] + ((uint64_t)((480 * i + 240) / ROWS) * d.frames.pitch + 40 + (i * 7 + 3) % ROWS * 48) * 4, NULL, LONG * 4, 0, 0)) return 1;
        rough_of(came, LONG, d.way & 1, &d.ways[d.way][0], &d.ways[d.way][1]); if (++d.part < ROWS) return 1;
        d.ways[d.way][0] /= ROWS; d.ways[d.way][1] /= ROWS; d.stage = 0; if (++d.way < 4) { go(PEEK); return 1; }
        int best = 0; for (int k = 1; k < 4; ++k) if (d.ways[k][0] < d.ways[best][0] * .98f) best = k;
        const float smooth = d.ways[best][0], bits = d.ways[best ^ 1][0], keys = d.ways[best ^ 2][0]; const int bright = d.ways[best][1] > .06f && smooth > .0001f && smooth < .12f, sure = bright && bits > 1.6f * smooth;
        if (d.tries % 10 == 0 || sure) say("read in four ways, %.4f %.4f %.4f %.4f rough, %.3f bright", (double)d.ways[0][0], (double)d.ways[1][0], (double)d.ways[2][0], (double)d.ways[3][0], (double)d.ways[best][1]);
        d.alike = sure && keys <= 1.6f * smooth ? d.alike + 1 : 0;      /* (both ways for the keys the same: then nothing is compressed right now) */
        if (!sure || (keys <= 1.6f * smooth && d.alike < 6)) { d.way = 0; memset(d.ways, 0, sizeof(d.ways)); if (++d.tries >= LOOKS / 2) over("its pictures do not tell how they are compressed", (long)(smooth * 10000)); else go(PEEK); return 1; }
        if (keys <= 1.6f * smooth) best &= 1;
        d.ten = best & 1; d.way = best; d.rough[0] = smooth; say("%d bits a colour, the keys %s, after %d looks", d.ten ? 10 : 8, !d.h.tight ? "not needed" : best & 2 ? "plainly" : "as the drawing half lays them", d.tries + 1);
        return lay_out(); }
    case LAYOUT:
        if (!d.sure && !d.look && d.h.old && d.as.tiled && known.mark && known.mark == mark_of() && known.way < 2) { d.sure = 1; d.as.neo = known.way; say("its pictures lie as on a PS4%s, known from the last time", known.way ? " Pro" : ""); }
        if (!d.asked && !d.part && !d.sure && d.age < 1000) return 1;
        if (d.as.tiled && !(d.sure && d.h.old)) {
            if (!laid()) return 1;
            const float a = d.rough[0], b = d.rough[1]; const int told = a > .002f && b < a * .6f ? 2 : b > .002f && a < b * .6f ? 1 : 0;
            if (!told) { if (d.tries % 15 == 0) say("its pictures do not tell yet how they lie (%.4f, %.4f)", (double)a, (double)b); if (++d.tries >= LOOKS / 4) over("its pictures do not tell how they lie", (long)(a * 10000)); else go(LAYOUT); return 1; }
            say("its pictures lie as on a PS4%s (%.4f, %.4f), after %d looks", told > 1 ? " Pro" : "", (double)a, (double)b, d.tries + 1);
            if (d.neo && d.neo != told && ++d.strikes < 3) { if (d.strikes == 1) say("the console says otherwise: looked at twice more"); go(LAYOUT); return 1; }       /* (a game may keep the other way for its screen: what is seen counts, and the small picture is compared before anything is shown) */
            d.strikes = 0;
            d.as.neo = told > 1;
        }
        if (!d.look) {
            const int large = (int)d.h.large, e = frames_build_old(&d.as, large, d.h.block, d.h.far, (const uint64_t *)(uintptr_t)d.h.data, d.h.count, made, &d.frames); if (e) { over("the work could not be laid out", e); return 1; }
            d.whole = d.as; if (large) { d.whole.width = d.frames.width; d.whole.height = d.frames.height; d.whole.pitch = d.frames.pitch; }
            d.time = .5f; d.tune = 0; d.tries = 0; d.fg = (d.h.want & OLD_FRAMES) != 0;
        } else { const int e = d.look == ALONE ? frames_alone_old(&d.as, d.h.block, (const uint64_t *)(uintptr_t)d.h.data, d.h.count, made, &d.frames) : frames_crt_old(d.look, &d.as, d.h.block, (const uint64_t *)(uintptr_t)d.h.data, d.h.count, made, &d.frames); if (e) { over("the work could not be laid out", e); return 1; } }
        say("the work: %zu bytes, %u commands, %u x %u, %d bits a colour", d.frames.size, d.frames.run[0].words_all, d.look == ALONE ? d.as.width : d.look ? d.frames.width : d.whole.width, d.look == ALONE ? d.as.height : d.look ? d.frames.height : d.whole.height, d.ten ? 10 : 8); go(SEND); d.own_flips = d.h.flips; d.own_ms = 0; return 1;
    case BITS:                                      /* 8 or 10 bits a colour? */
        if (!d.asked && !d.part && d.age < 1000) return 1;
        if (!door(DOOR_GET, sample(d.h.data[0], d.part, width(), height()), NULL, HOOK_CHUNK, 0, 0)) return 1;
        memcpy((unsigned char *)pixels + d.part * HOOK_CHUNK, came, HOOK_CHUNK); if (++d.part < SAMPLES) return 1;
        { const int bits = frames_bits(pixels, SAMPLES * HOOK_CHUNK / 4); if (!bits) { if (++d.tries == 15) say("its pictures are dark or of one colour so far (%08x)", pixels[0]); if (d.tries >= LOOKS) over("its pictures do not tell how they are stored", (long)pixels[0]); else { d.part = 0; d.age = 0; } return 1; }
          d.ten = bits == 10; say("%d bits a colour (%08x %08x), after %d looks", bits, pixels[0], pixels[SAMPLES * HOOK_CHUNK / 4 - 1], d.tries + 1); }
        return lay_out();
    case LOAD: {                                    /* the door is slow: the game reads the work from a file, and adds it up */
        const uint64_t to = d.h.block + FRAMES_MADE, text = d.data + offsetof(struct hook, door) + offsetof(struct door, bytes); const uint32_t size = (uint32_t)d.frames.size; const unsigned char *const from = made; int32_t said;
        d.own_ms += ms; d.v2 = 0;
        if (d.age > 60000) { d.put(NULL, 0, 0); over("the work did not arrive", d.stage_of); return 1; }
        if (d.stage_of == 0) { const char *const path = d.h.fn_open && d.h.fn_read && d.h.fn_close ? d.put(from, size, 1) : NULL; if (!path) { say("no file the game could read: by the slow way"); d.stage_of = 5; d.part = 0; return 1; } snprintf((char *)came, sizeof(came), "%s", path); d.stage_of = 1; return 1; }
        if (d.stage_of == 1) { if (!door(DOOR_CALL, d.h.fn_open, came, 128, text, 0)) return 1; said = (int32_t)d.h.door.said; if (said < 0) { say("the game may not read the file (%08x): by the slow way", (unsigned)said); d.put(NULL, 0, 0); d.stage_of = 5; d.part = 0; return 1; } d.ending = (uint32_t)said; d.stage_of = 2; return 1; }
        if (d.stage_of == 2) { d.v2 = size; const int done = door(DOOR_CALL, d.h.fn_read, NULL, 0, d.ending, to); d.v2 = 0; if (!done) return 1; said = (int32_t)d.h.door.said; d.stage_of = said == (int32_t)size ? 3 : 4; if (said != (int32_t)size) say("the game read %d of %u bytes", said, size); return 1; }
        if (d.stage_of == 3 || d.stage_of == 4) { if (!door(DOOR_CALL, d.h.fn_close, NULL, 0, d.ending, 0)) return 1; d.ending = 0; d.put(NULL, 0, 0); d.stage_of += 3; if (d.stage_of == 7) { d.stage_of = 5; d.part = 0; } return 1; }
        if (d.stage_of == 5) {                      /* the slow way: what is not 0 already, a piece at a picture */
            d.age = 0; const uint32_t at = d.part * HOOK_CHUNK; if (at >= size) { d.stage_of = 6; return 1; }
            if (door(DOOR_PUT, to + at, from + at, size - at < HOOK_CHUNK ? size - at : HOOK_CHUNK, 0, 0)) ++d.part;
            return 1;
        }
        if (d.stage_of == 6) { if (!door(DOOR_SUM, to, NULL, size, 0, 0)) return 1; if (d.h.door.said != door_sum((const volatile uint32_t *)(const void *)from, size)) { over("the work did not arrive whole", (long)size); return 1; } d.stage_of = 8; return 1; }
        if (d.own_ms < (d.sure ? 1000u : 2000u)) return 1;
        go(CHECK); d.part = (uint32_t)(size / HOOK_CHUNK); d.stage_of = 9; return 1; }
    case SEND: case CHECK: {                        /* (meanwhile: how many pictures the game makes on its own) */
        d.own_ms += ms; if (d.stage_of == 10 && d.own_ms > 2000) d.stage_of = 9;       /* (only measured again) */
        if (d.stage_of == 10) return 1;
        if (d.stage_of == 9) { d.stage_of = 0; goto there; }
        const size_t at = (size_t)d.part * HOOK_CHUNK, left = d.frames.size - at; const uint32_t n = left < HOOK_CHUNK ? (uint32_t)left : HOOK_CHUNK;
        if (!door(d.state == SEND ? DOOR_PUT : DOOR_GET, d.h.block + FRAMES_MADE + at, d.state == SEND ? made + at : NULL, n, 0, 0)) return 1;
        if (d.state == CHECK && memcmp(came, made + at, n) != 0) { over("what was sent did not arrive whole", (long)at); return 1; }
        ++d.part; if (at + n < d.frames.size) return 1;
        if (d.state == SEND) { go(CHECK); return 1; }
    there:
        if (hook_send(d.game, d.data, offsetof(struct hook, program), d.frames.run, sizeof(d.frames.run)) != 0) { over("the way to it could not be written", 0); return 1; }
        allow_own();
        d.usual = (float)(d.h.flips - d.own_flips) * 1000.f / (float)(d.own_ms ? d.own_ms : 1);
        say("sent and read back; the game makes %.1f a second; the graphics chip starts, unseen", (double)d.usual); go(WORK); d.made = d.h.made; d.few = d.h.few; if (run(1) != 0) over("it could not be started", 0);
        return 1; }
    case WORK:
        if (d.h.give_said) { not_taken(); return 1; }
        if (d.h.full) { over("the game has no room for our commands", (long)d.h.made); return 1; }
        if (d.h.odd > PICTURES && d.h.made - d.made < PICTURES / 4) { say("%u lists, the last of %u words, there %08x %08x, at the end %08x %08x %08x %08x", d.h.lists, d.h.words, d.h.ends[0], d.h.ends[1], d.h.ends[4], d.h.ends[5], d.h.ends[6], d.h.ends[7]); over("the console's place in its commands was not found", (long)d.h.odd); return 1; }
        const uint32_t enough = d.sure ? 30u : d.h.old ? (uint32_t)PICTURES : 60u;
        if (d.h.few - d.few > enough / 2 && (d.h.few - d.few) * 3 > d.h.made - d.made) {     /* (the short first half of the work may fit in every second picture) */
            if (!d.h.row || d.h.row >= HOOK_OWN_ROW) { over("the game's list of commands has too little room for ours: words free", (long)d.h.left); return 1; }
            d.few = d.h.few; d.made = d.h.made; return 1;      /* (its lists are being followed: soon ours can go behind them) */
        }
        if (d.h.missed) { over("the game's list of commands did not come as it was seen to", (long)d.h.mine); return 1; }
        if (d.h.made - d.made < enough) { if (d.age > 30000) { chip_said(); over("the chip does not keep up", (long)d.h.late); } return 1; }
        d.sum[1][0] = (float)(d.h.flips - d.flips) * 1000.f / (float)(d.age ? d.age : 1); go(CLOCK); return 1;
    case CLOCK:
        if (!door(DOOR_GET, d.h.block + FRAMES_CLOCK, NULL, 16, 0, 0)) return 1;
        { uint64_t two[2]; memcpy(two, came, 16); say("%u pictures worked on, %u left out, %u for want of room (%u words free), %u lists of our own; %.2f ms each; the game makes %.1f a second with it", d.h.made - d.made, d.h.late, d.h.few - d.few, d.h.left, d.h.mine, two[1] > two[0] ? (double)(two[1] - two[0]) / 1e5 : 0., (double)d.sum[1][0]); }
        if (!d.look && d.sum[1][0] < d.usual * .8f && ++d.strikes < 3) { run(0); d.part = 0; go(CHECK); d.stage_of = 10; d.own_flips = d.h.flips; d.own_ms = 0; return 1; }     /* (a loading screen? measured again, and sent again) */
        if (!d.look && d.sum[1][0] < d.usual * .8f) { over("it costs this game too much", (long)d.sum[1][0]); return 1; }
        d.strikes = 0;
        memset(d.sum, 0, sizeof(d.sum)); d.tries = 0; go(COMPARE); return 1;
    case COMPARE: if (d.look || d.h.old) {
        if (d.blind || d.look == ALONE) { go(SHOW); return 1; }      /* (it was looked at before: PEEK) */
        float far, light; if (!alike(&far, &light)) return 1;
        if (d.tries % 15 == 0) say(d.look ? "the small picture against the game's: %.3f apart, brightness %.3f" : "ours against the game's: %.3f apart, brightness %.3f", (double)far, (double)light);
        if (d.sure && d.h.old && light < .06f) { go(SHOW); return 1; }      /* (dark, but it was seen to be right before) */
        if (light < .06f || far > .1f) { if (++d.tries > TRIES) { over(d.look ? "the small picture is not the game's" : "our picture is not like the game's", (long)(far * 1000)); return 1; } go(COMPARE); return 1; }      /* (dark, or it moves fast: once more) */
        go(SHOW); return 1;
    } else if (d.blind) {                         /* the game's cannot be read here: ours has to look like a picture, as the small one did */
        if (!door(DOOR_GET, sample(d.frames.image[FG_OURS], d.part, width(), height()), NULL, HOOK_CHUNK, 0, 0)) return 1;
        if (!d.part) d.far = d.light = 0;
        for (uint32_t i = 0; i < HOOK_CHUNK / 64; ++i) for (uint32_t y = 0; y < 4; ++y) rough_of(came + i * 64 + y * 16, 4, d.ten, &d.far, &d.light);     /* (4 x 4 pixels lie together) */
        if (++d.part < SAMPLES) return 1;
        const float n = SAMPLES * HOOK_CHUNK / 16; d.far /= n; d.light /= n; if (d.tries % 15 == 0) say("our picture is %.4f rough, %.3f bright", (double)d.far, (double)d.light);
        if (settled(d.light < .06f, d.far > .02f + 1.5f * d.rough[0])) return 1;
        if (d.light < .06f || d.far > .02f + 1.5f * d.rough[0]) { if (++d.tries > TRIES) { over("our picture is not like the game's", (long)(d.far * 1000)); return 1; } go(COMPARE); return 1; }
        go(SHOW); return 1;
    } else {                                        /* the same places in the game's picture and in ours */
        const uint32_t ours = d.part & 1; if (!door(DOOR_GET, sample(ours ? d.frames.image[FG_OURS] : d.h.data[0], d.part / 2, width(), height()), NULL, HOOK_CHUNK, 0, 0)) return 1;
        add(d.sum[ours], came); if (++d.part < 2 * SAMPLES) return 1;
        float far = 0, light = 0; for (int k = 0; k < 3; ++k) { const float n = SAMPLES * HOOK_CHUNK / 4, a = d.sum[0][k] / n, b = d.sum[1][k] / n; if (a - b > far) far = a - b; if (b - a > far) far = b - a; light += a; }
        if (d.tries % 15 == 0) say("the game's picture %.3f %.3f %.3f, ours %.3f %.3f %.3f", (double)(d.sum[0][0] / 4096), (double)(d.sum[0][1] / 4096), (double)(d.sum[0][2] / 4096), (double)(d.sum[1][0] / 4096), (double)(d.sum[1][1] / 4096), (double)(d.sum[1][2] / 4096));
        if (settled(light < .06f, far > .12f)) { memset(d.sum, 0, sizeof(d.sum)); return 1; }
        if (light < .06f || far > .12f) { if (++d.tries > TRIES) { over("our picture is not like the game's", (long)(far * 1000)); return 1; } memset(d.sum, 0, sizeof(d.sum)); go(COMPARE); d.part = 0; return 1; }      /* (dark, or a new scene in between: once more) */
        go(SHOW); return 1; }
    case SHOW:                                      /* a screen of 120 Hz, once; then the pace, and at once ours between the game's */
        if (!d.part) {
            const int alone = d.h.old && !d.look;     /* (there the game's own can be made large without ours, and it may slow down later) */
            if (alone && d.fg && d.usual < SLOWEST) { d.fg = 0; say("the game makes only %.1f: too few for pictures in between. They come when it makes more", (double)d.usual); }
            if (alone && (d.usual > 75.f || !(d.h.want & OLD_FRAMES))) d.fg = 0;
            if (!d.look && !alone && d.usual > 75.f) { over("the game fills a screen of 120 Hz by itself: no place for more pictures", (long)d.usual); return 1; }
            if (!d.screen && d.usual > 75.f) d.screen = 1;      /* (it is there already) */
            if (!d.screen && !d.again && d.h.twice) { d.screen = 2; d.before = 1; say("the game set the screen up itself, and got 120 Hz"); }
            if (!d.screen && d.h.offers > 0) {
                if (!door(DOOR_CALL, d.h.fn_configure, NULL, 0, d.h.handle, 15)) return 1;
                const int32_t said = (int32_t)d.h.door.said; const uint32_t yes = d.again && d.h.twice ? d.h.twice : d.h.wish > 1 || (d.h.wish == 1 && d.usual > 36.f) ? 2 : 1; /* (a wish that means nothing at 60 Hz: the game has such a screen already) */ d.screen = said >= 0 ? 2 : 1; d.before = d.h.wish; say("the screen was asked for 120 Hz: %08x", (unsigned)said);
                if (said >= 0) { if (hook_send(d.game, d.data, offsetof(struct hook, twice), &yes, sizeof(yes)) != 0) { over("it could not be shown", 0); return 1; } go(SHOW); d.part = 1; return 1; }
            } else if (!d.screen) { d.screen = 1; say("the console offers no 120 Hz here (%d)", d.h.offers); }
            if (alone && d.screen == 1 && d.usual >= 36.f && d.h.wish < 1) { if (d.fg) say("the screen has 60 Hz, and the game fills it: ours are shown when it does not"); d.fg = 0; }
            else if (!d.look && d.screen == 1 && d.usual >= 36.f && d.h.wish < 1) { over("the screen stays at 60 Hz, and the game fills it: no place to show them", (long)d.usual); return 1; }
            d.part = 3;
        }
        if (d.part == 1) { if (!door(DOOR_CALL, d.h.fn_rate, NULL, 0, d.h.handle, own())) return 1; d.part = 2; d.age = 0; d.free = 1; }
        if (d.part == 2) { if (d.age < 2000) return 1; d.part = 3; }      /* (the screen is dark for a moment) */
        if (d.part == 3) {
            if (d.h.twice == 1 && (d.h.wish > 1 || (d.h.wish == 1 && d.before < 1 && d.seconds < 10))) {       /* it asks for more of them now that they are shorter: it knows */
                const uint32_t knows = 2; if (hook_send(d.game, d.data, offsetof(struct hook, twice), &knows, sizeof(knows)) != 0) { over("it could not be shown", 0); return 1; }
                say("the game knows of the 120 Hz, and wants pace %d there", d.h.wish); return 1;
            }
            if (d.look) {                           /* its own pictures alone, as fast as it wants them */
                if (!d.asked) d.wish = d.h.wish;
                if (d.h.twice || d.again) { if (!door(DOOR_CALL, d.h.fn_rate, NULL, 0, d.h.handle, own())) return 1; d.free = 1; }
                if (!d.seconds) say("%d Hz, the game wants pace %d and makes %.1f", d.h.twice ? 120 : 60, d.wish, (double)d.usual);
                if (d.look < 0) { go(WATCH); return 1; }
                if (run(2) != 0) { over("it could not be shown", 0); return 1; }
                go(WATCH); d.slow = d.fast = 0; return 1;
            }
            if (d.h.old && pairs(d.fg) != 0) { over("it could not be shown", 0); return 1; }
            if (d.h.old && !d.fg) {
                if (!d.asked) d.wish = d.h.wish;
                if (d.h.twice || d.free) { if (!door(DOOR_CALL, d.h.fn_rate, NULL, 0, d.h.handle, own())) return 1; d.free = d.h.twice != 0; }
                if (run(d.h.large || d.frames.panel ? 2 : 0) != 0) { over("it could not be shown", 0); return 1; }
                if (!d.seconds) say("%d Hz, the game wants pace %d and makes %.1f; its own pictures%s", d.h.twice ? 120 : 60, d.wish, (double)d.usual, d.h.large ? ", made large" : "");
                go(WATCH); d.slow = d.fast = 0; return 1;
            }
            /* first ours, then the pace: some games ask for theirs at every picture, and only while ours are shown is that kept from the console */
            if (!d.asked && d.h.run != 2) { if (run(2) != 0) over("it could not be shown", 0); return 1; }
            if (!d.asked) { d.wish = d.h.wish; d.pace = (uint32_t)shared(); }
            if (!door(DOOR_CALL, d.h.fn_rate, NULL, 0, d.h.handle, d.pace)) return 1;
            d.free = 1; if ((int32_t)d.h.door.said < 0) { run(0); over("the console refused the pace", (long)(int32_t)d.h.door.said); return 1; }
            if (!d.seconds) say("%d Hz, the game wants pace %d and makes %.1f; every picture stays %u refreshes", d.h.twice ? 120 : 60, d.wish, (double)d.usual, d.pace + 1);
        }
        if (run(2) != 0) { over("it could not be shown", 0); return 1; }
        if (!d.seconds) say("shown from now on");
        if (d.pace != 1 && d.probe != 5) d.probe = 0;
        go(WATCH); d.slow = d.fast = 0; return 1;
    case ONLY:                                      /* how fast is it by itself? */
        if (d.age < 3000) return 1;
        if (d.h.flips - d.flips < 30) { go(ONLY); return 1; }
        d.usual = (float)(d.h.flips - d.flips) * 1000.f / (float)d.age; go(SHOW); return 1;
    case REST:
        if (d.age < 15000u << (d.rests < 5 ? d.rests - 1 : 4)) return 2;
        if (!d.part) { d.part = 1; d.clock = 0; d.flips = d.h.flips; }
        if (d.clock < 1000) return 2;
        { const float now = (float)(d.h.flips - d.flips) * 1000.f / (float)d.clock; if (now < SLOWEST) { d.clock = 0; d.flips = d.h.flips; return 2; }       /* (it loads something) */
          d.usual = now; d.since = d.seconds; d.strikes = 0; say("ours again: the game makes %.1f", (double)now); go(SHOW); d.part = d.screen == 1 ? 0 : 3; return 1; }
    case THIRDS: {                                  /* the time of the first of ours, in each of the lists of commands; then both are shown, or one again */
        const uint32_t programs = d.h.count & 1 ? d.h.count * 2 : d.h.count, yes = d.three == 0; const float time = yes ? 1.f / 3.f : .5f;
        if (!yes && d.h.three) { const uint32_t no = 0; hook_send(d.game, d.data, offsetof(struct hook, three), &no, sizeof(no)); return 1; }
        if (d.part < programs) { if (door(DOOR_PUT, d.frames.when[d.part], &time, sizeof(time), 0, 0)) ++d.part; return 1; }
        if (yes && !d.h.three) { hook_send(d.game, d.data, offsetof(struct hook, three), &yes, sizeof(yes)); return 1; }
        d.three = yes; d.time = time; d.tune = 0; d.even = 0; d.held = 0; if (d.seconds < 60) say(yes ? "the game makes %.1f: two of ours for each of its own, every picture 1 refresh" : "the game makes %.1f: one of ours again", (double)d.usual);
        go(SHOW); d.part = 3; return 1; }
    case WATCH: case ASIDE: {
        if (d.look && d.h.wish != d.wish) { go(SHOW); d.part = 3; return 1; }
        if (d.state == WATCH && (d.seconds >= 3 || d.doubt) && d.gauge < 3 && d.h.fn_vblank && d.h.fn_resolution) {       /* for the log: how often the screen is really drawn, and what the console says of it */
            const uint64_t to = d.data + offsetof(struct hook, door) + offsetof(struct door, bytes); d.gauge_ms += ms;
            if (d.gauge == 1 && !d.asked && d.gauge_ms < 1000) return 1;
            if (!door(DOOR_CALL, d.gauge < 2 ? d.h.fn_vblank : d.h.fn_resolution, NULL, 0, d.h.handle, to)) return 1;
            uint64_t v[3]; memcpy(v, (const void *)(uintptr_t)d.h.door.bytes, sizeof(v));
            if (d.gauge == 0) { d.gauge_at = v[0]; d.gauge_ms = 0; } else if (d.gauge == 1) { d.gauge_at = (v[0] - d.gauge_at) * 1000 / (d.gauge_ms ? d.gauge_ms : 1); } else if (!d.doubt) say("the screen is drawn %llu times a second, the console's number for it is %llu; the game set it up %u times, to %u last", (unsigned long long)d.gauge_at, (unsigned long long)v[2], d.h.outputs, d.h.output_mode);
            ++d.gauge; if (d.gauge < 3 || !d.doubt) return 1;
            d.doubt = 0; const float now = d.slow_at; d.clock = 0; d.flips = d.h.flips; if (d.gauge_at >= 75) return 1;      /* (it is slow for a reason of its own) */
            if (again_120(now)) { d.slow = 0; return 1; }
            if (d.look < 0 && d.again < 9 && counts_as(0)) { go(SHOW); d.part = 3; return 1; }
            return 1;
        }
        if (d.h.old && !d.look && !d.fg && d.probe < 5) {          /* its own pictures: is there a place for ours by now? */
            if (d.h.wish != d.wish) { go(SHOW); d.part = 3; return 1; }
            if (!d.h.run && (d.h.large || d.frames.panel)) { if (d.h.give_said) not_taken(); else over("no room for our commands", (long)d.h.full); return 1; }
            if (!d.asked && d.clock < 1000) return 2;
            if (d.h.large && d.seconds % 10 == 0) {
                if (!door(DOOR_GET, d.h.block + FRAMES_CLOCK, NULL, 16, 0, 0)) return 1;
                uint64_t two[2]; memcpy(two, came, 16); const float cost = two[1] > two[0] ? (float)(two[1] - two[0]) / 1e5f : 0.f; if (d.seconds % 300 == 0) say("a large picture costs %.2f ms", (double)cost);
                d.strikes = cost > 5.f ? d.strikes + 1 : 0; if (d.strikes >= 3) { over("it costs this game too much", (long)cost); return 1; }
            }
            const float now = (float)(d.h.flips - d.flips) * 1000.f / (float)d.clock; d.clock = 0; d.flips = d.h.flips; ++d.seconds;
            if (d.seconds == 5 || d.seconds == 30 || d.seconds % 300 == 0) say("after %u s: the game %.1f a second, its own pictures%s; %u left out, held %u times", d.seconds, (double)now, d.h.large ? " made large" : "", d.h.late, d.h.slept);
            const int place = d.h.want & OLD_FRAMES && now >= SLOWEST && now < (d.screen == 2 ? 66.f : 36.f); d.may_more = place ? d.may_more + 1 : 0;
            if (d.may_more >= 3) { d.may_more = 0; d.usual = now; d.fg = 1; d.waits = 0; d.strikes = 0; say("the game makes %.1f: ours are shown", (double)now); go(SHOW); d.part = 3; }
            return 2;
        }
        if (d.look < 0) {
            if (d.clock < 1000) return 2;
            const float now = (float)(d.h.flips - d.flips) * 1000.f / (float)d.clock; d.clock = 0; d.flips = d.h.flips; ++d.seconds; if (d.seconds == 5 || d.seconds == 30 || d.seconds % 300 == 0) say("after %u s: the game %.1f a second", d.seconds, (double)now);
            d.slow = now < d.usual * .8f ? d.slow + 1 : 0; if (d.slow >= 2 && d.again < 9 && like_60(now, 1, own())) { d.slow = -20; return doubt(now); }
            if (d.again && !d.h.twice && d.screen == 1 && now > 68.f && counts_as(1)) { go(SHOW); d.part = 3; return 1; }
            return 2;
        }
        if (d.look) {                               /* what the chip needs for it is asked now and then: no need to take it away to see that */
            if (!d.h.run) { if (d.h.give_said) not_taken(); else over("the game has no room for our commands", (long)d.h.full); return 1; }
            if (!d.asked && d.clock < (d.seconds < 5 ? 1000 : 10000)) return 2;
            if (!door(DOOR_GET, d.h.block + FRAMES_CLOCK, NULL, 16, 0, 0)) return 1;
            uint64_t two[2]; memcpy(two, came, 16); const float cost = two[1] > two[0] ? (float)(two[1] - two[0]) / 1e5f : 0.f, now = (float)(d.h.flips - d.flips) * 1000.f / (float)(d.clock ? d.clock : 1);
            ++d.seconds; if (d.seconds == 1 || d.seconds == 5 || d.seconds % 30 == 0) say("%s costs %.2f ms; the game makes %.1f a second, %u left out", d.look == ALONE ? "the panel" : "the old screen", (double)cost, (double)now, d.h.late);
            d.clock = 0; d.flips = d.h.flips; d.slow = cost > 5.f ? d.slow + 1 : 0; if (d.slow >= 3) { over("it costs this game too much", (long)cost); return 1; }
            return 2;
        }
        if (d.state == WATCH && d.h.wish != d.wish && d.three && !(d.h.twice == 2 && d.h.wish == 2)) { go(THIRDS); return 1; }       /* (one of ours again first: with two its pace could not be kept) */
        if (d.state == WATCH && d.h.wish != d.wish) { go(SHOW); d.part = 3; d.probe = d.h.wish < 1 ? d.h.old && d.screen == 1 ? 5 : 1 : 0; return 1; }       /* (another pace, for a menu or a film) */
        if (d.tune && d.state == WATCH) {                               /* the moment ours are of, in each of the lists of commands */
            const uint32_t programs = d.h.count & 1 ? d.h.count * 2 : d.h.count; if ((uint32_t)d.tune <= programs) { if (door(DOOR_PUT, d.frames.when[d.tune - 1], &d.time, sizeof(d.time), 0, 0)) ++d.tune; return 1; }
            d.tune = 0;
        }
        if (d.probe >= 5) {                         /* a PS4 game on 60 Hz: with ours in between it cannot make more than 30. For half a second they stay away: can it? */
            if (d.probe == 5) { pairs(0); d.probe = 6; d.clock = 0; d.flips = d.h.flips; return 2; }
            if (d.clock < 500) return 1;
            const float now = (float)(d.h.flips - d.flips) * 1000.f / (float)d.clock; d.probe = 0; d.clock = 0; d.flips = d.h.flips;
            if (now > 40.f) { say("the game makes %.1f now", (double)now); d.usual = now; d.soon = 0; go(SHOW); d.part = 0; } else pairs(1);
            return 2;
        }
        if (d.probe) {                              /* it made 30 when we looked, and with a picture for every fourth refresh it cannot make more: can it now? */
            if (d.probe == 1) { if (!door(DOOR_CALL, d.h.fn_rate, NULL, 0, d.h.handle, 0)) return 1; d.probe = 2; d.clock = 0; d.flips = d.h.flips; return 2; }
            if (d.probe == 2) { if (d.clock < 400) return 1; const float now = (float)(d.h.flips - d.flips) * 1000.f / (float)d.clock; if (now > 40.f) { say("the game makes %.1f now", (double)now); d.usual = now; d.pace = 0; d.probe = 0; d.clock = 0; d.flips = d.h.flips; return 2; } d.probe = 3; }
            if (!door(DOOR_CALL, d.h.fn_rate, NULL, 0, d.h.handle, d.pace)) return 1;
            d.probe = 0; d.clock = 0; d.flips = d.h.flips; return 2;
        }
        if (d.state == ASIDE && !d.part) { if (door(DOOR_CALL, d.h.fn_rate, NULL, 0, d.h.handle, own())) { d.free = 0; d.part = 1; d.clock = 0; d.flips = d.h.flips; } return 1; }
        const unsigned long_enough = d.state == ASIDE ? 3000 : 1000; if (d.clock < long_enough) return d.state == ASIDE ? 1 : 2;
        const float now = (float)(d.h.flips - d.flips) * 1000.f / (float)d.clock; d.clock = 0; d.flips = d.h.flips;
        if (d.state == ASIDE) {                     /* is it us, or the game itself? */
            if (d.again == 2 && d.gauge_at < 75 && like_60(now, 1, own()) && counts_as(0)) { go(ASIDE); d.strikes = 0; d.sum[0][0] = 1000.f; return 1; }       /* (without ours too: so it is not us) */
            if (now > d.sum[0][0] * 1.15f && ++d.strikes >= 3) { say("%.1f a second with it, %.1f without", (double)d.sum[0][0], (double)now);
                /* a heavy place, or a heavy game? It is tried again after a while, later each time; after three short tries in a row it is the game */
                const unsigned ran = d.seconds - d.since; d.brief = ran < 25 ? d.brief + 1 : 0; d.rests = ran >= 60 ? 1 : d.rests + 1; if (d.brief >= 3) { over("it costs this game too much", (long)now); return 1; }
                d.usual = now; say("it costs the game too much here: its own pictures for %u s, then ours again", 15u << (d.rests < 5 ? d.rests - 1 : 4)); go(REST); return 1; }
            if (now > 5.f) d.usual = now;
            go(SHOW); d.part = d.screen == 1 ? 0 : 3; return 1;
        }
        ++d.seconds; if (d.seconds == 5 || d.seconds == 30 || d.seconds % 300 == 0) say("after %u s: the game %.1f a second, %u shown, %u left out, %u lists of our own", d.seconds, (double)now, d.h.shown, d.h.late, d.h.mine);
        if (d.seconds >= 5 && !d.learned) d.learned = 1;
        if (d.h.missed) { over("the game's list of commands did not come as it was seen to", (long)d.h.mine); return 1; }
        if (!d.h.run) { if (d.h.give_said) not_taken(); else over("the game has no room for our commands", (long)d.h.full); return 1; }
        d.crawls = d.h.old && now < SLOWEST - 2.f ? d.crawls + 1 : 0; if (d.crawls >= 3) { d.crawls = 0; d.usual = now; say("the game makes only %.1f now: its own pictures until it makes more", (double)now); d.fg = 0; go(SHOW); d.part = 3; return 1; }
        if (d.h.old && d.screen == 1 && now > 40.f) { d.usual = now; d.soon = 0; go(SHOW); d.part = 0; return 1; }      /* (then ours have no place) */
        if (d.h.old && d.screen == 1 && d.wish < 1) { if (!d.soon) d.soon = 10; if (++d.waits >= d.soon) { d.probe = 5; d.waits = 0; d.soon = d.soon < 60 ? d.soon * 2 : 120; } }
        else if (d.pace == 1 && d.wish < 1) { if (!d.soon) d.soon = 5; if (++d.waits >= d.soon) { d.probe = 1; d.waits = 0; d.soon = d.soon < 15 ? d.soon * 2 : 30; } }
        d.no_room = (float)(d.h.few - d.few) > now / 2.f ? d.no_room + 1 : 0; d.few = d.h.few; if (d.no_room >= 5) { over("the game's list of commands has too little room for ours: words free", (long)d.h.left); return 1; }
        d.fast = now > d.usual * 1.25f && now > 66.f ? d.fast + 1 : 0; if (d.fast >= 2) { over("the game runs too fast with it", (long)now); return 1; }
        /* 40 a second fits three times into 120. Now and then one of ours is taken away again, to see whether the game can do more by now */
        if (d.h.each == 2 && d.h.twice && d.screen == 2) {
            const int asks = d.h.twice == 2 && d.wish == 2;       /* (it asks for 40 itself: nothing to find out) */
            d.even = asks ? d.three ? 0 : 3 : d.three ? now < 34.f ? d.even + 1 : 0 : !d.pace && now >= 36.f && now <= 46.f ? d.even + 1 : 0; ++d.held; if (!d.hold) d.hold = 30;
            const int look = d.three && !asks && d.held >= d.hold, enough = d.quick && !d.three && d.held <= 5 ? 1 : 3; if (look) d.quick = 1; if (!d.three && d.held > 10) d.hold = 30; if (look) d.hold = d.hold < 120 ? 240 : 960;     /* (seen as a short change of pace, so seldom) */
            if (d.even >= enough || look) { d.usual = now; go(THIRDS); return 1; }
        }
        /* it fell to 30 by itself: only the pace changes, and it is soon seen whether it can do more again */
        if (!d.three && !d.pace && d.h.twice && d.wish < 1 && d.usual >= 40.f && now > 27.f && now < 32.f && d.again < 9 && d.gauge_at >= 75) { if (d.seconds < 300) say("the game makes %.1f of %.1f now: its pictures stay 2 refreshes", (double)now, (double)d.usual); d.usual = now; d.soon = 2; d.waits = 0; go(SHOW); d.part = 3; return 1; }
        { const float t = moment(now); if (t - d.time > .02f || d.time - t > .02f) { d.time = t; d.tune = 1; } }
        d.slow = now < d.usual * .8f ? d.slow + 1 : 0; if (d.slow == 2 && like_60(now, d.three ? 3 : 2, d.pace) && d.again < 2) return doubt(now);
        if (d.slow >= 3) { d.sum[0][0] = now; run(0); go(ASIDE); }
        return 2; }
    default:
        if (d.ending) { if (door(DOOR_CALL, d.h.fn_rate, NULL, 0, d.h.handle, own())) d.ending = 0; else return d.age > 10000 ? 0 : 1; }
        if ((d.h.old && !(d.h.want & OLD_SCREEN)) || d.look < 0 || !d.h.fn_configure || !d.h.fn_rate || !d.h.sets) return 0;
        d.look = -1; d.panel = d.panel_busy = 0; d.three = 0; d.seconds = 0; d.sets = d.h.sets; say("only the screen of 120 Hz from now on"); go(ONLY); return 1;      /* a screen of 120 Hz it gets all the same */
    }
}
/* the game has shown nothing yet, for 15 looks or more */
int director_dark(void) { return (d.state == BITS || (d.state == LAYOUT && !d.look)) && d.tries >= 15; }
int director_poor(void) { return d.poor; }
