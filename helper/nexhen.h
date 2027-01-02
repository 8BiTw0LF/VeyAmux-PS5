/* nexHEN (ItsJokerZz, GPL-3.0-or-later; docs/ipc.md and docs/configuration.md say how it is spoken to), when it runs beside VeyAmux. Both would change how the same game starts, so VeyAmux steps aside where
 * nexHEN has something to do there, and has nexHEN's own 120 Hz off for as long as a game started from VeyAmux runs: that one takes the place of a call VeyAmux needs, and VeyAmux does it itself.
 * Only asked by its own commands; nothing of nexHEN is changed. Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#ifndef NEXHEN_PORT
#define NEXHEN_PORT 9030                            /* only programs on the console can reach it */
#endif
#define NEXHEN_MARK "/data/veyamux/nexhen_120hz"    /* there: its 120 Hz was on, and is to be again */
static int nexhen_auto = 1;
static FILE *nexhen_file(const char *name) {        /* (a title sees /data, others see /user/data) */
    static const char *const places[] = { "/data/nexHEN/", "/user/data/nexHEN/" }; char path[256]; FILE *f = NULL;
    for (int i = 0; i < 2 && !f; ++i) { snprintf(path, sizeof(path), "%s%s%s", root, places[i], name); f = fopen(path, "r"); } return f;
}
/* one command: its answer's status, -1: nobody answers. text NULL: only whether it is there */
static int nexhen_say(uint32_t command, const char *text, int flag) {
    const int s = socket(AF_INET, SOCK_STREAM, 0); if (s < 0) return -1;
    struct timeval tv = { 2, 0 }; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    struct sockaddr_in a; memset(&a, 0, sizeof(a)); a.sin_family = AF_INET; a.sin_port = htons(NEXHEN_PORT); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int said = -1;
    if (connect(s, (struct sockaddr *)&a, sizeof(a)) == 0) {
        unsigned char b[64], back[4]; const size_t n = text ? strlen(text) : 0; size_t got = 0; said = 0;
        if (text && n <= 40) {
            const unsigned char head[9] = { (unsigned char)(command >> 24), (unsigned char)(command >> 16), (unsigned char)(command >> 8), (unsigned char)command, 3, 0, 0, 0, (unsigned char)n };
            memcpy(b, head, 9); memcpy(b + 9, text, n); b[9 + n] = 2; b[10 + n] = (unsigned char)(flag != 0); said = -1;
            if (send(s, b, 11 + n, 0) == (ssize_t)(11 + n)) { shutdown(s, SHUT_WR); while (got < 4) { const ssize_t r = recv(s, back + got, 4 - got, 0); if (r <= 0) break; got += (size_t)r; } if (got == 4) said = back[0] | back[1] | back[2] ? 255 : back[3]; }
        }
    }
    close(s); return said;
}
static int nexhen_there(void) { FILE *const f = nexhen_file("config.ini"); if (!f) return 0; fclose(f); return nexhen_say(0, NULL, 0) == 0; }
static int nexhen_120(void) {
    FILE *const f = nexhen_file("config.ini"); char line[512], value[16]; int on = 0; if (!f) return 0;
    while (fgets(line, sizeof(line), f)) if (sscanf(line, " video.120hz = %15[a-zA-Z0-9]", value) == 1) on = !strcmp(value, "true") || !strcmp(value, "1") || !strcmp(value, "on") || !strcmp(value, "yes");
    fclose(f); return on;
}
/* does it start something in this game itself: a plugin that loads on its own, or a patch? Then the start is its */
static int nexhen_starts(const char *id) {
    char line[1024]; int found = 0, here = 0, listed = 0; FILE *f = nexhen_file("plugins.ini");
    while (f && !found && fgets(line, sizeof(line), f)) {
        char *s = line + strspn(line, " \t\xef\xbb\xbf"); s[strcspn(s, "\r\n;#")] = 0; if (!*s) continue;
        if (*s == '[') { if (listed) here = listed = 0; here |= !strncmp(s, "[DEFAULT]", 9) || (!strncmp(s + 1, id, VEYD_TITLE) && s[1 + VEYD_TITLE] == ']'); } else { listed = 1; found = here && strstr(s, "?autoload"); }
    }
    if (f) fclose(f);
    snprintf(line, sizeof(line), "%s/system_tmp/nexHEN/patches.txt", root); f = found ? NULL : fopen(line, "r");
    while (f && !found && fgets(line, sizeof(line), f)) found = strlen(line) > 17 + VEYD_TITLE && line[16] == ' ' && !strncmp(line + 17, id, VEYD_TITLE) && line[17 + VEYD_TITLE] == ' ';
    if (f) fclose(f);
    return found;
}
static void nexhen_mark(char path[256]) { snprintf(path, 256, "%s" NEXHEN_MARK, root); }
/* before a game: 1: its 120 Hz was on, and is off now; it takes a moment for that */
static int nexhen_quiet(void) {
    char path[256]; if (!nexhen_auto || !nexhen_there() || !nexhen_120()) return 0;
    nexhen_mark(path); FILE *const f = fopen(path, "w"); if (!f) return 0;      /* (first the note, so that it is never forgotten) */
    fclose(f); const int said = nexhen_say(3, "video.120hz", 0); note("nexHEN: its 120 Hz is off while the game runs: %d", said); if (said == 0) return 1;
    unlink(path); return 0;
}
/* after it, and when the helper begins. 0: there is nothing to put back, or it is done */
static int nexhen_back(void) {
    char path[256]; struct stat st; nexhen_mark(path); if (stat(path, &st) != 0) return 0;
    const int said = nexhen_say(3, "video.120hz", 1); if (said < 0) return 1;        /* (it does not run right now) */
    note("nexHEN: its 120 Hz is on again: %d", said); unlink(path); return 0;
}
