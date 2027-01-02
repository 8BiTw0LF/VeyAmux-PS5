/* See hook.h. The first half runs inside the game, on its own threads: it is copied there as it is, so it may use nothing outside
 * itself (no text, no tables, no calls the compiler makes up; the builds check). The game's code can be run but not read. The second
 * half puts it there. */
#include <signal.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#ifndef __linux__
#include <sys/sysctl.h>
#include <sys/user.h>
#include <sys/proc.h>
#endif
#include <ps5/kernel.h>
#include "hook.h"
#include "careful.h"
#include "raw.h"

#define THERE __attribute__((section("vey_hook"), noinline, used))
extern const unsigned char __start_vey_hook[], __stop_vey_hook[];
#define NONE 255u                                   /* struct hook's last: no picture before this one */
#define PLACEHOLDER 0x5a48594556484f5aull           /* replaced by the address of struct hook */
static inline __attribute__((always_inline)) struct hook *ours(void) { uint64_t p; __asm__ volatile("movabsq %1, %0" : "=r"(p) : "i"(PLACEHOLDER)); return (struct hook *)p; }

typedef uint64_t (*submit_fn)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
typedef uint64_t (*workload_fn)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
typedef uint64_t (*flip_fn)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
typedef uint64_t (*register_fn)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
typedef int64_t (*size_fn)(void);
typedef int32_t (*free_fn)(int64_t, int64_t, uint64_t, int64_t *, uint64_t *);
typedef int32_t (*take_fn)(int64_t, int64_t, uint64_t, uint64_t, int32_t, int64_t *);
typedef int32_t (*flex_fn)(void **, uint64_t, int32_t, int32_t); typedef int32_t (*map_fn)(void **, uint64_t, int32_t, int32_t, int64_t, uint64_t);
typedef int32_t (*output_fn)(int32_t, uint32_t, const void *, const void *, const void *);
typedef int32_t (*rate_fn)(int32_t, int32_t);
struct commands { uint32_t *bottom, *top, *up, *down; };       /* the head of the game's list of commands: it grows from up towards down */
typedef uint32_t *(*room_fn)(struct commands *, uint32_t);

static inline __attribute__((always_inline)) void fresh(volatile const void *at, uint32_t size) {    /* what the processor has of it goes to memory, or is forgotten */
    __asm__ volatile("mfence" ::: "memory");
    for (uint64_t p = (uint64_t)at & ~63ull; p < (uint64_t)at + size; p += 64) __asm__ volatile("clflush (%0)" :: "r"(p) : "memory");
    __asm__ volatile("mfence" ::: "memory");
}

static inline __attribute__((always_inline)) void answer(struct door *d) {
    volatile unsigned char *const there = (volatile unsigned char *)d->at; const uint32_t n = d->size;
    if (d->kind == DOOR_CALL) d->said = ((flip_fn)d->at)(d->value[0], d->value[1], d->value[2], d->value[3], d->value[4], 0);
    else if (d->kind == DOOR_SUM) { fresh(there, n); d->said = door_sum((const volatile uint32_t *)there, n); }
    else if (n <= HOOK_CHUNK) {
        if (d->kind == DOOR_GET) { fresh(there, n); for (uint32_t i = 0; i < n; ++i) d->bytes[i] = there[i]; }
        if (d->kind == DOOR_PUT) { for (uint32_t i = 0; i < n; ++i) there[i] = d->bytes[i]; fresh(there, n); }
    }
    __asm__ volatile("" ::: "memory"); d->answered = d->ask;
}

THERE static void hook_door(struct door *d) { answer(d); }

/* our commands in front of the picture in the game's buffer `now`; how many of ours are to be shown before it */
THERE static int hook_work(struct hook *s, struct commands *to, uint32_t now) {
    const uint32_t count = s->count; const int pair = s->crt ? s->run == 2 : s->last == (now ? now : count) - 1, odd = !s->crt && count & 1; const uint32_t half = pair ? s->half ^ 1 : 0; struct frames_run *const p = &s->program[odd && half ? now + count : now]; volatile uint32_t *const done = (volatile uint32_t *)(s->block + FRAMES_DONE);
    const int both = pair && !s->crt && s->three && s->each == 2;
    const uint32_t n = both ? p->words_more : pair ? p->words_all : p->words_first, marks = both ? p->marks_more : pair ? p->marks_all : p->marks_first, from = s->value;
    s->last = NONE; fresh(done, 4);
    if ((int32_t)(from - *done) > (int32_t)(p->raise * (s->crt ? 8 : 3))) { ++s->late; return 0; }
    if (to->bottom > to->up || to->up > to->down) { ++s->full; s->run = 0; return 0; }
    s->left = (uint32_t)(to->down - to->up); const int grows = s->left < 64 || s->grows; if (s->left < n + 64 && !grows) { ++s->few; return 0; }
    uint32_t *const at = ((room_fn)s->fn_room)(to, n); const int64_t got = at ? to->up - at : 0;
    if (got != n && got != (int64_t)n + 1) { ++s->full; s->run = 0; return 0; }      /* (what it gave stays: it does nothing) */
    const volatile uint32_t *const words = (const volatile uint32_t *)p->words, *const mark = (const volatile uint32_t *)p->marks; volatile uint32_t *const out = at;
    for (uint32_t i = 0; i < n; ++i) out[i] = words[i];
    if (got != n) out[n] = 0xffff1000u;             /* one word that does nothing */
    for (uint32_t i = 0; i < marks; ++i) out[mark[i] & 0xffff] = from + (mark[i] >> 16);
    if (s->left < 64) s->grows = 1;
    s->value = from + p->raise; s->last = now; s->half = half; ++s->made;
    return pair + both;
}

/* the first that waits is done with; our own list, if it has one, is on its way: by the call the game sends its own with */
THERE static void send_mine(struct hook *s, uint32_t k, uint64_t d, uint64_t e, uint64_t f) {
    volatile uint64_t at[3]; volatile uint32_t words[2]; const uint32_t i = s->gone++ & 3; words[0] = (uint32_t)s->queue[i].words; if (!words[0]) return;
    at[0] = s->queue[i].at; at[1] = words[0]; at[2] = 0; words[1] = 0; ++s->mine;
    if (k) ((flip_fn)s->fn_sent[1])((uint64_t)at, (uint64_t)words, 1, d, e, f); else ((flip_fn)s->fn_sent[0])((uint64_t)at, 0, 0, d, e, f);
}
THERE static uint64_t hook_flip(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    struct hook *const s = ours(); struct commands *const theirs = (struct commands *)a; volatile uint64_t list[8]; uint64_t packet = 0;
    s->index = (uint32_t)c; s->mode = (uint32_t)d; ++s->flips;
    if (s->door.ask != s->door.answered) hook_door(&s->door);
    if (s->watch && !(s->flips & 127) && s->fn_size && s->fn_free) { int64_t at = 0; uint64_t most = 0; if (!((free_fn)s->fn_free)(0, ((size_fn)s->fn_size)(), 0x20000, &at, &most)) s->free_now = most; }
    if (s->fn_book) ((void (*)(struct hook *))s->fn_book)(s);
    if (s->gauge) { volatile uint64_t about[32]; if ((int32_t)((flip_fn)s->fn_look)(b, (uint64_t)about, 0, 0, 0, 0) >= 0) { const uint32_t k = s->seen_at & 31; s->seen[k][0] = (uint32_t)about[0]; s->seen[k][1] = (uint32_t)about[1]; ++s->seen_at; } }
    if (s->laid - s->gone == 4) { if (s->queue[s->gone & 3].words) { ++s->missed; s->own = 0; } s->row = 0; send_mine(s, s->by, 0, 0, 0); }       /* (the list never came; the picture has to, all the same) */
    const uint32_t run = s->run, now = (uint32_t)c - s->start;
    if (run && s->first && now < s->count) {
        if (s->own && (s->written || s->row >= HOOK_OWN_ROW) && !s->grows && theirs->bottom <= theirs->up && theirs->up <= theirs->down && theirs->down - theirs->up >= 80 && theirs->down - theirs->up < s->program[now].words_more + 64 + 1 && (packet = (uint64_t)((room_fn)s->fn_room)(theirs, 8))) {
            if ((uint64_t)theirs->up == packet + 36) theirs->up[-1] = 0xffff1000u;      /* (one more than was asked for) */
            const uint64_t at = s->own_at + (uint64_t)(s->written & 3) * s->own_room; list[0] = list[2] = at; list[1] = list[3] = at + s->own_room; list[4] = list[5] = list[6] = list[7] = 0; a = (uint64_t)list;
        }
        const int more = hook_work(s, (struct commands *)a, now); if (more && run == 2) { if (s->crt) { if (s->tight) c = s->first + now; } else { const uint32_t at = s->loan ? s->start + (now + 1) % s->count : s->first + (s->turns ? s->half : now); s->of[s->half & 1] = now; ++s->shown; ((flip_fn)s->fn_flip)(a, b, at, d, e, f); if (more == 2) { ++s->shown; ((flip_fn)s->fn_flip)(a, b, at + s->ours, d, e, f); } } }
    } else s->last = NONE;     /* (ours carries the same mark: the game's buffer before this one is free from then on, and many a game waits to be told that before it goes on) */
    const uint64_t said = ((flip_fn)s->fn_flip)(a, b, c, d, e, f);
    if (s->fn_sent[0] || s->fn_sent[1]) {
        const uint32_t i = s->laid & 3; s->queue[i].turn = packet ? packet : (uint64_t)theirs->up - 4; s->queue[i].words = 0;
        if (packet) { fresh((const void *)list[0], (uint32_t)(list[2] - list[0])); s->queue[i].at = list[0]; s->queue[i].words = (list[2] - list[0]) / 4; ++s->written; }
        ++s->laid; if (packet) return packet;
    }
    return said;
}
/* the game's commands on their way to the chip: is a list with a change of picture among them, one that waits? How far the queue is done with then */
THERE static uint32_t found(struct hook *s, uint32_t k, uint64_t a, uint64_t b, uint64_t c) {
    const volatile uint64_t *const lists = (const volatile uint64_t *)a; const volatile uint32_t *const words = (const volatile uint32_t *)b; uint32_t to = s->gone; const uint32_t many = k ? (uint32_t)c : 1;     /* one: { where, words }; several: where, words, how many */
    if (!a || (k && (b <= 0xffffffffull || !c || c > 64))) return to;
    for (uint32_t w = to; w != s->laid; ++w) {
        int here = 0; for (uint32_t i = 0; i < many; ++i) here |= s->queue[w & 3].turn - lists[i] < (uint64_t)(k ? words[i] : (uint32_t)lists[1]) * 4;
        if (here) { ++s->found; ++s->row; s->by = k; to = w + 1; } else ++s->between;
    }
    return to;
}
static inline __attribute__((always_inline)) uint64_t sent(uint32_t k, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    struct hook *const s = ours(); ++s->sent[k]; if (k < 2) { s->with[k][0] = a; s->with[k][1] = b; s->with[k][2] = c; s->with[k][3] = d; }
    const uint32_t to = k < 2 ? found(s, k, a, b, c) : 0; const uint64_t said = ((flip_fn)s->fn_sent[k])(a, b, c, d, e, f);
    if (k < 2) while ((int32_t)(to - s->gone) > 0) send_mine(s, k, d, e, f);       /* ours goes right behind it */
    return said;
}
THERE static uint64_t sent_list(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) { return sent(0, a, b, c, d, e, f); }
THERE static uint64_t sent_lists(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) { return sent(1, a, b, c, d, e, f); }
THERE static uint64_t sent_buffer(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) { return sent(2, a, b, c, d, e, f); }
THERE static uint64_t sent_buffers(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) { return sent(3, a, b, c, d, e, f); }

/* are these pictures of the kind it can work on? BLOCK_TAKEN: yes */
THERE static uint32_t hook_kind(const struct hook *s, const volatile uint64_t *all, uint32_t count, const volatile uint64_t *about) {
    const uint32_t width = (uint32_t)(about[1] >> 32), height = (uint32_t)about[2], format = (uint32_t)(about[4] >> 56); uint64_t meta = about[6]; uint32_t tight = 0;
    if ((s->crt ? !count || count > HOOK_BUFFERS : count < 2 || count > 4) || about[0] >> 32 || width < 1280 || width > 3840 || height < 720 || height > 2160 || (format != 0x80 && format != 0x81)) return BLOCK_KIND;
    for (uint32_t i = 0; i < count; ++i) { const uint64_t keys = all[i * 4 + 1]; meta |= keys; tight += keys && !(keys & 255); }
    return !meta || (count <= 4 && s->fn_take && tight == count && (uint32_t)about[6]) ? BLOCK_TAKEN : BLOCK_COMPRESSED;
}
/* the shaders (frames.c) reach one 4 GiB, any up to the 64th */
static inline __attribute__((always_inline)) int reached(uint64_t at, uint32_t size) { return at >> 32 && at >> 32 <= 64 && at >> 32 == (at + size - 1) >> 32; }
/* memory for it, if the game leaves enough. `near` asks for a place where the shaders of a PS4 game reach */
static inline __attribute__((always_inline)) uint32_t take_by(struct hook *s, int32_t type, uint64_t near) {
    int64_t at = 0; void *there = (void *)near;
    if (s->free_said || s->free < s->bytes + (s->only ? s->old ? HOOK_RESERVE_OLD : HOOK_RESERVE_ALONE : s->crt && !s->tight ? HOOK_RESERVE_CRT : HOOK_RESERVE) || (s->early && s->bytes > s->early)) return BLOCK_FEW;
    if (s->early) at = (int64_t)s->early_at;
    else { s->block_said = ((take_fn)s->fn_take)(0, ((size_fn)s->fn_size)(), s->bytes, 0x20000, type, &at); if (s->block_said) return BLOCK_REFUSED; }
    s->block_said = ((map_fn)s->fn_map)(&there, s->bytes, 0x33, 0, at, 0x20000); if (s->block_said || !there) return BLOCK_PLACE;
    const uint32_t before = s->crt ? FRAMES_CRT_BYTES : FRAMES_HEAD, size = s->bytes < FRAMES_CRT_BYTES ? s->bytes : FRAMES_CRT_BYTES; s->far = (uint64_t)there + before;
    if (!reached((uint64_t)there, size)) { /* only its beginning has to be where the shaders reach: the same memory, once more */
        there = (void *)0x200000000ull; s->block_said = ((map_fn)s->fn_map)(&there, size, 0x33, 0, at, 0x20000); if (s->block_said || !reached((uint64_t)there, size)) return BLOCK_PLACE;
    }
    volatile uint64_t *const head = there; for (uint32_t i = 0; i < 64; ++i) head[i] = 0;
    fresh(head, 512); s->block = (uint64_t)there;
    return BLOCK_TAKEN;
}
THERE static uint32_t take(struct hook *s) { return take_by(s, 12, 0); }      /* (once: a game may have little room for code) */
/* the other kind of memory (sceKernelMapFlexibleMemory; the graphics chip may use it too) */
THERE static uint32_t take_flex(struct hook *s) {
    void *there = (void *)0x200000000ull; s->block_said = ((flex_fn)s->fn_flex)(&there, s->bytes + 0x10000ull, 0x33, 0); if (s->block_said || !there) return BLOCK_REFUSED;
    const uint64_t at = ((uint64_t)there + 0xffff) & ~0xffffull; if (!reached(at, FRAMES_CRT_BYTES)) return BLOCK_PLACE;
    volatile uint64_t *const head = (volatile uint64_t *)at; for (uint32_t i = 0; i < 64; ++i) head[i] = 0;
    fresh(head, 512); s->flex = 1; s->block = at; s->far = at + FRAMES_CRT_BYTES; return BLOCK_TAKEN;
}
/* (once: a game may have little room for code) */
THERE static uint32_t picture_of(const volatile uint64_t *about) { return frames_picture((uint32_t)(about[1] >> 32), (uint32_t)about[2]); }
THERE static uint32_t keys_of(const volatile uint64_t *about) { return frames_keys((uint32_t)(about[1] >> 32), (uint32_t)about[2]); }
THERE static uint32_t bytes_of(const volatile uint64_t *about, uint32_t count) { return frames_bytes((uint32_t)(about[1] >> 32), (uint32_t)about[2], count); }
/* the first registration: can this game have it, and is there memory for it? */
THERE static uint32_t hook_take(struct hook *s, const volatile uint64_t *all, uint32_t count, const volatile uint64_t *about) {
    if (!s->fn_take || !s->fn_map || !s->fn_room) return BLOCK_NOT_ASKED;
    const uint32_t kind = hook_kind(s, all, count, about); if (kind != BLOCK_TAKEN) return kind;
    if (s->crt && !about[6]) return !s->free_said && s->free > HOOK_VAST && s->fn_flex ? take_flex(s) : take(s);
    const uint32_t work = s->crt ? FRAMES_CRT_BYTES + count * picture_of(about) : bytes_of(about, count), keys = about[6] ? count * keys_of(about) : 0;
    s->tight = keys != 0; s->bytes = work + keys; s->room = count; s->each = 1; s->turns = 0; uint32_t all_keys = keys, before = work;
    if (!s->crt) { const uint32_t two = bytes_of(about, count * 2); if (!s->book && !s->free_said && s->free >= two + keys * 2ull + HOOK_ROOMY) { s->each = 2; s->bytes = two + keys * 2; before = two; all_keys = keys * 2; }
        else if (count == 3 && !s->free_said && (s->early || s->free < (uint64_t)s->bytes + HOOK_RESERVE)) { s->turns = 1; before = bytes_of(about, 2); all_keys = keys / 3 * 2; s->bytes = before + all_keys; } }
    const uint32_t said = s->other_only ? BLOCK_FEW : take(s);        /* (all of it of the other kind is no way: the screen shows no pictures from there, 0x80290013) */
    if (said != BLOCK_TAKEN && !keys && !s->crt && count > 2 && s->fn_flex && s->fn_left && !((flip_fn)s->fn_left)((uint64_t)&s->left_of, 0, 0, 0, 0, 0)) {       /* (hook.h: loan) */
        s->bytes = bytes_of(about, 0) + FRAMES_CRT_BYTES; s->turns = 0; s->each = 1;
        if (s->left_of >= s->bytes + HOOK_RESERVE_FLEX && take_flex(s) == BLOCK_TAKEN) { s->loan = 1; return BLOCK_TAKEN; }
    }
    if (said != BLOCK_TAKEN || !keys) return said;
    volatile uint64_t *const all_ones = (volatile uint64_t *)(s->far - (s->crt ? FRAMES_CRT_BYTES : FRAMES_HEAD) + before); for (uint32_t i = 0; i < all_keys / 8; ++i) all_ones[i] = ~0ull;
    fresh(all_ones, all_keys); s->keys = (uint64_t)all_ones; return said;
}

/* no frame generation here: then the panel alone, over the game's own pictures. With the other kind of memory there is room to look at them by the chip, too */
THERE static uint32_t hook_alone(struct hook *s, const volatile uint64_t *all, uint32_t count, const volatile uint64_t *about, uint32_t why) {
    if (!s->alone || why == BLOCK_TAKEN || !why || about[6]) return why;
    s->crt = 1; uint32_t said = hook_kind(s, all, count, about);
    if (said == BLOCK_TAKEN) {
        said = BLOCK_FEW; s->only = why; s->tight = s->turns = 0; s->each = 1; s->bytes = FRAMES_CRT_BYTES;
        if (s->fn_flex && s->fn_left && !((flip_fn)s->fn_left)((uint64_t)&s->left_of, 0, 0, 0, 0, 0) && s->left_of >= FRAMES_CRT_BYTES + HOOK_RESERVE_FLEX) said = take_flex(s);
        if (said != BLOCK_TAKEN && !s->other_only) { s->bytes = FRAMES_HEAD; said = take(s); }
        if (said == BLOCK_TAKEN) return said;
    }
    s->crt = s->only = 0; return why;
}

THERE static uint64_t hook_register(uint64_t handle, uint64_t set, uint64_t start, uint64_t buffers, uint64_t count, uint64_t attribute, uint64_t a7, uint64_t a8) {
    struct hook *const s = ours(); const volatile uint64_t *const all = (const volatile uint64_t *)buffers, *const about = (const volatile uint64_t *)attribute; volatile uint64_t list[48]; uint64_t said = 0; int ours_too = 0;
    s->run = 0; s->first = 0; s->last = NONE;
    if (++s->entered == 1 && s->fn_size && s->fn_free) {
        int64_t at = 0; uint64_t most = 0; s->free_said = ((free_fn)s->fn_free)(0, ((size_fn)s->fn_size)(), 0x10000, &at, &most); s->free = s->early ? s->early + HOOK_ROOMY : most;      /* (ours is there already: as much as it holds) */
        if (buffers && attribute) s->block_why = hook_alone(s, all, (uint32_t)count, about, hook_take(s, all, (uint32_t)count, about));
        if (s->fn_offers && s->fn_configure && s->fn_rate) s->offers = ((output_fn)s->fn_offers)((int32_t)handle, 15, 0, 0, 0);       /* (only asked: the screen changes when there is something to show) */
    }
    const int fits = s->block && buffers && attribute && hook_kind(s, all, (uint32_t)count, about) == BLOCK_TAKEN && (s->crt ? s->tight == ((uint32_t)about[6] != 0) && (!s->tight || ((uint32_t)count == s->room && FRAMES_CRT_BYTES + (uint32_t)count * (picture_of(about) + keys_of(about)) <= s->bytes)) : s->loan ? (uint32_t)count == s->room && !(uint32_t)about[6] && bytes_of(about, 0) + FRAMES_CRT_BYTES <= s->bytes : ((uint32_t)count <= s->room && (!s->turns || (uint32_t)count == 3) && bytes_of(about, (s->turns ? 2 : (uint32_t)count) * s->each) <= s->bytes && s->tight == ((uint32_t)about[6] != 0) && (!s->tight || (uint32_t)count == s->room)));
    if (fits && !s->loan && (!s->crt || s->tight)) {      /* with as many of ours behind the game's: its first one's record, at our places */
        const uint32_t n = (uint32_t)count * 4, one = picture_of(about), key = keys_of(about); s->ours = s->turns ? 2 : (uint32_t)count; const uint32_t all_of = (uint32_t)count + (s->crt ? (uint32_t)count : s->ours * s->each); for (uint32_t i = 0; i < all_of * 4; ++i) list[i] = i < n ? all[i] : (i & 3) == 1 ? s->tight ? s->keys + (uint64_t)((i - n) >> 2) * key : 0 : i & 3 ? all[i & 3] : s->far + (uint64_t)((i - n) >> 2) * one;
        said = ((register_fn)s->fn_register)(handle, set, start, (uint64_t)list, all_of, attribute, a7, a8); s->joined = (int32_t)said; ours_too = (int32_t)said >= 0;
    }
    if (!ours_too) said = ((register_fn)s->fn_register)(handle, set, start, buffers, count, attribute, a7, a8);
    s->register_said = (uint32_t)said;
    if ((int32_t)said >= 0 && buffers && attribute) {
        s->count = 0; s->handle = (uint32_t)handle; s->set = (uint32_t)set; s->start = (uint32_t)start;
        for (uint32_t i = 0; i < 7; ++i) s->attribute[i] = about[i];
        s->clear = about[7];
        for (uint32_t i = 0; i < HOOK_BUFFERS; ++i) { const int there = i < (uint32_t)count; s->data[i] = there ? all[i * 4] : 0; s->meta[i] = there ? all[i * 4 + 1] : 0; }
        s->count = (uint32_t)count; if (ours_too) s->first = (uint32_t)start + (uint32_t)count; else if (fits && (s->loan || (s->crt && !s->tight))) s->first = 1; ++s->sets;
    }
    ++s->registers;
    return said;
}

/* The game's pace. While ours are shown it is the director's, which knows this wish; on a screen of 120 Hz the wish was made for 60 */
THERE static uint64_t hook_pace(uint64_t handle, uint64_t wish, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    struct hook *const s = ours(); const int32_t w = (int32_t)wish; s->wish = w;
    if (s->run == 2 && !s->crt) return 0;
    return ((flip_fn)s->fn_pace)(handle, s->twice == 1 && w >= 0 ? (uint64_t)(w ? 3 : 1) : wish, c, d, e, f);
}
/* The game sets up the screen itself: 120 Hz all the same, if the screen has them, with the game's own wishes for the colours */
THERE static uint64_t hook_output(uint64_t handle, uint64_t mode, uint64_t a, uint64_t b, uint64_t c, uint64_t f) {
    struct hook *const s = ours(); ++s->outputs; s->output_mode = (uint32_t)mode;
    if ((uint32_t)mode == 15) { if (s->twice) s->twice = 2; }            /* (it knows of them) */
    else {                                          /* (a screen without them says no, and nothing has changed) */
        const uint64_t said = ((flip_fn)s->fn_output)(handle, 15, a, b, c, f); if ((int32_t)said >= 0) { if (!s->twice) s->twice = 1; return said; }
    }
    return ((flip_fn)s->fn_output)(handle, mode, a, b, c, f);
}
/* What is on the screen, as the game asks: it knows nothing of ours. When one of them is there, the game's own that follows it is; and none of ours is counted, neither
 * among those that wait nor among all that were shown. (after: how many of `waiting` belong to the game) */
static inline __attribute__((always_inline)) uint32_t after(const struct hook *s, uint32_t waiting, int mine) { const uint32_t k = s->three ? 3 : 2; return (waiting + (mine ? 0 : k - 1)) / k; }
THERE static uint64_t hook_status(uint64_t handle, uint64_t to, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    struct hook *const s = ours(); const uint64_t said = ((flip_fn)s->fn_status)(handle, to, c, d, e, f); volatile int32_t *const t = (volatile int32_t *)(to + 48);      /* waiting for the chip, waiting at all, on the screen */
    ++s->looked[0];
    if (s->loan) {                                  /* ours and the game's own go in pairs: an odd number waits while ours is on the screen */
        if ((int32_t)said < 0 || !to || !s->shown) return said;
        const uint32_t w = s->run == 2 ? (uint32_t)t[1] : 0; volatile uint64_t *const all = (volatile uint64_t *)to; if (all[0] + w / 2 >= s->shown) all[0] = all[0] + w / 2 - s->shown;
        if (w & 1) t[2] = (int32_t)(s->start + ((uint32_t)t[2] - s->start + s->count - 2) % s->count);
        if (w) { t[1] = (int32_t)((w + 1) / 2); t[0] = (int32_t)(((uint32_t)t[0] + 1) / 2); }
        return said;
    }
    if ((int32_t)said >= 0 && to && (!s->crt || s->tight) && s->first) {
        const uint32_t n = s->count; uint32_t now = (uint32_t)t[2] - s->first; const int mine = now < (s->crt ? n : s->ours * s->each); if (mine) { if (!s->crt) { now %= s->ours; if (s->turns) now = s->of[now & 1]; } t[2] = (int32_t)(s->start + now); }
        if (!s->crt && s->shown) {
            const uint32_t w = (uint32_t)t[1], own = s->run == 2 ? after(s, w, mine) : w, k = s->three ? 3 : 2, left = s->run == 2 ? w - (w + (mine ? k - 1 : 0)) / k : 0; volatile uint64_t *const all = (volatile uint64_t *)to;      /* left: ours among those that wait */
            if (all[0] + left >= s->shown) all[0] = all[0] + left - s->shown + (uint32_t)mine;
            t[1] = (int32_t)own; if (s->run == 2) t[0] = (int32_t)after(s, (uint32_t)t[0], mine);
        }
    }
    return said;
}
/* how many wait: the same question by another call */
THERE static uint64_t hook_pending(uint64_t handle, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    struct hook *const s = ours(); const uint64_t said = ((flip_fn)s->fn_pending)(handle, b, c, d, e, f); volatile uint64_t about[32]; ++s->looked[1];
    if (s->loan && (int32_t)said > 0 && s->run == 2) return ((uint32_t)said + 1) / 2;
    if ((int32_t)said <= 0 || s->crt || s->run != 2 || !s->first || !s->fn_look || (int32_t)((flip_fn)s->fn_look)(handle, (uint64_t)about, 0, 0, 0, 0) < 0) return said;
    return after(s, (uint32_t)said, ((volatile uint32_t *)about)[14] - s->first < s->ours * s->each);
}

/* graphics memory, as the game asks for it (hook.h: cut) */
#define MORE __attribute__((section("vey_more"), noinline, used))        /* goes along only when it is wanted, behind the rest */
extern const unsigned char __start_vey_more[], __stop_vey_more[];
/* ours first, from the end: what is left behind the line is the game's if it cannot do without */
MORE static void reserve(struct hook *s) {
    if (s->early_asked) return;
    s->early_asked = 1; const int64_t all = ((size_fn)s->fn_memory[0])(); int64_t at = 0;
    if (!s->early || !s->fn_take || all <= (int64_t)s->cut * 4) { s->early = 0; return; }
uint64_t most = 0; ((free_fn)s->fn_free)(0, all, 0x20000, &at, &most); s->early_most = most;     /* the end of the largest piece; what the console calls all is not all there to take */
    const int64_t from = most >= s->early ? (at + (int64_t)(most - s->early)) & ~0x1ffffll : 0; s->early_said = ((take_fn)s->fn_take)(from, from ? from + (int64_t)s->early : all, s->early, 0x20000, 12, &at);
    if (s->early_said && from) s->early_said = ((take_fn)s->fn_take)(0, all, s->early, 0x20000, 12, &at);
    if (s->early_said) s->early = 0; else s->early_at = (uint64_t)at;
}
MORE static uint64_t memory_size_of(void) { struct hook *const s = ours(); reserve(s); const int64_t all = ((size_fn)s->fn_memory[0])(); ++s->asked[0]; return (uint64_t)(all > (int64_t)s->cut * 4 ? all - (int64_t)s->cut : all); }
static inline __attribute__((always_inline)) uint64_t line_of(const struct hook *s) { const int64_t all = ((size_fn)s->fn_memory[0])(); return all > (int64_t)s->cut * 4 ? (uint64_t)all - s->cut : ~0ull >> 1; }
MORE static uint64_t memory_left(uint64_t from, uint64_t to, uint64_t align, uint64_t at, uint64_t size, uint64_t f) {
    struct hook *const s = ours(); reserve(s); const uint64_t line = line_of(s); if ((int64_t)from < (int64_t)line && (int64_t)to > (int64_t)line) { ++s->asked[1]; to = line; }
    return ((flip_fn)s->fn_memory[1])(from, to, align, at, size, f);
}
static inline __attribute__((always_inline)) uint64_t noted(struct hook *s, uint64_t size, uint64_t what, uint64_t said) {      /* (once in each: a game may have little room for code) */
    if (!s->watch) return said;
    const uint32_t large = size >= 16u << 20; if (!(uint32_t)said) { ++s->all_asks[large]; s->all_asked[large] += size; }
    if (large) { const uint32_t i = s->asks++; if (i < HOOK_ASKS) { s->ask_of[i][0] = size; s->ask_of[i][1] = what << 32 | (uint32_t)said; } }
    return said;
}
/* what was given back of the game's pool is put on its own account of it (hook.h: book) */
static inline __attribute__((always_inline)) void enter_it(struct hook *s) {
    uint64_t *const book = (uint64_t *)s->book; const uint64_t used = *(volatile uint64_t *)book, want = s->freed + HOOK_LENT; if (!s->freed) return;
    const int there = s->lent && used >= s->lent; if (there && want == s->lent) return;
    if (!s->lent && (*(volatile unsigned char *)s->book_on != 1 || !used || used > *(volatile uint64_t *)s->book_most || used >= s->book_limit)) return;
    if (!s->lent) s->book_was = used;
    __atomic_fetch_add(book, there ? want - s->lent : want, __ATOMIC_SEQ_CST); s->lent = want; ++s->booked;
}
/* (several of the game's threads may ask for memory at once, and another one shows the pictures: one at a time) */
MORE static void account(struct hook *s) { if (__atomic_exchange_n(&s->giving, 1, __ATOMIC_ACQUIRE)) return; enter_it(s); __atomic_store_n(&s->giving, 0, __ATOMIC_RELEASE); }
/* the game was refused `size` bytes: the end of its own pool makes room for them (hook.h: pool). 1: it may ask again */
static inline __attribute__((always_inline)) int give(struct hook *s, uint64_t size, uint64_t align) {
    const uint64_t page = 0x200000;
    if (!s->pool[1]) {
        volatile uint64_t at[3]; uint64_t from = 0;
        for (uint32_t i = 0; i < 16384; ++i) {
            at[0] = at[1] = at[2] = 0; if ((uint32_t)((flip_fn)s->fn_whose)(from, 1, (uint64_t)at, sizeof(at), 0, 0) || at[1] <= from || at[0] >= at[1]) break;
            if (at[1] - at[0] > s->pool_most) s->pool_most = at[1] - at[0];
            if (at[1] - at[0] == s->book_limit) { s->pool[0] = at[0]; s->pool[1] = at[1]; break; }
            from = at[1];
        }
        if (!s->pool[1]) return 0;
    }
    const uint64_t to = s->pool[1], from = (to - ((size + page - 1) & ~(page - 1))) & ~(align - 1); if (s->freed + (to - from) > HOOK_GIVEN) return 0;
    s->gave_said = (int32_t)((flip_fn)s->fn_release)(from, to - from, 0, 0, 0, 0); if (s->gave_said) return 0;
    s->pool[1] = from; s->freed += to - from; ++s->gave; enter_it(s); return 1;
}
MORE static int give_back(struct hook *s, uint64_t size, uint64_t align) {
    if (!s->book || !s->block || s->flex || !s->fn_release || !s->fn_whose || !size || size > HOOK_GIVEN || align & (align - 1)) return 0;
    while (__atomic_exchange_n(&s->giving, 1, __ATOMIC_ACQUIRE)) __builtin_ia32_pause();
    const int gave = give(s, size, align < 0x200000 ? 0x200000 : align); __atomic_store_n(&s->giving, 0, __ATOMIC_RELEASE); return gave;
}
MORE static uint64_t memory_get(uint64_t from, uint64_t to, uint64_t size, uint64_t align, uint64_t type, uint64_t at) {
    struct hook *const s = ours(); reserve(s); const uint64_t line = line_of(s); uint64_t said = 1;
    if ((int64_t)from < (int64_t)line && (int64_t)to > (int64_t)line && size <= line - from) { ++s->asked[1]; said = ((flip_fn)s->fn_memory[2])(from, line, size, align, type, at); if ((uint32_t)said) { s->wish_of[s->asked[2] & 3] = size; ++s->asked[2]; } }
    if ((uint32_t)said) said = ((flip_fn)s->fn_memory[2])(from, to, size, align, type, at);
    if ((uint32_t)said && give_back(s, size, align)) said = ((flip_fn)s->fn_memory[2])(from, to, size, align, type, at);
    return noted(s, size, type, said);
}
MORE static uint64_t memory_main(uint64_t size, uint64_t align, uint64_t type, uint64_t at, uint64_t e, uint64_t f) {
    struct hook *const s = ours(); reserve(s); const uint64_t line = line_of(s); uint64_t said = 1;
    if (s->fn_take && size <= line && line != ~0ull >> 1) { ++s->asked[1]; said = ((flip_fn)s->fn_take)(0, line, size, align, type, at); if ((uint32_t)said) { s->wish_of[s->asked[2] & 3] = size; ++s->asked[2]; } }
    if ((uint32_t)said) said = ((flip_fn)s->fn_memory[3])(size, align, type, at, e, f);
    if ((uint32_t)said && give_back(s, size, align)) said = ((flip_fn)s->fn_memory[3])(size, align, type, at, e, f);
    return noted(s, size, type | 0x100, said);
}

/* ---- a PS4 game (hook.h) */
#define OLD __attribute__((section("vey_old"), noinline, used))
extern const unsigned char __start_vey_old[], __stop_vey_old[];
struct lists { uint64_t at[33], constants[33]; uint32_t size[33], constant_size[33]; };        /* what is given to the console instead of the game's own lists */

/* Where the console's own place begins in a list of `n` words: a command that does nothing, 32 to 128 words long, marked 687507xx, which the console turns into
 * the change of picture. Behind it only settings may follow. Most often it is the last 64 words. n: there is none */
OLD static uint32_t old_place(const volatile uint32_t *w, uint32_t n) {
    const uint32_t least = n > 512 ? n - 512 : 0;
    for (uint32_t at = n >= 64 ? n - 64 : 0, first = 1; n >= 32; first = 0) {
        const uint32_t h = w[at], size = (h >> 16 & 0x3fff) + 2;
        if ((h & 0xc000ff00u) == 0xc0001000u && size >= 32 && size <= 128 && at + size <= n && w[at + 1] >> 8 == 0x687507) {
            uint32_t p = at + size; while (p < n) {
                const uint32_t k = w[p], op = k >> 8 & 0xff; if (k >> 30 == 2) { ++p; continue; }
                if (k >> 30 != 3 || !(op == 0x10 || op == 0x28 || op == 0x2a || op == 0x2f || op == 0x69 || op == 0x76 || op == 0x79)) break;
                p += op == 0x10 && (k >> 16 & 0x3fff) == 0x3fff ? 1 : (k >> 16 & 0x3fff) + 2;
            }
            if (p == n) return at;
        }
        if (first) { at = n - 32; continue; }
        if (at == least) break;
        --at;
    }
    return n;
}
/* Ours go in front of the change of picture, as one more list. The new number of lists, 0: the game's own go as they are; *to: which picture is shown. With frame generation there are two changes of
 * picture for one of the game's: *more words at *then are a list of its own for the second one, which is to show the game's (*second) */
struct shown { uint64_t then; uint32_t more, to, second, done; };        /* done: the counter when the chip has done all of it */
OLD static uint32_t old_work(struct hook *s, struct lists *l, struct shown *show, uint32_t count, const volatile uint64_t *at, const volatile uint32_t *size, const volatile uint64_t *constants, const volatile uint32_t *constant_size, uint32_t now) {
    const uint32_t all = s->count; const int beside = !count && s->lane > 0; const int fg = !s->crt && (s->fg || s->run == 1), pair = fg && s->last == (now ? now : all) - 1, odd = !s->crt && all & 1; const uint32_t half = pair ? s->half ^ 1 : 0; const struct frames_run *const p = &s->program[!s->crt && !fg ? frames_old_alone(all) + now : odd && half ? now + all : now];
    volatile uint32_t *const done = (volatile uint32_t *)(s->block + FRAMES_DONE); const int whole = s->crt ? s->run == 2 : pair; const uint32_t n = whole ? p->words_all : p->words_first, marks = whole ? p->marks_all : p->marks_first, from = s->value;
    s->last = NONE; if (!n) return 0;
    fresh(done, 4); if ((int32_t)(from - *done) > (int32_t)(p->raise * (s->crt ? 6 : 3))) { ++s->late; return 0; }
    const uint32_t last = count ? count - 1 : 0, words = count ? size[last] / 4 : 0; const volatile uint32_t *const w = count ? (const volatile uint32_t *)at[last] : 0; const uint32_t place = count ? old_place(w, words) : 0, rest = words - place;      /* (no lists: the game asks for its picture itself, and so do we) */
    if (count && (place == words || (!place && constants && constant_size && constants[last] && constant_size[last]))) { ++s->odd; return 0; }
    const uint32_t two = pair && s->run == 2, second = (n + rest + 15) & ~15u; if ((two ? second + rest : n + rest) * 4 > FRAMES_ROOM_BYTES) { ++s->full; s->run = 0; return 0; }
    volatile uint32_t *const out = (volatile uint32_t *)(s->block + FRAMES_RING + (uint64_t)((beside ? s->rung : s->made) & 7) * FRAMES_ROOM_BYTES); const volatile uint32_t *const from_us = (const volatile uint32_t *)p->words, *const mark = (const volatile uint32_t *)p->marks;
    for (uint32_t i = 0; i < n; ++i) out[i] = from_us[i];
    for (uint32_t i = 0; i < marks; ++i) out[mark[i] & 0xffff] = from + (mark[i] >> 16);
    for (uint32_t i = 0; i < rest; ++i) { const uint32_t v = w[place + i]; out[n + i] = v; if (two) out[second + i] = v; }
    if (beside) { out[n] = n + 1 == FRAMES_ROOM_BYTES / 4 ? 0x80000000u : 0xc0001000u | (FRAMES_ROOM_BYTES / 4 - n - 2) << 16; fresh(out, n * 4 + 4); }      /* (nothing, to the end of the room) */
    else fresh(out, (two ? second + rest : n + rest) * 4);
    volatile struct lists *const to = l; for (uint32_t i = 0; i < count; ++i) { to->at[i] = at[i]; to->size[i] = size[i]; to->constants[i] = constants ? constants[i] : 0; to->constant_size[i] = constant_size ? constant_size[i] : 0; }
    const uint32_t ours_at = place ? count : last; if (place) to->size[last] = place * 4;
    to->at[ours_at] = (uint64_t)out; to->size[ours_at] = (n + rest) * 4; to->constants[ours_at] = 0; to->constant_size[ours_at] = 0;
    show->done = from + (marks ? mark[marks - 1] >> 16 : 0); s->value = from + p->raise; ++s->made; if (fg) { s->last = now; s->half = half; }
    if (s->crt) s->shown += whole;
    else if (s->run == 2) { const uint32_t own = s->large ? s->first + all + now : s->start + now; if (two) { show->to = s->first + now; show->second = own; show->then = (uint64_t)(out + second); show->more = count ? rest * 4 : 1; ++s->shown; } else show->to = own; }
    return ours_at + 1;
}
/* The game is not told by its own buffers how far the screen is when others are shown in their place, so it is held here instead: no more wait than would without us */
OLD static void old_hold(struct hook *s) {
    if (!s->fn_look || !s->fn_sleep) return;
    for (uint32_t i = 0; i < 80; ++i) { volatile uint64_t about[32]; if ((int32_t)((flip_fn)s->fn_look)(s->handle, (uint64_t)about, 0, 0, 0, 0) < 0 || ((volatile uint32_t *)about)[13] <= (s->fg ? 2u : 1u)) return; ++s->slept; ((flip_fn)s->fn_sleep)(500, 0, 0, 0, 0, 0); }
}
/* 30 or 20 a second on a screen of 120 Hz, while only the game's own pictures are shown. By the clock: with a variable refresh rate a refresh lasts as long as it is waited for (8 to 21 ms) */
OLD static void old_slow(struct hook *s) {
    if (s->twice != 1 || s->wish < 1 || s->wish > 3 || (s->run == 2 && s->fg) || !s->fn_time || !s->fn_sleep) { s->held_at = 0; return; }
    const uint64_t need = ((uint64_t)s->wish + 1) * 1000000 / 60; uint64_t now = 0;
    for (uint32_t i = 0; i < 160; ++i) { now = ((flip_fn)s->fn_time)(0, 0, 0, 0, 0, 0); if (!s->held_at || now - s->held_at >= need) break; ++s->slept; const uint64_t rest = need - (now - s->held_at); ((flip_fn)s->fn_sleep)(rest < 500 ? rest : 500, 0, 0, 0, 0, 0); }
    s->held_at = s->held_at && now - s->held_at < need + 8000 ? s->held_at + need : now;
}
/* a queue for ours alone (hook.h: fn_queue). A game takes the first ones, if it has any */
OLD static void old_queue(struct hook *s) {
    if (!s->fn_queue || !s->fn_ring) return;
    s->lane = -1;
    for (uint32_t pipe = 7; pipe-- && s->lane < 0;) { s->lane_said = (int32_t)((flip_fn)s->fn_queue)(pipe, 7, s->block + FRAMES_RING, FRAMES_ROOM_BYTES * 2, s->block + FRAMES_READ, 0); if (s->lane_said > 0) s->lane = s->lane_said; }
}
OLD static uint32_t old_picture(struct hook *s, struct lists *l, struct shown *show, uint32_t way, uint32_t count, const volatile uint64_t *at, const volatile uint32_t *size, const volatile uint64_t *constants, const volatile uint32_t *constant_size, uint32_t index, uint32_t mode) {
    const int whole = count && count <= 32 && at && size && at[count - 1] && size[count - 1] <= 0x3ffffc;
    s->index = index; s->mode = mode; ++s->ways[way]; ++s->flips; show->more = 0; show->to = index;
    if (s->door.ask != s->door.answered) answer(&s->door);
    old_slow(s);
    if (!(s->flips & 63) && whole) {                /* (now and then, for the log) */
        const uint32_t n = size[count - 1] / 4; const volatile uint32_t *const w = (const volatile uint32_t *)at[count - 1]; const uint32_t place = old_place(w, n); s->lists = count; s->words = n; s->place = n - place;
        for (uint32_t i = 0; i < 4; ++i) { s->ends[i] = n >= 64 ? w[(place < n ? place : n - 64) + i] : 0; s->ends[4 + i] = n >= 64 ? w[n - 4 + i] : 0; }
    }
    if (s->gauge) { volatile uint64_t about[32]; if ((int32_t)((flip_fn)s->fn_look)(s->handle, (uint64_t)about, 0, 0, 0, 0) >= 0) { const uint32_t k = s->seen_at & 31; s->seen[k][0] = (uint32_t)about[0]; s->seen[k][1] = (uint32_t)about[1]; ++s->seen_at; } }      /* as in hook_flip */
    const uint32_t now = index - s->start; if (way == 2 && !s->lane && s->block && s->ways[2] > 60) old_queue(s);
    if (!s->run || !s->first || now >= s->count || now >= HOOK_BUFFERS) { s->last = NONE; return 0; }
    if (way == 2 ? !s->fn_sleep || (s->lane <= 0 && !s->fn_give) : !whole || s->lane > 0) { ++s->odd; s->last = NONE; return 0; }
    if ((s->large || s->fg) && s->run == 2) old_hold(s);
    return old_work(s, l, show, count, at, size, constants, constant_size, now);
}
OLD static uint64_t old_submit(uint64_t count, uint64_t at, uint64_t size, uint64_t constants, uint64_t constant_size, uint64_t handle, uint64_t index, uint64_t mode, uint64_t arg) {
    struct hook *const s = ours(); struct lists l; struct shown show; const uint32_t n = old_picture(s, &l, &show, 0, (uint32_t)count, (const volatile uint64_t *)at, (const volatile uint32_t *)size, (const volatile uint64_t *)constants, (const volatile uint32_t *)constant_size, (uint32_t)index, (uint32_t)mode);
    if (!n) return ((submit_fn)s->fn_submit)(count, at, size, constants, constant_size, handle, index, mode, arg);
    const uint64_t said = ((submit_fn)s->fn_submit)(n, (uint64_t)l.at, (uint64_t)l.size, constants ? (uint64_t)l.constants : 0, constant_size ? (uint64_t)l.constant_size : 0, handle, show.to, mode, arg);
    return show.more ? ((submit_fn)s->fn_submit)(1, (uint64_t)&show.then, (uint64_t)&show.more, 0, 0, handle, show.second, mode, arg) : said;
}
OLD static uint64_t old_workload(uint64_t work, uint64_t count, uint64_t at, uint64_t size, uint64_t constants, uint64_t constant_size, uint64_t handle, uint64_t index, uint64_t mode, uint64_t arg) {
    struct hook *const s = ours(); struct lists l; struct shown show; const uint32_t n = old_picture(s, &l, &show, 1, (uint32_t)count, (const volatile uint64_t *)at, (const volatile uint32_t *)size, (const volatile uint64_t *)constants, (const volatile uint32_t *)constant_size, (uint32_t)index, (uint32_t)mode);
    if (!n) return ((workload_fn)s->fn_workload)(work, count, at, size, constants, constant_size, handle, index, mode, arg);
    const uint64_t said = ((workload_fn)s->fn_workload)(work, n, (uint64_t)l.at, (uint64_t)l.size, constants ? (uint64_t)l.constants : 0, constant_size ? (uint64_t)l.constant_size : 0, handle, show.to, mode, arg);
    return show.more ? ((workload_fn)s->fn_workload)(work, 1, (uint64_t)&show.then, (uint64_t)&show.more, 0, 0, handle, show.second, mode, arg) : said;
}
OLD static uint64_t old_give(struct hook *s, const struct lists *l) {
    if (s->lane <= 0) return ((submit_fn)s->fn_give)(1, (uint64_t)l->at, (uint64_t)l->size, 0, 0, 0, 0, 0, 0);
    ((flip_fn)s->fn_ring)((uint32_t)s->lane, (++s->rung & 7) * (FRAMES_ROOM_BYTES / 4), 0, 0, 0, 0); return 0;       /* (up to the next room; 0: to the end of the last one) */
}
/* The picture is finished, and the game asks for it itself. While pairs are shown every one of them waits for its refresh (mode 1), whatever the game wants for its own */
OLD static uint64_t old_video(uint64_t handle, uint64_t index, uint64_t mode, uint64_t arg, uint64_t e, uint64_t f) {
    struct hook *const s = ours(); struct lists l; struct shown show; uint64_t at = index;
    if (old_picture(s, &l, &show, 2, 0, 0, 0, 0, 0, (uint32_t)index, (uint32_t)mode)) {
        s->stage = 1; const uint64_t said = old_give(s, &l); s->stage = 2;
        volatile uint32_t *const done = (volatile uint32_t *)(s->block + FRAMES_DONE); uint32_t i = (int32_t)said < 0 ? 1000 : 0;
        for (; i < 500; ++i) { fresh(done, 4); if ((int32_t)(show.done - *done) <= 0) break; ((flip_fn)s->fn_sleep)(200, 0, 0, 0, 0, 0); }
        if (i < 500) { s->stage = 3; s->behind = 0; at = show.to; if (show.more) { ((flip_fn)s->fn_video)(handle, at, 1, arg, e, f); at = show.second; mode = 1; } }
        else { if (show.more) --s->shown; s->last = NONE; if (i > 500 || ++s->behind > 2) { s->give_said = i > 500 ? (int32_t)said : OLD_SLOW; s->run = 0; } }      /* (the game's own way, then) */
        const uint64_t shown = ((flip_fn)s->fn_video)(handle, at, mode, arg, e, f); s->stage = 4; return shown;
    }
    return ((flip_fn)s->fn_video)(handle, at, mode, arg, e, f);
}
/* (a tiled picture's rows take a multiple of 128 pixels, whatever the game says: Watch Dogs has 1600) */
/* 32 bits a pixel in one of the two layouts for a screen, the older chip's descriptions (frames.c) can name both */
OLD static uint32_t old_kind(const struct hook *s, uint32_t count, const volatile uint32_t *about) {
    if (!s->fn_take || !s->fn_map) return BLOCK_NOT_ASKED;
    if (!s->crt && (count < 2 || count > 4)) return BLOCK_KIND;
    return !count || count > HOOK_BUFFERS || about[1] > 1 || about[3] < 1280 || about[3] > 3840 || about[4] < 720 || about[4] > 2160 || about[5] < about[3] || about[5] > 4096 || about[5] & 63 || (about[0] >> 24 != 0x80 && about[0] >> 24 != 0x88) ? BLOCK_KIND : BLOCK_TAKEN;
}
/* the head as an old screen's; the pictures in memory of the kind the screen reads (3), wherever there is room */
OLD static uint32_t old_take(struct hook *s, const volatile uint32_t *about, uint32_t count, int large) {
    const uint32_t bytes = frames_old_bytes(about[3], about[4], about[5], count, large), rest = bytes - FRAMES_HEAD; int64_t at = 0; void *there = 0;
    if (s->free_said || s->free < (uint64_t)bytes + HOOK_RESERVE) return BLOCK_FEW;
    if (!s->block) { s->bytes = FRAMES_HEAD; const uint32_t said = take_by(s, 0, 0x280000000ull); if (said != BLOCK_TAKEN) return said; }
    s->block_said = ((take_fn)s->fn_take)(0, ((size_fn)s->fn_size)(), rest, 0x20000, 3, &at); if (s->block_said) return BLOCK_REFUSED;
    s->block_said = ((map_fn)s->fn_map)(&there, rest, 0x33, 0, at, 0x20000); if (s->block_said || !there) return BLOCK_PLACE;
    s->far = (uint64_t)there; s->bytes = bytes; s->large = (uint32_t)large; return BLOCK_TAKEN;
}
/* ours at the end of the console's sixteen places, so that they are in nobody's way: as large as the game's, or as the screen */
OLD static int old_join(struct hook *s, uint64_t handle, uint32_t start, uint32_t count, const volatile uint32_t *about) {
    volatile uint32_t as[16]; volatile uint64_t list[8]; const uint32_t n = s->large ? count * 2 : count, high = s->large ? frames_large_height(about[3], about[4]) : about[4], small = frames_old_picture(about[5], about[4]), one = s->large ? frames_old_picture(FRAMES_LARGE, high) : small;
    if (start + count > 16 - n) return 0;
    for (uint32_t i = 0; i < 16; ++i) as[i] = i < 10 ? about[i] : 0;
    if (s->large) { as[3] = as[5] = FRAMES_LARGE; as[4] = high; }
    for (uint32_t i = 0; i < n; ++i) list[i] = s->far + (s->large ? small : 0) + (uint64_t)i * one;
    s->joined = (int32_t)((flip_fn)s->fn_buffers)(handle, 16 - n, (uint64_t)list, n, (uint64_t)as, 0); if (s->joined < 0) return 0;
    s->leave = s->joined + 1; s->ours = count; s->first = 16 - n; return 1;
}
/* no frame generation here: then the panel alone, over the game's own pictures, in the other kind of memory if there is some */
OLD static uint32_t old_alone(struct hook *s, uint32_t count, const volatile uint32_t *about, uint32_t why) {
    if (!s->alone || why == BLOCK_TAKEN || !why) return why;
    s->crt = 1; if (old_kind(s, count, about) == BLOCK_TAKEN) {
        void *there = (void *)0x280000000ull; s->only = why; s->bytes = FRAMES_HEAD;
        if (s->fn_flex && s->fn_left && !((flip_fn)s->fn_left)((uint64_t)&s->left_of, 0, 0, 0, 0, 0) && s->left_of >= FRAMES_HEAD + 0x10000 + HOOK_RESERVE_OLD && !((flex_fn)s->fn_flex)(&there, FRAMES_HEAD + 0x10000, 0x33, 0)) {
            const uint64_t at = ((uint64_t)there + 0xffff) & ~0xffffull;
            if (reached(at, FRAMES_HEAD)) { volatile uint64_t *const head = (volatile uint64_t *)at; for (uint32_t i = 0; i < 64; ++i) head[i] = 0; fresh(head, 512); s->flex = 1; s->block = at; return BLOCK_TAKEN; }
        }
        if (take_by(s, 0, 0x280000000ull) == BLOCK_TAKEN) return BLOCK_TAKEN;
    }
    s->block = 0; s->crt = s->only = 0; return why;
}
OLD static uint64_t old_buffers(uint64_t handle, uint64_t start, uint64_t buffers, uint64_t count, uint64_t attribute, uint64_t f) {
    struct hook *const s = ours(); const volatile uint32_t *const about = (const volatile uint32_t *)attribute; const volatile uint64_t *const all = (const volatile uint64_t *)buffers; uint32_t kind = buffers && attribute ? old_kind(s, (uint32_t)count, about) : BLOCK_KIND;
    s->run = 0; s->first = 0; s->last = NONE;
    if (++s->entered == 1 && s->fn_size && s->fn_free) {
        int64_t at = 0; uint64_t most = 0; s->free_said = ((free_fn)s->fn_free)(0, ((size_fn)s->fn_size)(), 0x10000, &at, &most); s->free = most;
        if (s->want & OLD_ONLY) s->block_why = BLOCK_NOT_ASKED;
        else if (kind != BLOCK_TAKEN || s->crt) s->block_why = kind == BLOCK_TAKEN ? take_by(s, 0, 0x280000000ull) : kind;
        else {
            const int large = s->want & OLD_LARGE && frames_large_height(about[3], about[4]); uint32_t why = large ? old_take(s, about, (uint32_t)count, 1) : BLOCK_NOT_ASKED;
            if (why != BLOCK_TAKEN && (s->want & OLD_FRAMES || !large)) why = s->want & OLD_FRAMES ? old_take(s, about, (uint32_t)count, 0) : BLOCK_KIND;
            s->block_why = why; s->room = (uint32_t)count; if (why != BLOCK_TAKEN) s->block = 0;
        }
        if (buffers && attribute && !s->crt) { s->block_why = old_alone(s, (uint32_t)count, about, s->block_why); if (s->only) kind = BLOCK_TAKEN; }
        if (s->fn_offers && s->fn_configure && s->fn_rate) s->offers = ((output_fn)s->fn_offers)((int32_t)handle, 15, 0, 0, 0);
    }
    if (s->leave && s->fn_leave) { ((flip_fn)s->fn_leave)(handle, (uint64_t)(uint32_t)(s->leave - 1), 0, 0, 0, 0); s->leave = 0; }
    const uint64_t said = ((flip_fn)s->fn_buffers)(handle, start, buffers, count, attribute, f); s->register_said = (uint32_t)said;
    if ((int32_t)said >= 0 && buffers && attribute) {
        s->count = 0; s->handle = (uint32_t)handle; s->set = 0; s->start = (uint32_t)start;
        s->attribute[0] = (uint64_t)about[1] << 32; s->attribute[1] = (uint64_t)about[3] << 32 | (about[1] ? about[5] : (about[5] + 127) & ~127u); s->attribute[2] = about[4]; s->attribute[3] = (uint64_t)about[6] << 32 | about[2]; s->attribute[4] = (uint64_t)about[0] << 32; s->attribute[5] = (uint64_t)about[8] << 32 | about[7]; s->attribute[6] = 0;
        for (uint32_t i = 0; i < HOOK_BUFFERS; ++i) { s->data[i] = i < (uint32_t)count ? all[i] : 0; s->meta[i] = 0; }
        s->count = (uint32_t)count;
        if (s->crt) s->first = s->block && kind == BLOCK_TAKEN;
        else if (s->block && kind == BLOCK_TAKEN && (uint32_t)count <= s->room) {
            if (s->large && (!frames_large_height(about[3], about[4]) || frames_old_bytes(about[3], about[4], about[5], (uint32_t)count, 1) > s->bytes)) s->large = 0;
            if (s->large && !old_join(s, handle, (uint32_t)start, (uint32_t)count, about)) { s->refused = s->joined ? s->joined : -1; s->large = 0; }       /* (a game that runs as on a PS4 may not have pictures of 4K) */
            if (!s->large && s->want & OLD_FRAMES && frames_old_bytes(about[3], about[4], about[5], (uint32_t)count, 0) <= s->bytes) old_join(s, handle, (uint32_t)start, (uint32_t)count, about);
        }
        ++s->sets;
    }
    ++s->registers; return said;
}
/* as a PS5 game's: the pace, what is on the screen, how many wait */
OLD static uint64_t old_pace(uint64_t handle, uint64_t wish, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    struct hook *const s = ours(); const int32_t w = (int32_t)wish; s->wish = w; if (s->run == 2 && s->fg) return 0;
    return ((flip_fn)s->fn_rate)(handle, s->twice == 1 && w >= 0 ? 1 : wish, c, d, e, f);      /* (old_slow does the rest) */
}
OLD static uint64_t old_status(uint64_t handle, uint64_t to, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    struct hook *const s = ours(); const uint64_t said = ((flip_fn)s->fn_look)(handle, to, c, d, e, f); volatile int32_t *const t = (volatile int32_t *)(to + 48); ++s->looked[0];
    if ((int32_t)said < 0 || !to || s->crt || !s->first) return said;
    const uint32_t n = s->count, now = (uint32_t)t[2] - s->first; const int mine = now < n, fg = s->run == 2 && s->fg; if (n && now < n * (s->large ? 2 : 1)) t[2] = (int32_t)(s->start + now % n);
    if (s->shown) {
        const uint32_t w = (uint32_t)t[1], own = fg ? after(s, w, mine) : w, left = fg ? w - (w + (uint32_t)mine) / 2 : 0; volatile uint64_t *const all = (volatile uint64_t *)to;
        if (all[0] + left >= s->shown) all[0] = all[0] + left - s->shown + (uint32_t)mine;
        t[1] = (int32_t)own; if (fg) t[0] = (int32_t)after(s, (uint32_t)t[0], mine);
    }
    return said;
}
OLD static uint64_t old_pending(uint64_t handle, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    struct hook *const s = ours(); const uint64_t said = ((flip_fn)s->fn_pending)(handle, b, c, d, e, f); volatile uint64_t about[32]; ++s->looked[1];
    if ((int32_t)said <= 0 || s->crt || s->run != 2 || !s->fg || !s->first || !s->fn_look || (int32_t)((flip_fn)s->fn_look)(handle, (uint64_t)about, 0, 0, 0, 0) < 0) return said;
    return after(s, (uint32_t)said, ((volatile uint32_t *)about)[14] - s->first < s->count);
}

/* A game made for 60 Hz may count refreshes, or wait for one: on a screen of 120 Hz it would run twice as fast. It gets 60 a second, by the clock */
OLD static uint64_t old_wait(uint64_t handle, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    struct hook *const s = ours(); uint64_t said = 0, now = 0; ++s->waited[0];
    for (uint32_t i = 0; i < 3; ++i) { said = ((flip_fn)s->fn_wait)(handle, b, c, d, e, f); if ((int32_t)said < 0 || s->twice != 1) return said; now = ((flip_fn)s->fn_time)(0, 0, 0, 0, 0, 0); if (now - s->waited_at >= 14000) break; }
    s->waited_at = now; return said;
}
OLD static uint64_t old_refreshes(uint64_t handle, uint64_t to, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    struct hook *const s = ours(); const uint64_t said = ((flip_fn)s->fn_vblank)(handle, to, c, d, e, f); volatile uint64_t *const count = (volatile uint64_t *)to; ++s->waited[1];
    if ((int32_t)said < 0 || !to) return said;
    const uint64_t now = *count - s->hidden, clock = ((flip_fn)s->fn_time)(0, 0, 0, 0, 0, 0); if (s->twice != 1 && !s->halved) { *count = now; return said; }
    if (!s->halved) { s->halved_at = now; s->halved_time = clock; s->halved = 1; }
    const uint64_t told = s->halved_at + (clock - s->halved_time) * 3 / 50000; if (s->twice != 1) { s->hidden += now - told; s->halved = 0; }
    *count = told; return said;
}

/* ---- the few lines that get memory for all of that (hook.h: hook_ask) */
/* the guard at the first call (hook.h) */
#define GUARD __attribute__((section("vey_guard"), noinline, used))
extern const unsigned char __start_vey_guard[], __stop_vey_guard[];
struct guard { uint64_t magic, to, fn_flex, code, ticks; volatile uint64_t at; volatile uint32_t state; volatile int32_t said; };
GUARD static uint64_t guard_first(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
    struct guard *const s = (struct guard *)ours(); uint32_t nobody = GUARD_WAITS_FOR_IT;
    if (__atomic_compare_exchange_n(&s->state, &nobody, GUARD_HOLDS, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) {
        const uint64_t from = __builtin_ia32_rdtsc();
        while (s->state != GUARD_OPEN && __builtin_ia32_rdtsc() - from < s->ticks) {
            if (s->state == GUARD_ASKED) { void *there = 0; s->said = ((flex_fn)s->fn_flex)(&there, HOOK_ASK_BYTES, 3, 0); s->at = s->said ? 0 : (uint64_t)there; s->state = GUARD_HAS_ROOM; }
            __builtin_ia32_pause();
        }
        if (s->state != GUARD_OPEN) s->state = GUARD_LEFT;
    }
    return ((flip_fn)s->to)(a, b, c, d, e, f);
}

#define ASK __attribute__((section("vey_ask"), noinline, used))
extern const unsigned char __start_vey_ask[], __stop_vey_ask[];
struct asker { uint64_t fn_flex, fn_sleep, was; volatile uint64_t go, at; volatile uint32_t state; volatile int32_t said; };        /* state: 0 not called yet, 1 it has memory and waits, 2 go on */
ASK static uint64_t ask_buffers(uint64_t handle, uint64_t start, uint64_t buffers, uint64_t count, uint64_t attribute, uint64_t f) {
    struct asker *const s = (struct asker *)ours();
    if (!s->state) { void *there = 0; s->said = ((flex_fn)s->fn_flex)(&there, HOOK_ASK_BYTES, 3, 0); s->at = s->said ? 0 : (uint64_t)there; s->state = s->at ? 1 : 2; }
    for (uint32_t i = 0; i < 3000 && s->state == 1; ++i) ((flip_fn)s->fn_sleep)(1000, 0, 0, 0, 0, 0);
    s->state = 2; return ((flip_fn)s->go)(handle, start, buffers, count, attribute, f);
}

/* ---- this side */
#ifdef __linux__                                    /* (tests/hook_test.c) */
static char state_of(pid_t p) { char path[64], text[256], *end; FILE *f; size_t n; snprintf(path, sizeof(path), "/proc/%d/stat", (int)p); if (!(f = fopen(path, "r"))) return 0; n = fread(text, 1, sizeof(text) - 1, f); fclose(f); text[n] = 0; end = strrchr(text, ')'); return end && end[1] ? end[2] : 0; }
int hook_alive(pid_t p) { const char s = state_of(p); return s && s != 'Z' && s != 'X'; }
static int stands(pid_t p) { return state_of(p) == 'T'; }
#else
static int record_of(pid_t pid, struct kinfo_proc *out) {
    static union { struct kinfo_proc one; unsigned char room[8192]; } b; int name[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, pid }; size_t size = sizeof(b);
    if (pid <= 0 || sysctl(name, 4, &b, &size, NULL, 0) != 0 || size < sizeof(b.one) || b.one.ki_pid != pid) return 0;
    *out = b.one; return 1;
}
int hook_alive(pid_t p) {
    struct kinfo_proc k; if (!record_of(p, &k) || k.ki_stat == SZOMB || (k.ki_flag & P_WEXIT)) return 0;
    /* the SDK remembers where the kernel keeps a process and never looks again: a number used anew must not lead to the old one */
    int32_t pid = 0; const intptr_t at = kernel_get_proc(p); return at && kernel_copyout(at + KERNEL_OFFSET_PROC_P_PID, &pid, sizeof(pid)) == 0 && pid == p;
}
static int stands(pid_t p) { struct kinfo_proc k; return record_of(p, &k) && k.ki_stat == SSTOP; }
#endif

static pid_t held;                                  /* the game we hold still right now: only then may its pages be reached past the console's own way */
static int stop(pid_t game) {
    if (!hook_alive(game)) return -1;
    if (stands(game)) return 1;                     /* (another tool is at work in it) */
    if (kill(game, SIGSTOP) != 0) return -1;
    for (int i = 0; i < 250; ++i) { usleep(2000); if (stands(game)) { usleep(10000); return hook_alive(game) ? 0 : -1; } }   /* (then a moment for its other threads) */
    kill(game, SIGCONT); return -1;
}
/* Off on the console: a PS5 Pro (14.42) had a kernel panic with GTA VI on 27 December 2026, in the first version that reached a game's pages
 * by its page tables (raw.h). Not to be turned on before the cause is known. The tests define it. */
#ifndef HOOK_BY_TABLES
#define HOOK_BY_TABLES 0
#endif
static int by_tables(pid_t game) { return HOOK_BY_TABLES && held == game && stands(game) && hook_alive(game); }
static int get(pid_t game, uint64_t at, void *to, size_t size) { return careful_read(game, at, to, size) == 0 ? 0 : by_tables(game) ? raw_get(game, at, to, size) : -1; }
static int put(pid_t game, uint64_t at, const void *from, size_t size) {   /* within a page at a time, and read back */
    const unsigned char *b = from; unsigned char back[0x1000];
    while (size) {
        size_t n = 0x1000 - (size_t)(at & 0xfff); if (n > size) n = size;
        int same = careful_write(game, at, b, n) == 0 && get(game, at, back, n) == 0 && memcmp(back, b, n) == 0;
        if (!same && by_tables(game)) same = raw_put(game, at, b, n) == 0 && get(game, at, back, n) == 0 && memcmp(back, b, n) == 0;
        if (!same) return -1;
        at += n; b += n; size -= n;
    }
    return 0;
}
/* A stretch of the room that nobody uses, with 64 bytes free around it, as near as possible to `wish`. Other tools for a game put their
 * pieces there too, most from the start on, and some of them only later: neither the start nor the end is a good place. What cannot be
 * read counts as used. 0: none */
struct look { unsigned unread, used, longest, first; unsigned char bytes[16]; };
static char seen[640];                              /* what was found in each room (hook_seen) */
static struct { uint64_t from, to; } ours_too;      /* chosen for our code just now, not written yet */
static uint64_t stretch(pid_t game, uint64_t room, uint64_t size, size_t need, uint64_t wish, struct look *l) {
    static unsigned char b[0x4000]; enum { MARGIN = 64 }; uint64_t best = 0, far = ~0ull;
    memset(l, 0, sizeof(*l)); if (size > sizeof(b) || !size) return 0;
    for (size_t at = 0; at < size; ) {
        size_t n = 0x1000 - (size_t)((room + at) & 0xfff); if (n > size - at) n = size - at;
        if (get(game, room + at, b + at, n) != 0) { memset(b + at, 1, n); l->unread += (unsigned)n; } else for (size_t i = at; i < at + n; ++i) if (b[i]) { if (!l->used++) { l->first = (unsigned)i; memcpy(l->bytes, b + i, size - i < 16 ? size - i : 16); } }
        at += n;
    }
    if (ours_too.to > room && ours_too.from < room + size) for (uint64_t a = ours_too.from > room ? ours_too.from : room; a < ours_too.to && a < room + size; ++a) b[a - room] = 1;
    for (size_t at = 0, clear = 0; at < size; ++at) {               /* clear: how many zeros end here */
        clear = b[at] ? 0 : clear + 1; if (clear > l->longest) l->longest = (unsigned)clear;
        if (clear < need + 2 * MARGIN) continue;
        const uint64_t first = room + at + 1 - MARGIN - need, away = first > room + wish ? first - (room + wish) : room + wish - first;
        if (!(first & 15) && away < far) { far = away; best = first; }
    }
    return best;
}
const char *hook_seen(void) { return seen; }
static void see(const char *what, int room, const struct look *l) {
    size_t at = strlen(seen); if (at + 1 >= sizeof(seen)) return;
    at += (size_t)snprintf(seen + at, sizeof(seen) - at, "%s%s %d: %u bytes unread, %u used, longest free %u", at ? "; " : "", what, room, l->unread, l->used, l->longest);
    if (l->used && at < sizeof(seen)) { at += (size_t)snprintf(seen + at, sizeof(seen) - at, ", first at +%x:", l->first); for (int k = 0; k < 8 && at < sizeof(seen); ++k) at += (size_t)snprintf(seen + at, sizeof(seen) - at, " %02x", l->bytes[k]); }
}
/* the first room of the list with a free stretch; 0: none, *step says why */
static uint64_t among(pid_t game, const struct hook_room *rooms, int right, size_t need, int code, int *step, int *detail) {
    int unread = 0, any = 0;
    for (int i = 0; i < HOOK_ROOMS && rooms[i].size; ++i) {
        int may = -1; for (int k = 0; k < 20 && (may = kernel_get_vmem_protection(game, (intptr_t)rooms[i].at, 16)) < 0; ++k) usleep(2000);      /* (while a game is laid out there may be no answer for a moment: Watch Dogs) */
        if (may < 0 || !(may & right)) { if (!any) *detail = may; continue; }
        struct look l; const uint64_t at = stretch(game, rooms[i].at, rooms[i].size, need, code ? rooms[i].size * 2 / 3 : rooms[i].size * 2 / 5, &l); any = 1; *detail = may; see(code ? "code" : "notes", i, &l); if (at) return at;
        unread |= l.unread != 0;
    }
    *step = unread ? HOOK_WAIT : code ? HOOK_CODE : HOOK_DATA; return 0;
}
/* Where the game's own code is locked, ours goes behind its data instead, and that part may be run from then on (as ps5debug's "protect" does).
 * was: what it could do before */
static int unlock(pid_t game, uint64_t at, size_t size, int may, int *was) {
    const uint64_t page = at & ~0x3fffull; const size_t all = (size_t)(((at + size + 0x3fff) & ~0x3fffull) - page);
    /* (the console is still laying out the game: for a moment there may be no answer) */
    for (int i = 0; (*was = kernel_get_vmem_protection(game, (intptr_t)page, all)) < 0 && i < 50; ++i) usleep(2000);
    return *was >= 0 && ((*was & may) == may || (kernel_mprotect(game, (intptr_t)page, all, *was | may) == 0 && (kernel_get_vmem_protection(game, (intptr_t)page, all) & may) == may)) ? 0 : -1;
}
static void lock(pid_t game, uint64_t at, size_t size, int was) { const uint64_t page = at & ~0x3fffull; if (at && was >= 0) kernel_mprotect(game, (intptr_t)page, (size_t)(((at + size + 0x3fff) & ~0x3fffull) - page), was); }
static int (*known)(pid_t, uint64_t, const char *); static uint64_t (*elsewhere)(pid_t, const char *);
void hook_finds(int (*is)(pid_t, uint64_t, const char *), uint64_t (*where)(pid_t, const char *)) { known = is; elsewhere = where; }
static uint64_t function(pid_t game, const char *const *libraries, const char *name) {
    for (; libraries && *libraries; ++libraries) { uint32_t h = 0; if (kernel_dynlib_handle(game, *libraries, &h) != 0) continue; const intptr_t a = kernel_dynlib_dlsym(game, h, name); if (a > 0) return (uint64_t)a; }
    return elsewhere ? elsewhere(game, name) : 0;
}

static int function_is(pid_t game, const char *const *libraries, const char *name, uint64_t at) {     /* (a library may have a twin with the same functions: that of a PS4 Pro) */
    for (; at && *libraries; ++libraries) { uint32_t h = 0; if (kernel_dynlib_handle(game, *libraries, &h) == 0 && (uint64_t)kernel_dynlib_dlsym(game, h, name) == at) return 1; }
    return known && known(game, at, name);
}
/* what these pointers lead to, when all of them lead to the console's function of that name; 0: they do not */
static uint64_t given(pid_t game, const uint64_t slots[HOOK_SLOTS], const char *const *libraries, const char *name) {
    uint64_t first = 0; for (int i = 0; i < HOOK_SLOTS && slots[i]; ++i) { uint64_t now = 0; if (get(game, slots[i], &now, 8) != 0 || !now || (i && now != first)) return 0; first = now; }
    return function_is(game, libraries, name, first) ? first : 0;
}
uint64_t hook_function(pid_t game, const char *name, int twin) {
    static const struct { const char *begins; const char *libraries[2]; } all[] = { { "sceGnm", { "libSceGnmDriver.sprx", "libSceGnmDriverForNeoMode.sprx" } }, { "sceVideoOut", { "libSceVideoOut.sprx", NULL } }, { "sceAgcDriver", { "libSceAgcDriver.sprx", NULL } }, { "sceAgc", { "libSceAgc.sprx", "libSceAgc.prx" } } };
    for (size_t i = 0; i < sizeof(all) / sizeof(all[0]); ++i) if (!strncmp(name, all[i].begins, strlen(all[i].begins))) { uint32_t h = 0; if (!all[i].libraries[twin] || kernel_dynlib_handle(game, all[i].libraries[twin], &h) != 0) return 0; const intptr_t a = kernel_dynlib_dlsym(game, h, name); return a > 0 ? (uint64_t)a : 0; }
    return 0;
}

int hook_hold(pid_t game) { const int e = stop(game); if (!e) held = game; return e > 0 ? HOOK_BUSY : e ? HOOK_STOP : HOOK_IN; }
void hook_free(pid_t game) { if (held == game) { held = 0; kill(game, SIGCONT); } }

/* The game runs on meanwhile: a game that is stopped while it starts can fail the console's age check and is then never shown (GTA VI; Bryce4643
 * found out why). Our room is nobody's, and each pointer is changed in one piece, the pictures' last. */
/* which functions lead to which of ours, by kind of game */
struct call { const char *name; const char *const *libraries; uint64_t ours; };
int hook_enter(pid_t game, const struct hook_place *at, uint64_t *data, int *detail) {
    static const char *const kernel[] = { "libkernel.sprx", "libkernel_sys.sprx", "libkernel_web.sprx", NULL }, *const agc[] = { "libSceAgc.sprx", "libSceAgc.prx", NULL }, *const video[] = { "libSceVideoOut.sprx", NULL }, *const driver[] = { "libSceAgcDriver.sprx", NULL }, *const gnm[] = { "libSceGnmDriver.sprx", "libSceGnmDriverForNeoMode.sprx", NULL };
    const struct call new_calls[4] = { { "sceAgcDcbSetFlip", agc, (uint64_t)(uintptr_t)hook_flip }, { "sceVideoOutRegisterBuffers2", video, (uint64_t)(uintptr_t)hook_register }, { "sceVideoOutSetFlipRate", video, (uint64_t)(uintptr_t)hook_pace }, { "sceVideoOutGetFlipStatus", video, (uint64_t)(uintptr_t)hook_status } },
        sent_calls[4] = { { "sceAgcDriverSubmitDcb", driver, (uint64_t)(uintptr_t)sent_list }, { "sceAgcDriverSubmitMultiDcbs", driver, (uint64_t)(uintptr_t)sent_lists }, { "sceAgcDriverSubmitCommandBuffer", driver, (uint64_t)(uintptr_t)sent_buffer }, { "sceAgcDriverSubmitMultiCommandBuffers", driver, (uint64_t)(uintptr_t)sent_buffers } },
        memory_calls[4] = { { "sceKernelGetDirectMemorySize", kernel, (uint64_t)(uintptr_t)memory_size_of }, { "sceKernelAvailableDirectMemorySize", kernel, (uint64_t)(uintptr_t)memory_left }, { "sceKernelAllocateDirectMemory", kernel, (uint64_t)(uintptr_t)memory_get }, { "sceKernelAllocateMainDirectMemory", kernel, (uint64_t)(uintptr_t)memory_main } },
        old_calls[4] = { { "sceGnmSubmitAndFlipCommandBuffers", gnm, (uint64_t)(uintptr_t)old_submit }, { "sceGnmSubmitAndFlipCommandBuffersForWorkload", gnm, (uint64_t)(uintptr_t)old_workload }, { "sceVideoOutSubmitFlip", video, (uint64_t)(uintptr_t)old_video }, { "sceVideoOutRegisterBuffers", video, (uint64_t)(uintptr_t)old_buffers } };
    const int old = at->kind == HOOK_OLD; const struct call *const calls = old ? old_calls : new_calls; const unsigned char *const from = old ? __start_vey_old : __start_vey_hook; const size_t first = (size_t)((old ? __stop_vey_old : __stop_vey_hook) - from), more = (first + 15) & ~(size_t)15, size = !old && (at->cut || at->other_only || at->book[0]) ? more + (size_t)(__stop_vey_more - __start_vey_more) : first;
    static unsigned char code[0x2c00]; struct hook s; int marks = 0, step, k, i;
    seen[0] = 0; *detail = (int)size; memset(&s, 0, sizeof(s)); s.magic = HOOK_MAGIC; s.last = NONE; s.old = (uint32_t)old; s.want = old ? at->want : 0; s.fg = s.want & OLD_FRAMES; s.crt = at->kind == HOOK_CRT || (old && !(s.want & (OLD_FRAMES | OLD_LARGE | OLD_ONLY))); s.each = 1; s.bytes = s.crt ? FRAMES_CRT_BYTES : 0;
    if (size > sizeof(code)) return HOOK_BIG;
    *detail = 0; if (!hook_alive(game)) return HOOK_STOP;
    ours_too.from = ours_too.to = 0; if (HOOK_BY_TABLES) { step = hook_hold(game); if (step != HOOK_IN) return step; } else if (stands(game)) return HOOK_BUSY;
    uint64_t there = 0, notes = 0, count = 0; int opened = 0, was = -1, wrote = -1;
    do {
        /* only the console's own functions: anything else is not linked yet, or another tool's hook */
        step = HOOK_READ; int ok = 1; for (k = 0; k < 4 && ok; ++k) for (i = 0; i < HOOK_SLOTS && at->slot[k][i] && ok; ++i) { uint64_t now = 0; ok = get(game, at->slot[k][i], &now, 8) == 0; if (!i) s.fn[k] = now; else if (now != s.fn[k]) *detail |= 1 << k; }
        if (!ok) break;
        step = HOOK_FUNCTIONS; for (k = 0; k < 4; ++k) if (at->slot[k][0] && !function_is(game, calls[k].libraries, calls[k].name, s.fn[k])) *detail |= 1 << k;
        if (*detail) break;
        for (k = 0; k < 4; ++k) { s.fn_sent[k] = !old && at->slot[4 + k][0] ? function(game, driver, sent_calls[k].name) : 0; for (i = 0; i < HOOK_SLOTS && at->slot[4 + k][i] && s.fn_sent[k]; ++i) { uint64_t now = 0; if (get(game, at->slot[4 + k][i], &now, 8) != 0 || now != s.fn_sent[k]) s.fn_sent[k] = 0; } }     /* (these are left out if anything is odd) */
        if (!old) { s.fn_look = function(game, video, "sceVideoOutGetFlipStatus"); s.fn_pending = at->slot[12][0] ? function(game, video, "sceVideoOutIsFlipPending") : 0; for (i = 0; i < HOOK_SLOTS && at->slot[12][i] && s.fn_pending; ++i) { uint64_t now = 0; if (get(game, at->slot[12][i], &now, 8) != 0 || now != s.fn_pending) s.fn_pending = 0; } }
        if (at->kind && !old && at->slot[13][0]) { s.fn_output = function(game, video, "sceVideoOutConfigureOutput"); for (i = 0; i < HOOK_SLOTS && at->slot[13][i] && s.fn_output; ++i) { uint64_t now = 0; if (get(game, at->slot[13][i], &now, 8) != 0 || now != s.fn_output) s.fn_output = 0; } }
        if (!old && at->kind) { s.fn_open = function(game, kernel, "sceKernelOpen"); s.fn_read = function(game, kernel, "sceKernelRead"); s.fn_close = function(game, kernel, "sceKernelClose"); }
        s.early = old ? 0 : at->early; s.cut = old ? 0 : at->cut; s.other_only = !old && at->other_only && !at->book[0]; if (at->book[0]) s.cut = s.early = 0; if (!old && at->kind == HOOK_FRAMES) { s.book = at->book[0]; s.book_on = at->book[1]; s.book_most = at->book[2]; s.book_limit = at->book[3]; if (s.book) { s.fn_release = function(game, kernel, "sceKernelReleaseDirectMemory"); s.fn_whose = function(game, kernel, "sceKernelDirectMemoryQuery"); } } s.watch = s.other_only || s.book; for (k = 0; k < 4 && (s.cut || s.watch); ++k) { s.fn_memory[k] = function(game, kernel, memory_calls[k].name); for (i = 0; i < HOOK_SLOTS && at->slot[8 + k][i]; ++i) { uint64_t now = 0; if (!s.fn_memory[0] || !s.fn_memory[k] || get(game, at->slot[8 + k][i], &now, 8) != 0 || now != s.fn_memory[k]) s.cut = s.watch = 0; } }     /* (all of them or none: they have to agree) */
        if (!s.cut) s.early = 0;
        s.fn_size = function(game, kernel, "sceKernelGetDirectMemorySize"); s.fn_free = function(game, kernel, "sceKernelAvailableDirectMemorySize");     /* (only to know; it goes without) */
        if (at->kind && at->kind != HOOK_SCREEN && s.fn_size && s.fn_free) {
            s.fn_take = function(game, kernel, "sceKernelAllocateDirectMemory"); s.fn_map = function(game, kernel, "sceKernelMapDirectMemory");
            s.alone = at->alone && (at->kind == HOOK_FRAMES || (old && !s.crt && s.want && !(s.want & OLD_ONLY))); if (s.alone || at->kind == HOOK_FRAMES) s.fn_left = function(game, kernel, "sceKernelAvailableFlexibleMemorySize");
            if ((s.crt && !old) || s.alone || at->kind == HOOK_FRAMES) s.fn_flex = function(game, kernel, "sceKernelMapFlexibleMemory");
            if (old) { s.fn_neo = function(game, kernel, "sceKernelIsNeoMode"); s.fn_sleep = function(game, kernel, "sceKernelUsleep"); if (s.want) { s.fn_leave = function(game, video, "sceVideoOutUnregisterBuffers"); } } else s.fn_room = function(game, agc, "sceAgcCbNop");
        }
        if (old && at->kind) { { uint64_t own = 0; s.fn_give = at->send && get(game, at->send, &own, 8) == 0 && own && function_is(game, gnm, "sceGnmSubmitCommandBuffers", own) ? own : function(game, gnm, "sceGnmSubmitCommandBuffers"); s.fn_ring = function(game, gnm, "sceGnmDingDong"); s.fn_queue = s.fn_ring ? function(game, gnm, "sceGnmMapComputeQueue") : 0; } if (!s.want) s.fn_look = function(game, video, "sceVideoOutGetFlipStatus"); }
        if (s.want) {                               /* a PS4 game: its library may have the PS5's calls for the screen, or others: the log says which */
            static const char *const calls_of[] = { "sceVideoOutIsOutputSupported", "sceVideoOutConfigureOutput", "sceVideoOutGetResolutionStatus", "sceVideoOutGetVblankStatus", "sceVideoOutConfigureOutputMode_", "sceVideoOutModeSetAny_", "sceVideoOutGetDeviceCapabilityInfo_", "sceVideoOutAddBuffer4k2kPrivilege_", "sceVideoOutConfigureOutputModeEnum" };
            for (k = 0; k < (int)(sizeof(calls_of) / sizeof(calls_of[0])); ++k) if (function(game, video, calls_of[k])) s.more_calls |= 1u << k;
            static const struct { int slot; const char *name; } asks[3] = { { 4, "sceVideoOutSetFlipRate" }, { 5, "sceVideoOutGetFlipStatus" }, { 12, "sceVideoOutIsFlipPending" } }; uint64_t is[3];
            for (int q = 0; q < 3; ++q) { is[q] = at->slot[asks[q].slot][0] ? given(game, at->slot[asks[q].slot], video, asks[q].name) : function(game, video, asks[q].name); if (at->slot[asks[q].slot][0] && !is[q]) *detail |= 0x10 << q; }      /* (not linked yet, or another tool's: all of them or none, or the game would see ours) */
            s.fn_rate = is[0]; s.fn_look = is[1]; s.fn_pending = is[2];
            if (*detail) { step = HOOK_FUNCTIONS; break; }
            s.fn_wait = at->slot[6][0] ? given(game, at->slot[6], video, "sceVideoOutWaitVblank") : 0; s.fn_vblank = at->slot[7][0] ? given(game, at->slot[7], video, "sceVideoOutGetVblankStatus") : 0; s.fn_time = function(game, kernel, "sceKernelGetProcessTime"); count = s.fn_time ? s.fn_vblank : 0; if (!s.fn_time) s.fn_wait = 0;     /* (these are left out if anything is odd) */
        }
        if (at->kind && (!old || s.want)) { s.fn_offers = function(game, video, "sceVideoOutIsOutputSupported"); s.fn_configure = function(game, video, "sceVideoOutConfigureOutput"); if (!s.fn_rate) s.fn_rate = function(game, video, "sceVideoOutSetFlipRate"); if (!s.fn_vblank) s.fn_vblank = function(game, video, "sceVideoOutGetVblankStatus"); s.fn_resolution = function(game, video, "sceVideoOutGetResolutionStatus"); }
        there = among(game, at->code, PROT_EXEC, size, 1, &step, detail);
        if (!there) {                               /* its code has no room, or is locked */
            const int why = step, what = *detail; there = among(game, at->open, PROT_READ, size, 1, &step, detail); if (!there) { if (!at->open[0].size) *detail = what; step = why; break; }
            opened = 1; if (unlock(game, there, size, PROT_READ | PROT_WRITE | PROT_EXEC, &was) != 0) { step = was < 0 ? HOOK_WAIT : HOOK_CODE; *detail = 0x100 | was; opened = 0; break; }
        }
        ours_too.from = there - 64; ours_too.to = there + size + 64;
        notes = among(game, at->data, PROT_WRITE, sizeof(s), 0, &step, detail);
        if (!notes) { const int why = step, what = *detail; notes = among(game, at->open, PROT_READ, sizeof(s), 0, &step, detail); if (!notes) { if (!at->open[0].size) *detail = what; step = why; break; }
            if (unlock(game, notes, sizeof(s), PROT_READ | PROT_WRITE, &wrote) != 0) { step = wrote < 0 ? HOOK_WAIT : HOOK_DATA; *detail = 0x100 | wrote; wrote = -1; break; } }
        memset(code, 0xcc, size); memcpy(code, from, first); if (size > first) memcpy(code + more, __start_vey_more, size - more);
        for (size_t b = 0; b + 8 <= size; ++b) { uint64_t v; memcpy(&v, code + b, 8); if (v == PLACEHOLDER) { memcpy(code + b, &notes, 8); ++marks; } }
        step = HOOK_BIG; *detail = marks; if (marks != (old ? 9 : size > first ? 14 : 10)) break;
        if (s.book) s.fn_book = there + more + ((uint64_t)(uintptr_t)account - (uint64_t)(uintptr_t)__start_vey_more);
        step = HOOK_WRITE; *detail = 0; if (put(game, notes, &s, sizeof(s)) != 0 || put(game, there, code, size) != 0) break;
        /* the pictures' function last: before it, nothing is ours; if one cannot be written, all of them are the console's again */
        static const int order[4] = { 3, 1, 2, 0 }; int in = 0; uint64_t done[4 * HOOK_SLOTS][2]; ok = 1;
        for (int o = 0; o < 4 && ok; ++o) for (k = order[o], i = 0; i < HOOK_SLOTS && at->slot[k][i] && ok; ++i) {
            const uint64_t to = there + (calls[k].ours - (uint64_t)(uintptr_t)from); done[in][0] = at->slot[k][i]; done[in++][1] = s.fn[k]; ok = put(game, at->slot[k][i], &to, 8) == 0;
        }
        step = HOOK_SET; if (!ok) { while (in--) *detail |= put(game, done[in][0], &done[in][1], 8); break; }
        for (k = 0; k < 4 && !old; ++k) for (i = 0; s.fn_sent[k] && i < HOOK_SLOTS && at->slot[4 + k][i]; ++i) { const uint64_t to = there + (sent_calls[k].ours - (uint64_t)(uintptr_t)from); put(game, at->slot[4 + k][i], &to, 8); }     /* (one that cannot be written stays the console's) */
        for (i = 0; !old && s.fn_pending && i < HOOK_SLOTS && at->slot[12][i]; ++i) { const uint64_t to = there + ((uint64_t)(uintptr_t)hook_pending - (uint64_t)(uintptr_t)from); put(game, at->slot[12][i], &to, 8); }
        for (i = 0; !old && s.fn_output && i < HOOK_SLOTS && at->slot[13][i]; ++i) { const uint64_t to = there + ((uint64_t)(uintptr_t)hook_output - (uint64_t)(uintptr_t)from); put(game, at->slot[13][i], &to, 8); }
        { static const int at_slot[3] = { 4, 5, 12 }; const uint64_t to_ours[3] = { (uint64_t)(uintptr_t)old_pace, (uint64_t)(uintptr_t)old_status, (uint64_t)(uintptr_t)old_pending }; for (k = 0; k < 3 && s.want; ++k) for (i = 0; i < HOOK_SLOTS && at->slot[at_slot[k]][i]; ++i) { const uint64_t to = there + (to_ours[k] - (uint64_t)(uintptr_t)from); put(game, at->slot[at_slot[k]][i], &to, 8); } }
        for (i = 0; old && i < HOOK_SLOTS; ++i) { const uint64_t wait = there + ((uint64_t)(uintptr_t)old_wait - (uint64_t)(uintptr_t)from), refreshes = there + ((uint64_t)(uintptr_t)old_refreshes - (uint64_t)(uintptr_t)from); if (s.fn_wait && at->slot[6][i]) put(game, at->slot[6][i], &wait, 8); if (count && at->slot[7][i]) put(game, at->slot[7][i], &refreshes, 8); }
        for (k = 0; k < 4 && (s.cut || s.watch); ++k) for (i = 0; i < HOOK_SLOTS && at->slot[8 + k][i]; ++i) { const uint64_t to = there + more + (memory_calls[k].ours - (uint64_t)(uintptr_t)__start_vey_more); put(game, at->slot[8 + k][i], &to, 8); }
        if (opened) *detail = 0x7f0000;
        step = HOOK_IN; *data = notes; for (i = 0; i < HOOK_ROOMS && at->code[i].size; ++i) if (there >= at->code[i].at && there < at->code[i].at + at->code[i].size) *detail = i << 16 | (int)(there - at->code[i].at);
    } while (0);
    ours_too.from = ours_too.to = 0; if (step != HOOK_IN) { lock(game, notes, sizeof(s), wrote); if (opened) lock(game, there, size, was); }
    hook_free(game);
    return step;
}
#define GUARD_MAGIC 0x6472617567796576ull
#define GUARD_TICKS 1600000ull                      /* the console's clock, a millisecond: 1.6 GHz */
static void small_first(struct hook_room *to, const struct hook_room *from, int most) {
    int n = 0; memset(to, 0, (size_t)most * sizeof(*to)); for (; n < most && from[n].size; ++n) { int k = n; for (; k && to[k - 1].size > from[n].size; --k) to[k] = to[k - 1]; to[k] = from[n]; }
}
int hook_guard(pid_t game, const struct hook_place *at, unsigned ms, uint64_t *guard, int *detail) {
    static const char *const kernel[] = { "libkernel.sprx", "libkernel_sys.sprx", "libkernel_web.sprx", NULL }; const size_t size = (size_t)(__stop_vey_guard - __start_vey_guard);
    struct hook_room code_in[HOOK_OPEN] = { { 0, 0 } }, data_in[HOOK_OPEN] = { { 0, 0 } }, open[HOOK_OPEN]; unsigned char code[512]; struct guard s; int step = HOOK_BIG, marks = 0, was; seen[0] = 0; *detail = (int)size; if (size > sizeof(code)) return HOOK_BIG;
    small_first(code_in, at->code, HOOK_ROOMS); small_first(data_in, at->data, HOOK_ROOMS); small_first(open, at->open, HOOK_OPEN); memset(&s, 0, sizeof(s)); s.magic = GUARD_MAGIC; s.ticks = ms * GUARD_TICKS; s.fn_flex = function(game, kernel, "sceKernelMapFlexibleMemory");
    ours_too.from = ours_too.to = 0; uint64_t there = among(game, code_in, PROT_EXEC, size, 1, &step, detail);
    if (!there) { there = among(game, open, PROT_READ, size, 1, &step, detail); if (!there) return step; if (unlock(game, there, size, PROT_READ | PROT_WRITE | PROT_EXEC, &was) != 0) { *detail = 0x100 | was; return HOOK_CODE; } }
    ours_too.from = there - 64; ours_too.to = there + size + 64; uint64_t notes = among(game, data_in, PROT_WRITE, sizeof(s), 0, &step, detail); if (!notes) { notes = among(game, open, PROT_READ, sizeof(s), 0, &step, detail); if (notes && unlock(game, notes, sizeof(s), PROT_READ | PROT_WRITE, &was) != 0) notes = 0; }
    ours_too.from = ours_too.to = 0; if (!notes) return step == HOOK_BIG ? HOOK_DATA : step;
    memcpy(code, __start_vey_guard, size); for (size_t b = 0; b + 8 <= size; ++b) { uint64_t v; memcpy(&v, code + b, 8); if (v == PLACEHOLDER) { memcpy(code + b, &notes, 8); ++marks; } }
    *detail = marks; if (marks != 1) return HOOK_BIG;
    s.code = there + ((uint64_t)(uintptr_t)guard_first - (uint64_t)(uintptr_t)__start_vey_guard);
    *detail = 0; if (put(game, notes, &s, sizeof(s)) != 0 || put(game, there, code, size) != 0) return HOOK_WRITE;
    *guard = notes; return HOOK_IN;
}
static int guard_get(pid_t game, uint64_t guard, struct guard *s) { return guard && hook_alive(game) && get(game, guard, s, sizeof(*s)) == 0 && s->magic == GUARD_MAGIC; }
int hook_guard_set(pid_t game, uint64_t guard, uint64_t slot, uint64_t to) {
    struct guard s; uint64_t now = 0; if (!guard_get(game, guard, &s) || put(game, guard + offsetof(struct guard, to), &to, 8) != 0) return -1;
    if (!s.fn_flex) { static const char *const kernel[] = { "libkernel.sprx", "libkernel_sys.sprx", "libkernel_web.sprx", NULL }; s.fn_flex = function(game, kernel, "sceKernelMapFlexibleMemory"); put(game, guard + offsetof(struct guard, fn_flex), &s.fn_flex, 8); }
    if (get(game, slot, &now, 8) != 0 || now != to) return -1;
    return put(game, slot, &s.code, 8);
}
int hook_guard_at(pid_t game, uint64_t guard) { struct guard s; return guard_get(game, guard, &s) ? (int)s.state : GUARD_LEFT; }
int hook_guard_room(pid_t game, uint64_t guard, uint64_t *room) {
    struct guard s; const uint32_t ask = GUARD_ASKED; if (!guard_get(game, guard, &s) || s.state != GUARD_HOLDS || !s.fn_flex || put(game, guard + offsetof(struct guard, state), &ask, 4) != 0) return 0;
    for (int i = 0; i < 200; ++i) { if (!guard_get(game, guard, &s) || s.state == GUARD_HAS_ROOM) break; usleep(500); }
    if (s.state != GUARD_HAS_ROOM || !guard_get(game, guard, &s) || s.said ||       /* (once more: the first look may have come while it was still writing, and a place read before it was there) */
        !s.at || s.at & 0x3fff) return 0;
    if (kernel_mprotect(game, (intptr_t)s.at, HOOK_ASK_BYTES, PROT_READ | PROT_WRITE | PROT_EXEC) != 0 || !(kernel_get_vmem_protection(game, (intptr_t)s.at, HOOK_ASK_BYTES) & PROT_EXEC)) return 0;
    *room = s.at; return 1;
}
int hook_guard_go(pid_t game, uint64_t guard, uint64_t slot) {
    struct guard s; const uint32_t on = GUARD_OPEN; uint64_t now = 0; int e = 0; if (!guard_get(game, guard, &s)) return -1;
    if (s.to && get(game, slot, &now, 8) == 0 && now == s.code) e = put(game, slot, &s.to, 8);
    return put(game, guard + offsetof(struct guard, state), &on, 4) | e;
}
void hook_guard_clean(pid_t game, uint64_t guard) {
    struct guard s; static const unsigned char none[512]; const size_t size = (size_t)(__stop_vey_guard - __start_vey_guard); if (!guard_get(game, guard, &s) || s.state == GUARD_HOLDS || s.state == GUARD_ASKED || s.state == GUARD_HAS_ROOM) return;
    usleep(20000); put(game, s.code - ((uint64_t)(uintptr_t)guard_first - (uint64_t)(uintptr_t)__start_vey_guard), none, size); put(game, guard, none, sizeof(s));       /* (by then its thread is long out of it) */
}
static int all_to(pid_t game, const uint64_t slots[HOOK_SLOTS], uint64_t to) { int e = 0; for (int i = 0; i < HOOK_SLOTS && slots[i]; ++i) e |= put(game, slots[i], &to, 8); return e; }
int hook_ask(pid_t game, const struct hook_place *at, uint64_t *asker, int *detail) {
    static const char *const kernel[] = { "libkernel.sprx", "libkernel_sys.sprx", "libkernel_web.sprx", NULL }, *const video[] = { "libSceVideoOut.sprx", NULL };
    const size_t size = (size_t)(__stop_vey_ask - __start_vey_ask); unsigned char code[512]; struct asker s; int step = HOOK_BIG, marks = 0; *detail = (int)size; memset(&s, 0, sizeof(s)); if (size > sizeof(code)) return HOOK_BIG;
    s.was = s.go = given(game, at->slot[3], video, "sceVideoOutRegisterBuffers"); s.fn_flex = function(game, kernel, "sceKernelMapFlexibleMemory"); s.fn_sleep = function(game, kernel, "sceKernelUsleep"); *detail = (s.was ? 0 : 1) | (s.fn_flex ? 0 : 2) | (s.fn_sleep ? 0 : 4); if (*detail) return HOOK_FUNCTIONS;
    const uint64_t there = among(game, at->code, PROT_EXEC, size, 1, &step, detail), notes = there ? among(game, at->data, PROT_WRITE, sizeof(s), 0, &step, detail) : 0; if (!notes) return step;
    memcpy(code, __start_vey_ask, size); for (size_t b = 0; b + 8 <= size; ++b) { uint64_t v; memcpy(&v, code + b, 8); if (v == PLACEHOLDER) { memcpy(code + b, &notes, 8); ++marks; } }
    *detail = marks; if (marks != 1) return HOOK_BIG;
    *detail = 0; if (put(game, notes, &s, sizeof(s)) != 0 || put(game, there, code, size) != 0) return HOOK_WRITE;
    if (all_to(game, at->slot[3], there + ((uint64_t)(uintptr_t)ask_buffers - (uint64_t)(uintptr_t)__start_vey_ask))) { *detail = all_to(game, at->slot[3], s.was); return HOOK_SET; }
    *asker = notes; return HOOK_IN;
}
int hook_asked(pid_t game, const struct hook_place *at, uint64_t asker, uint64_t *room) {
    struct asker s; if (get(game, asker, &s, sizeof(s)) != 0 || !s.state || get(game, asker, &s, sizeof(s)) != 0) return 0;      /* (twice: the first look may have come while it was still writing) */
    if (all_to(game, at->slot[3], s.was)) return -1;
    if (s.state != 1 || s.at & 0x3fff) return -1;
    if (kernel_mprotect(game, (intptr_t)s.at, HOOK_ASK_BYTES, PROT_READ | PROT_WRITE | PROT_EXEC) != 0 || !(kernel_get_vmem_protection(game, (intptr_t)s.at, HOOK_ASK_BYTES) & PROT_EXEC)) return -1;
    *room = s.at; return 1;
}
int hook_go(pid_t game, const struct hook_place *at, uint64_t asker) {
    const uint32_t on = 2; uint64_t to = 0; if (get(game, at->slot[3][0], &to, 8) != 0 || !to) return -1;
    return put(game, asker + offsetof(struct asker, go), &to, 8) != 0 ? -1 : put(game, asker + offsetof(struct asker, state), &on, 4);
}
int hook_look(pid_t game, uint64_t data, struct hook *out) { return hook_alive(game) && get(game, data, out, sizeof(*out)) == 0 && out->magic == HOOK_MAGIC; }
int hook_send(pid_t game, uint64_t data, size_t at, const void *from, size_t size) {
    struct hook h; return at + size <= sizeof(h) && hook_look(game, data, &h) ? put(game, data + at, from, size) : -1;
}
int hook_get(pid_t pid, uint64_t at, void *to, size_t size) { return get(pid, at, to, size); }
int hook_put(pid_t pid, uint64_t at, const void *from, size_t size) { return put(pid, at, from, size); }
uint64_t hook_space(pid_t pid, const struct hook_room *rooms, int right, size_t need, int code, int *detail) { int step; if (code) seen[0] = 0; return among(pid, rooms, right, need, code, &step, detail); }
