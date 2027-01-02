/* What VeyAmux and its helper agree on. One request a connection, on 127.0.0.1 only:
 *   HELLO          -> "OK 0 veyamuxd <version>"
 *   LIST           -> "OK <bytes>", then a line a game: "<title id> \t <name> \t <picture bytes> \t game \t <last played> \t <attribute3>" ("app": a
 *                     media app; last played: when its save was written, seconds since 1970, 0: unknown; attribute3: from
 *                     param.json, -1: not there)
 *   ICON <id>      -> "OK <bytes>", then the PNG
 *   LAUNCH <id>    -> "OK 0": the game starts as soon as VeyAmux has closed itself. A PS5 game gets a screen of 120 Hz with a variable refresh rate; nothing else in it is touched
 *   LAUNCH <id> FG -> the same, with frame generation (veyamuxd.c)
 *   LAUNCH <id> FGS, SGS -> in a PS4 game: frame generation and its pictures made as large as a 4K screen (SGSR 1), or only that
 *   ... FG+, ... CRT<n>+ -> the same, with a small panel over the picture: the game's pictures a second, all that are shown, and how evenly they come
 *   LAUNCH <id> CRT<1 to 5> -> the same, with an old screen instead (the numbers are app/crt_looks.h's): one or the other, never both
 *   NEXHEN AUTO, OFF -> "OK 0 there" or "OK 0 gone": whether nexHEN runs beside us (nexhen.h), and whether to mind it
 *   STOP           -> "OK 0", and the helper ends, so that a newer one can take its place
 * An error is "ERR <why>". */
#pragma once
#define VEYD_PORT 9271
#define VEYD_TITLE 9u
#define VEYD_LOADER_PORT 9021   /* the console's ELF loader */
#define VEYD_SELF "PPSA99271"
#define VEYD_VERSION "0.49"                        /* raise it whenever the helper changes, so VeyAmux loads the new helper */
#define VEYD_MAX_BODY (16u * 1024u * 1024u)
enum { OLD_FRAMES = 1, OLD_LARGE = 2, OLD_SCREEN = 4, OLD_ONLY = 8 };      /* what a PS4 game starts with: frame generation, large pictures; a screen of 120 Hz, and nothing but that (hook.h: want) */
/* PS4 or PS5? By the beginning of the title id (playstationdev.wiki, psdevwiki.com) */
static inline int veyd_ps4(const char *id) { static const char ps5[4][5] = { "PPSA", "ECAS", "ELAS", "ELJM" }; for (int k = 0; k < 4; ++k) if (id[0] == ps5[k][0] && id[1] == ps5[k][1] && id[2] == ps5[k][2] && id[3] == ps5[k][3]) return 0; return 1; }
