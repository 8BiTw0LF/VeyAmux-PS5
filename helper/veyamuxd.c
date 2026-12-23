/* veyamuxd - VeyAmux's helper on the console: a payload that lists the installed games, hands over their pictures and
 * starts the one picked in VeyAmux (helper/protocol.h). It answers only this console, reads only the console's own list of
 * installed titles (/user/app, /user/appmeta), changes nothing, and starts a game the way the home screen does: a game the
 * console will not start is not started.
 *
 * On a PC (VEYD_HOST) it serves a folder made like the console's, for tests.
 *
 * Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later */
#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include "protocol.h"

static const char *root = "";                       /* "" on the console */
static char pending[VEYD_TITLE + 1];                /* the game to start when VeyAmux is gone */
static int pending_ticks;

static void note(const char *format, ...) __attribute__((format(printf, 1, 2)));
static void note(const char *format, ...) { va_list a; va_start(a, format); printf("[veyamuxd] "); vprintf(format, a); printf("\n"); va_end(a); fflush(stdout); }

#ifndef VEYD_HOST
/* libSceSystemService and libSceUserService, through the SDK's stubs */
typedef struct { uint32_t size; int32_t user_id; uint32_t app_opt; uint64_t crash_report; uint64_t check_flag; } launch_param;
extern int sceUserServiceInitialize(void *);
extern int sceUserServiceGetForegroundUser(int *);
extern uint32_t sceLncUtilGetAppIdOfRunningBigApp(void);
extern int sceLncUtilGetAppTitleId(uint32_t, char *);
extern int sceLncUtilLaunchApp(const char *, const char *argv[], launch_param *);
static int running(char *id, size_t size) {
    char buffer[64] = { 0 }; const uint32_t app = sceLncUtilGetAppIdOfRunningBigApp();
    id[0] = 0;
    if (app == 0 || app == 0xffffffffu || sceLncUtilGetAppTitleId(app, buffer) != 0) return 0;
    snprintf(id, size, "%.31s", buffer);
    return 1;
}
static int launch(const char *id) {
    int user = -1; launch_param p; memset(&p, 0, sizeof(p));
    if (sceUserServiceGetForegroundUser(&user) != 0) return -1;
    p.size = (uint32_t)sizeof(p); p.user_id = user;
    return sceLncUtilLaunchApp(id, NULL, &p);
}
#else
static int running(char *id, size_t size) { (void)size; id[0] = 0; return 0; }
static int launch(const char *id) { note("would start %s", id); return 0; }
#endif

static int valid(const char *id) {                  /* PPSA12345, CUSA12345: nothing that could leave the folder */
    if (strlen(id) != VEYD_TITLE) return 0;
    for (int i = 0; i < 9; ++i) if (i < 4 ? !isupper((unsigned char)id[i]) : !isdigit((unsigned char)id[i])) return 0;
    return 1;
}
static char *slurp(const char *path, size_t limit, size_t *size) {
    FILE *f = fopen(path, "rb"); struct stat st; char *data = NULL;
    *size = 0;
    if (!f) return NULL;
    if (fstat(fileno(f), &st) == 0 && st.st_size > 0 && (size_t)st.st_size <= limit && (data = malloc((size_t)st.st_size + 1)) != NULL) {
        *size = fread(data, 1, (size_t)st.st_size, f); data[*size] = 0;
    }
    fclose(f);
    return data;
}

/* a JSON string's text from its opening quote; control characters and quotes made harmless */
static int json_text(const char *at, char *out, size_t size) {
    size_t n = 0;
    if (*at++ != '"') return 0;
    while (*at && *at != '"' && n + 5 < size) {
        unsigned c = (unsigned char)*at++;
        if (c == '\\') {
            c = (unsigned char)*at; if (c) ++at;
            if (c == 'u') {
                unsigned v = 0; int i = 0;
                for (; i < 4 && isxdigit((unsigned char)*at); ++i, ++at) v = v * 16 + (unsigned)(isdigit((unsigned char)*at) ? *at - '0' : (tolower((unsigned char)*at) - 'a' + 10));
                if (i < 4 || (v >= 0xD800 && v < 0xE000)) c = '?';
                else if (v < 0x80) c = v;
                else if (v < 0x800) { out[n++] = (char)(0xC0 | v >> 6); c = 0x80 | (v & 63); }
                else { out[n++] = (char)(0xE0 | v >> 12); out[n++] = (char)(0x80 | (v >> 6 & 63)); c = 0x80 | (v & 63); }
            } else if (c != '"' && c != '\\' && c != '/') c = ' ';
        }
        out[n++] = c < 32 ? ' ' : (char)c;
    }
    out[n] = 0;
    return n > 0;
}
static const char *json_value(const char *text, const char *key) {   /* after "key" : */
    char quoted[64]; const char *at = text;
    snprintf(quoted, sizeof(quoted), "\"%s\"", key);
    while ((at = strstr(at, quoted)) != NULL) {
        at += strlen(quoted); while (isspace((unsigned char)*at)) ++at;
        if (*at == ':') { ++at; while (isspace((unsigned char)*at)) ++at; return at; }
    }
    return NULL;
}
static int name_from_json(const char *text, char *out, size_t size) {      /* the default language's titleName */
    const char *params = json_value(text, "localizedParameters"), *at; char language[32];
    if (params && (at = json_value(params, "defaultLanguage")) != NULL && json_text(at, language, sizeof(language)) &&
        (at = json_value(params, language)) != NULL && (at = json_value(at, "titleName")) != NULL && json_text(at, out, size)) return 1;
    return (at = json_value(text, "titleName")) != NULL && json_text(at, out, size);
}
static uint32_t u16(const unsigned char *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t u32(const unsigned char *p) { return u16(p) | u16(p + 2) << 16; }
static int name_from_sfo(const unsigned char *d, size_t n, char *out, size_t size) {  /* a PS4 game's param.sfo: TITLE */
    if (n < 20 || memcmp(d, "\0PSF", 4) != 0) return 0;
    const size_t keys = u32(d + 8), values = u32(d + 12), count = u32(d + 16);
    for (size_t i = 0; i < count && i < 512 && 20 + (i + 1) * 16 <= n; ++i) {
        const unsigned char *e = d + 20 + i * 16; const size_t key = keys + u16(e), length = u32(e + 4), value = values + u32(e + 12);
        if (key + 6 > n || memcmp(d + key, "TITLE", 6) != 0 || length == 0 || value > n || length > n - value) continue;
        size_t k = 0; for (; k + 1 < length && k + 1 < size && d[value + k]; ++k) out[k] = d[value + k] < 32 ? ' ' : (char)d[value + k];
        out[k] = 0;
        return k > 0;
    }
    return 0;
}

static const char *const metas[] = { "/user/appmeta", "/user/appmeta/external", "/system_data/priv/appmeta", "/system_data/priv/appmeta/external" };
static int meta_file(const char *id, const char *file, char *path, size_t size) {
    struct stat st;
    for (size_t i = 0; i < sizeof(metas) / sizeof(metas[0]); ++i) {
        snprintf(path, size, "%s%s/%s/%s", root, metas[i], id, file);
        if (stat(path, &st) == 0 && st.st_size > 0) return (int)(st.st_size > 0x7fffffff ? 0 : st.st_size);
    }
    return 0;
}
static void game_name(const char *id, char *out, size_t size) {
    char path[512]; size_t n; char *data; int ok = 0;
    if (meta_file(id, "param.json", path, sizeof(path)) && (data = slurp(path, 4u << 20, &n)) != NULL) { ok = name_from_json(data, out, size); free(data); }
    if (!ok && meta_file(id, "param.sfo", path, sizeof(path)) && (data = slurp(path, 4u << 20, &n)) != NULL) { ok = name_from_sfo((unsigned char *)data, n, out, size); free(data); }
    if (!ok) snprintf(out, size, "%s", id);
}

static void answer(int client, const char *head, const char *body, size_t size) {
    size_t sent = 0; const size_t n = strlen(head);
    if (send(client, head, n, 0) != (ssize_t)n) return;
    while (sent < size) { const ssize_t r = send(client, body + sent, size - sent, 0); if (r <= 0) return; sent += (size_t)r; }
}
static int by_name(const void *a, const void *b) { return strcasecmp((const char *)a + 16, (const char *)b + 16); }
static void list(int client) {
    static const char *const places[] = { "/user/app", "/mnt/ext0/user/app", "/mnt/ext1/user/app" };
    enum { ROW = 256, MOST = 2000 };
    char *rows = malloc((size_t)ROW * MOST), *text = malloc((size_t)(ROW + 32) * MOST); size_t count = 0, n = 0;
    if (!rows || !text) { free(rows); free(text); answer(client, "ERR out of memory\n", NULL, 0); return; }
    for (size_t p = 0; p < sizeof(places) / sizeof(places[0]); ++p) {
        char path[256]; DIR *dir; struct dirent *e;
        snprintf(path, sizeof(path), "%s%s", root, places[p]);
        if ((dir = opendir(path)) == NULL) continue;
        while ((e = readdir(dir)) != NULL && count < MOST) {
            size_t i = 0;
            if (!valid(e->d_name) || (strncmp(e->d_name, "PPSA", 4) != 0 && strncmp(e->d_name, "CUSA", 4) != 0) || strcmp(e->d_name, VEYD_SELF) == 0) continue;   /* games, and not VeyAmux itself */
            while (i < count && strcmp(rows + i * ROW, e->d_name) != 0) ++i;
            if (i < count) continue;                /* (listed already) */
            snprintf(rows + count * ROW, 16, "%.9s", e->d_name); game_name(e->d_name, rows + count * ROW + 16, ROW - 16); ++count;
        }
        closedir(dir);
    }
    qsort(rows, count, ROW, by_name);
    for (size_t i = 0; i < count; ++i) {
        char path[512]; const char *id = rows + i * ROW;
        n += (size_t)snprintf(text + n, ROW + 32, "%s\t%s\t%d\n", id, id + 16, meta_file(id, "icon0.png", path, sizeof(path)));
    }
    char head[32]; snprintf(head, sizeof(head), "OK %zu\n", n);
    answer(client, head, text, n);
    free(rows); free(text);
}

static void serve(int client) {
    char line[128]; size_t n = 0; struct timeval tv = { 5, 0 };
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)); setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    while (n + 1 < sizeof(line)) { if (recv(client, line + n, 1, 0) != 1) return; if (line[n] == '\n') break; ++n; }
    line[n] = 0; if (n && line[n - 1] == '\r') line[n - 1] = 0;
    char *id = strchr(line, ' '); if (id) *id++ = 0;
    if (strcmp(line, "HELLO") == 0) answer(client, "OK 0 veyamuxd " VEYD_VERSION "\n", NULL, 0);
    else if (strcmp(line, "LIST") == 0) list(client);
    else if (!id || !valid(id)) answer(client, "ERR not a request\n", NULL, 0);
    else if (strcmp(line, "ICON") == 0) {
        char path[512], head[32]; size_t size; char *data;
        if (!meta_file(id, "icon0.png", path, sizeof(path)) || (data = slurp(path, VEYD_MAX_BODY, &size)) == NULL) { answer(client, "ERR no picture\n", NULL, 0); return; }
        snprintf(head, sizeof(head), "OK %zu\n", size); answer(client, head, data, size); free(data);
    } else if (strcmp(line, "LAUNCH") == 0) {
        snprintf(pending, sizeof(pending), "%s", id); pending_ticks = 0;
        answer(client, "OK 0\n", NULL, 0); note("%s starts when VeyAmux has closed", id);
    } else answer(client, "ERR not a request\n", NULL, 0);
}

int main(int argc, char **argv) {
    signal(SIGPIPE, SIG_IGN); signal(SIGHUP, SIG_IGN);
#ifdef VEYD_HOST
    if (argc > 1) root = argv[1];
#else
    (void)argc; (void)argv; sceUserServiceInitialize(NULL);
#endif
    const int s = socket(AF_INET, SOCK_STREAM, 0), yes = 1; struct sockaddr_in a; memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET; a.sin_port = htons(VEYD_PORT); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof(a)) != 0 || listen(s, 4) != 0) { note("port %d: %s (already running?)", VEYD_PORT, strerror(errno)); return 1; }
    note("version " VEYD_VERSION " answers on 127.0.0.1:%d", VEYD_PORT);
    for (;;) {
        fd_set set; struct timeval tv = { 0, 250000 }; FD_ZERO(&set); FD_SET(s, &set);
        if (select(s + 1, &set, NULL, NULL, &tv) > 0) { const int c = accept(s, NULL, NULL); if (c >= 0) { serve(c); close(c); } }
        if (pending[0]) {                           /* wait until nothing runs in front, at most 20 s */
            char id[32];
            if (!running(id, sizeof(id)) && ++pending_ticks >= 2) { note("start %s: 0x%08x", pending, (unsigned)launch(pending)); pending[0] = 0; }
            else if (id[0] && ++pending_ticks > 80) { note("%s still runs: %s is not started", id, pending); pending[0] = 0; }
        }
    }
}
