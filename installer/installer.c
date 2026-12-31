/* VeyAmux-Installer - a payload that puts the newest VeyAmux in /data/homebrew/PPSA99271, new or over an older one.
 *
 * It takes, in this order:
 *   1. a VeyAmux-PS5-*.zip on a USB drive or in /data, if it is newer than what is installed. Nothing goes on the network then.
 *   2. the newest release on GitHub, over HTTPS with certificate checks, and only if the file has the SHA-256
 *      GitHub gives for it.
 * With test versions on (VeyAmux' settings), the rolling pre-release "debug-build" counts too.
 *
 * VeyAmux may be open meanwhile: it starts this program itself (Settings -> Update), follows it over 127.0.0.1 (progress.h) and
 * closes when all is ready; the files then take their place, and VeyAmux is opened again.
 *
 * Everything is unpacked and checked beside the old version first; then each file takes its place. The folder itself stays (a
 * loader may have it mounted), and so does everything in it that is not VeyAmux's. No other folder is written to than
 * /data/homebrew/PPSA99271 and /data/veyamux.
 *
 * On a PC (VEYI_HOST) it works in a folder made like the console's, for tests.
 *
 * Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later */
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>
#include <stdatomic.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <curl/curl.h>

#include "miniz/miniz.h"
#include "progress.h"
#include "sha256.h"
#include "texts.h"

#define TITLE "PPSA99271"
#ifndef VEYI_API
#define VEYI_API "https://api.github.com/repos/8BiTw0LF/VeyAmux-PS5/releases/latest"
#endif
#define MAX_ZIP (1024ull << 20)
#define MAX_UNPACKED (4096ull << 20)
#define MAX_FILES 20000u
enum { PATHS = 1024 };

static const char *root = "";                       /* "" on the console */
static const char *api = VEYI_API;
static int lang;
static FILE *logfile;

static _Atomic int stage = VEYU_CHECKING, percent, reason, asked, wants_tests = -1;    /* what VeyAmux is told, and what it said */
static char stage_version[48];                      /* written before the stage that shows it */

typedef struct { unsigned v[3]; unsigned long long build; } version;      /* build: when that package was made, 0 if it does not say */

/* ---- what people see */
static void note(const char *format, ...) __attribute__((format(printf, 1, 2)));
static void note(const char *format, ...) {
    char text[1400]; va_list a; va_start(a, format); vsnprintf(text, sizeof(text), format, a); va_end(a);
    printf("[installer] %s\n", text); fflush(stdout);
    if (logfile) { fprintf(logfile, "%s\n", text); fflush(logfile); }
}

#ifndef VEYI_HOST
typedef struct { char unused[45]; char message[3075]; } notification;
extern int sceKernelSendNotificationRequest(int, notification *, size_t, int);
extern int sceSystemServiceParamGetInt(int, int *);
extern uint32_t sceLncUtilGetAppIdOfRunningBigApp(void);
extern int sceLncUtilGetAppTitleId(uint32_t, char *);
typedef struct { uint32_t size; int32_t user_id; uint32_t app_opt; uint64_t crash_report; uint64_t check_flag; } launch_param;
extern int sceLncUtilLaunchApp(const char *, const char *argv[], launch_param *);
extern int sceUserServiceInitialize(void *);
extern int sceUserServiceGetForegroundUser(int *);
static void open_again(void) {
    int user = -1; launch_param p; memset(&p, 0, sizeof(p)); sceUserServiceInitialize(NULL);
    const int e = sceUserServiceGetForegroundUser(&user); p.size = (uint32_t)sizeof(p); p.user_id = user;
    note("VeyAmux opens again: %08x %08x", (unsigned)e, e == 0 ? (unsigned)sceLncUtilLaunchApp(TITLE, NULL, &p) : 0u);
}

static void toast(const char *text) { notification n; memset(&n, 0, sizeof(n)); snprintf(n.message, sizeof(n.message), "%s", text); sceKernelSendNotificationRequest(0, &n, sizeof(n), 0); }
static int console_language(void) {                 /* the console's own setting -> texts.h' order */
    int v = -1;
    if (sceSystemServiceParamGetInt(1, &v) != 0) return 0;
    switch (v) { case 14: return 1; case 4: return 2; case 3: case 20: return 3; case 2: case 22: return 4; case 13: return 5; case 15: return 6; case 8: return 7; default: return 0; }
}
static int is_running(void) {
    char id[64] = { 0 }; const uint32_t app = sceLncUtilGetAppIdOfRunningBigApp();
    return app != 0 && app != 0xffffffffu && sceLncUtilGetAppTitleId(app, id) == 0 && strncmp(id, TITLE, 9) == 0;
}
#else
static void toast(const char *text) { printf("[toast] %s\n", text); }
static int console_language(void) { const char *l = getenv("VEYI_LANG"); return l ? atoi(l) : 0; }
static int is_running(void) { const char *f = getenv("VEYI_RUNNING"); return f && access(f, F_OK) == 0; }
static void open_again(void) { note("VeyAmux opens again"); }
#endif

/* ---- the network: libcurl and mbedTLS with Mozilla's certificates (installer/net.sh, cacert.pem). The console's own library
 * refuses every connection a payload makes. */
extern const unsigned char kCertificates[]; extern const unsigned long kCertificatesSize;
#ifdef VEYI_HOST
static char dns_report[1];
static void dns_start(void) { }
#else
extern char dns_report[]; extern void dns_start(void);          /* dns_ps5.c */
#endif
static char trouble[500];                           /* why the last fetch failed, for the screen */
typedef struct { int fd; uint64_t left; int full; } receiver;
static int along(void *u, curl_off_t all, curl_off_t now, curl_off_t a, curl_off_t b) { (void)u; (void)a; (void)b; if (stage == VEYU_DOWNLOADING && all > 0) percent = (int)(now * 100 / all); return 0; }
static size_t receive(char *data, size_t one, size_t n, void *u) {
    receiver *r = u; n *= one; if (n > r->left) return 0; r->left -= n;
    for (size_t done = 0; done < n;) { const ssize_t w = write(r->fd, data + done, n - done); if (w <= 0) { r->full = 1; return 0; } done += (size_t)w; }
    return n;
}
/* The status, or -1 when there was no whole answer. */
static int fetch(const char *url, int fd, uint64_t limit) {
    long status = 0; char error[CURL_ERROR_SIZE] = ""; CURLcode e = CURLE_FAILED_INIT;
    for (int attempt = 0; attempt < 3; ++attempt) {
        if (attempt) { sleep(1); if (ftruncate(fd, 0) != 0 || lseek(fd, 0, SEEK_SET) != 0) break; }
        CURL *c = curl_easy_init(); if (!c) break;
        receiver r = { fd, limit, 0 }; struct curl_blob ca = { (void *)(uintptr_t)kCertificates, kCertificatesSize, CURL_BLOB_NOCOPY };
        const char *schemes = "https";
#ifdef VEYI_HOST
        schemes = "http,https"; const char *own = getenv("VEYI_CA"); if (own) curl_easy_setopt(c, CURLOPT_CAINFO, own); else
#endif
        curl_easy_setopt(c, CURLOPT_CAINFO_BLOB, &ca);
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L); curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
        curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, schemes); curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, schemes);
        curl_easy_setopt(c, CURLOPT_URL, url); curl_easy_setopt(c, CURLOPT_USERAGENT, "VeyAmux-Installer");
        curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L); curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L); curl_easy_setopt(c, CURLOPT_FAILONERROR, 0L);
        curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L); curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 60L);
        curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1L); curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 30L);
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, receive); curl_easy_setopt(c, CURLOPT_WRITEDATA, &r); curl_easy_setopt(c, CURLOPT_ERRORBUFFER, error);
        curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L); curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, along);
        e = curl_easy_perform(c); status = 0; curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status); curl_easy_cleanup(c);
        if (e == CURLE_OK) { if (status != 200) snprintf(trouble, sizeof(trouble), "HTTP %ld", status); return (int)status; }
        note("network: %s (curl %d)", error[0] ? error : curl_easy_strerror(e), (int)e);
        const int lookup = e == CURLE_COULDNT_RESOLVE_HOST || e == CURLE_OPERATION_TIMEDOUT;
        snprintf(trouble, sizeof(trouble), "curl %d: %.70s %.380s", (int)e, curl_easy_strerror(e), lookup ? dns_report : "");
        if (lookup && dns_report[0]) note("lookup: %s", dns_report);
        if (r.full || e == CURLE_WRITE_ERROR) break;
    }
    return -1;
}

static void say(int text, const char *with) {
    char out[600]; snprintf(out, sizeof(out), "VeyAmux: "); size_t n = strlen(out);
    for (const char *p = kTexts[text][lang]; *p && n < sizeof(out) - 64; ++p) {
        if (*p == '#') n += (size_t)snprintf(out + n, sizeof(out) - n, "%.60s", with ? with : ""); else { out[n++] = *p; out[n] = 0; }
    }
    note("%s", out); toast(out);
}

/* ---- versions */
static int digits(const char **p, unsigned *out) { if (!isdigit((unsigned char)**p)) return 0; unsigned n = 0; while (isdigit((unsigned char)**p)) { if (n < 100000) n = n * 10 + (unsigned)(**p - '0'); ++*p; } *out = n; return 1; }
static int parse_version(const char *s, version *v) {             /* "0.3", "0.3.1 1766700000", "0.3.1-1766700000.zip" */
    memset(v, 0, sizeof(*v));
    if (!digits(&s, &v->v[0]) || *s != '.') return 0;
    ++s; if (!digits(&s, &v->v[1])) return 0;
    if (*s == '.' && isdigit((unsigned char)s[1])) { ++s; digits(&s, &v->v[2]); }
    if (*s == ' ' || (*s == '-' && isdigit((unsigned char)s[1]))) v->build = strtoull(s + 1, NULL, 10);
    return 1;
}
static int compare(const version *a, const version *b, int builds) {
    for (int i = 0; i < 3; ++i) if (a->v[i] != b->v[i]) return a->v[i] > b->v[i] ? 1 : -1;
    return !builds || a->build == b->build ? 0 : a->build > b->build ? 1 : -1;
}
static void show(const version *v, char out[48]) { if (v->v[2]) snprintf(out, 48, "%u.%u.%u", v->v[0], v->v[1], v->v[2]); else snprintf(out, 48, "%u.%u", v->v[0], v->v[1]); }
static int package_name(const char *n) { const size_t l = strlen(n); return l > 16 && l < 200 && strncasecmp(n, "VeyAmux-PS5-", 12) == 0 && strcasecmp(n + l - 4, ".zip") == 0; }

/* ---- files */
static int join(char out[PATHS], const char *a, const char *b) { const int n = snprintf(out, PATHS, "%s%s", a, b); return n > 0 && n < PATHS; }
static int folder(const char *p) { struct stat s; if (mkdir(p, 0777) == 0) { chmod(p, 0777); return 1; } return errno == EEXIST && stat(p, &s) == 0 && S_ISDIR(s.st_mode); }
static int folders_for(const char *base, const char *path) {      /* base/a/b for "a/b/c" */
    char p[PATHS]; const size_t b = strlen(base);
    if (!join(p, base, path)) return 0;
    for (char *s = p + b; (s = strchr(s, '/')); ++s) { *s = 0; const int ok = folder(p); *s = '/'; if (!ok) return 0; }
    return 1;
}
static void clear(const char *p) {                                /* only ever our own work folder */
    struct stat s; if (lstat(p, &s) != 0) return;
    if (S_ISDIR(s.st_mode)) {
        DIR *d = opendir(p); struct dirent *e; char c[PATHS], n[PATHS];
        if (d) { while ((e = readdir(d))) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..") && join(n, "/", e->d_name) && join(c, p, n)) clear(c); closedir(d); }
        rmdir(p);
    } else unlink(p);
}
static int hash(int fd, char hex[65]) {
    sha256 h; unsigned char out[32]; unsigned char *b = malloc(1 << 20); if (!b) return 0;
    sha256_init(&h); ssize_t n; off_t at = 0;
    while ((n = pread(fd, b, 1 << 20, at)) > 0) { sha256_add(&h, b, (size_t)n); at += n; }
    free(b); sha256_end(&h, out);
    for (int i = 0; i < 32; ++i) snprintf(hex + 2 * i, 3, "%02x", out[i]);
    return n == 0;
}

/* ---- the package: PPSA99271/... in a ZIP */
typedef struct { int fd; mz_zip_archive zip; version ver; uint64_t unpacked; } package;
static size_t zip_read(void *u, mz_uint64 at, void *to, size_t n) { size_t got = 0; while (got < n) { const ssize_t r = pread(((package *)u)->fd, (char *)to + got, n - got, (off_t)(at + got)); if (r <= 0) break; got += (size_t)r; } return got; }
/* A name inside the title's folder that cannot leave it; NULL for the rest. */
static const char *inside(const char *name) {
    if (strncmp(name, TITLE "/", 10) != 0) return NULL;
    name += 10;
    for (const char *p = name;;) {
        const char *e = strchr(p, '/'); const size_t n = e ? (size_t)(e - p) : strlen(p);
        if (n == 0) return e || p == name ? NULL : name;          /* (a folder's name ends in a slash) */
        if ((n == 1 && p[0] == '.') || (n == 2 && p[0] == '.' && p[1] == '.')) return NULL;
        for (size_t i = 0; i < n; ++i) if ((unsigned char)p[i] < 32 || p[i] == '\\' || p[i] == ':') return NULL;
        if (!e) return name;
        p = e + 1;
    }
}
static void package_close(package *p) { mz_zip_reader_end(&p->zip); if (p->fd >= 0) close(p->fd); p->fd = -1; }
static int package_open(package *p, const char *path) {
    struct stat s; memset(p, 0, sizeof(*p)); mz_zip_zero_struct(&p->zip);
    p->fd = open(path, O_RDONLY); if (p->fd < 0) return 0;
    p->zip.m_pRead = zip_read; p->zip.m_pIO_opaque = p;
    if (fstat(p->fd, &s) != 0 || !S_ISREG(s.st_mode) || (uint64_t)s.st_size > MAX_ZIP || !mz_zip_reader_init(&p->zip, (mz_uint64)s.st_size, 0)) goto bad;
    int eboot = 0, param = 0; const mz_uint n = mz_zip_reader_get_num_files(&p->zip); if (n > MAX_FILES) goto bad;
    for (mz_uint i = 0; i < n; ++i) {
        mz_zip_archive_file_stat f; if (!mz_zip_reader_file_stat(&p->zip, i, &f)) goto bad;
        if (strncmp(f.m_filename, TITLE "/", 10) != 0) continue;  /* (the guides beside the folder) */
        if (strcmp(f.m_filename, TITLE "/") == 0) continue;
        const char *name = inside(f.m_filename); if (!name || !f.m_is_supported) goto bad;
        if ((((f.m_external_attr >> 16) & 0170000) == 0120000)) goto bad;         /* no links */
        if (f.m_is_directory) continue;
        p->unpacked += f.m_uncomp_size; if (p->unpacked > MAX_UNPACKED) goto bad;
        eboot |= strcmp(name, "eboot.bin") == 0; param |= strcmp(name, "sce_sys/param.json") == 0;
        if (strcmp(name, "version.txt") == 0) {
            char t[65] = { 0 }; if (f.m_uncomp_size > 64 || !mz_zip_reader_extract_to_mem(&p->zip, i, t, 64, 0) || !parse_version(t, &p->ver)) goto bad;
        }
    }
    if (!eboot || !param) goto bad;
    if (!p->ver.build) { const char *b = strrchr(path, '/'); b = b ? b + 1 : path; if (!package_name(b) || !parse_version(b + 12, &p->ver)) goto bad; p->ver.build = 0; }
    return 1;
bad:
    package_close(p); return 0;
}

/* The newest package people have put on the console or a drive. */
static int find_package(char best[PATHS], version *ver) {
    static const char *const places[] = { "/mnt/usb#", "/mnt/usb#/veyamux", "/mnt/usb#/homebrew", "/mnt/ext#", "/mnt/ext#/homebrew", "/data", "/data/veyamux", "/data/homebrew" };
    int found = 0;
    for (size_t k = 0; k < sizeof(places) / sizeof(*places); ++k) for (int drive = 0; drive < 8; ++drive) {
        char place[PATHS], dir[PATHS], n[PATHS], path[PATHS]; char *h;
        snprintf(place, sizeof(place), "%s", places[k]);
        if ((h = strchr(place, '#'))) *h = (char)('0' + drive); else if (drive) break;
        if (!join(dir, root, place)) continue;
        DIR *d = opendir(dir); if (!d) continue;
        for (struct dirent *e; (e = readdir(d));) {
            if (!package_name(e->d_name) || !join(n, "/", e->d_name) || !join(path, dir, n)) continue;
            package p; if (!package_open(&p, path)) { note("not a whole VeyAmux package: %s", path); if (!found) found = -1; continue; }
            char v[48]; show(&p.ver, v); note("found %s: version %s, build %llu", path, v, p.ver.build);
            if (found < 1 || compare(&p.ver, ver, 1) > 0) { found = 1; *ver = p.ver; snprintf(best, PATHS, "%s", path); }
            package_close(&p);
        }
        closedir(d);
    }
    return found;
}

typedef struct { int fd; uint64_t left; } sink;
static size_t to_file(void *u, mz_uint64 at, const void *data, size_t n) {
    sink *s = u; (void)at; if (n > s->left) return 0; s->left -= n;
    for (size_t done = 0; done < n;) { const ssize_t w = write(s->fd, (const char *)data + done, n - done); if (w <= 0) return 0; done += (size_t)w; }
    return n;
}
/* The order files take their place in: the program near the end, and what makes the folder a title last of all, so that neither
 * the console nor a loader sees a new title before it is whole. */
static int turn(const char *name) { return strcmp(name, "sce_sys/param.json") == 0 ? 2 : strcmp(name, "eboot.bin") == 0; }

/* ---- VeyAmux follows along on 127.0.0.1 (progress.h) */
static void *listener(void *u) {
    const int s = (int)(intptr_t)u;
    for (;;) {
        const int c = accept(s, NULL, NULL); if (c < 0) return NULL;
        char line[64], out[160]; size_t n = 0; const struct timeval wait = { 2, 0 }; setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait)); setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &wait, sizeof(wait));
        while (n + 1 < sizeof(line) && recv(c, line + n, 1, 0) == 1 && line[n] != '\n') ++n;
        line[n] = 0;
        if (strncmp(line, "FOLLOW ", 7) == 0) {
            asked = 1; if (wants_tests < 0) wants_tests = line[7] == '1';
            const int k = snprintf(out, sizeof(out), "%d %d %d %s\n", (int)stage, (int)percent, (int)reason, stage_version[0] ? stage_version : "-"); (void)send(c, out, (size_t)k, 0);
        }
        close(c);
    }
}
static void listen_for_veyamux(void) {
    const int s = socket(AF_INET, SOCK_STREAM, 0), yes = 1; struct sockaddr_in a; pthread_t t; memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET; a.sin_port = htons(VEYU_PORT); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof(a)) != 0 || listen(s, 4) != 0 || pthread_create(&t, NULL, listener, (void *)(intptr_t)s) != 0) { note("port %d: %s", VEYU_PORT, strerror(errno)); if (s >= 0) close(s); return; }
    pthread_detach(t);
}
static int setting(const char *key) {               /* a number in VeyAmux' settings, -1 when it is not there */
    char p[PATHS], l[128]; int v = -1; const size_t k = strlen(key); if (!join(p, root, "/data/homebrew/" TITLE "/settings.txt")) return -1;
    FILE *f = fopen(p, "r"); if (!f) return -1;
    while (fgets(l, sizeof(l), f)) if (strncmp(l, key, k) == 0 && l[k] == ' ') v = atoi(l + k + 1);
    fclose(f); return v;
}

static int cmp_name(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

/* Whether VeyAmux may show HDR is written in param.json, and the console holds that against what it noted when the title was added. So an update leaves that as it is
 * (VeyAmux itself changes it when it is asked to: Settings -> HDR), and only a title that is new here has it from the start */
#define HDR_NO "\"attribute\": 0,"
#define HDR_YES "\"attribute\": 536870912,"
static char *text_of(const char *path) {
    struct stat st; char *text = NULL; FILE *f = fopen(path, "r"); if (!f) return NULL;
    if (fstat(fileno(f), &st) == 0 && st.st_size >= 0 && st.st_size < (1 << 20) && (text = calloc(1, (size_t)st.st_size + 1))) text[fread(text, 1, (size_t)st.st_size, f)] = 0;
    fclose(f); return text;
}
static int keep_hdr(const char *fresh, const char *title) {
    char a[PATHS], b[PATHS]; if (!join(a, fresh, "sce_sys/param.json") || !join(b, title, "sce_sys/param.json")) return 0;
    char *const now = text_of(a), *const before = text_of(b), *const at = now ? strstr(now, HDR_NO) : NULL; int ok = 1;
    if (at && (!before || strstr(before, HDR_YES))) { FILE *f = fopen(a, "w"); ok = f && fprintf(f, "%.*s%s%s", (int)(at - now), now, HDR_YES, at + strlen(HDR_NO)) > 0; if (f) { ok &= fflush(f) == 0 && fsync(fileno(f)) == 0; ok &= fclose(f) == 0; } }
    free(now); free(before); return ok;
}

/* 0 or the text that says what went wrong */
static int install(package *p, const char *work) {
    char fresh[PATHS], title[PATHS], a[PATHS], b[PATHS], marker[PATHS], homebrew[PATHS]; struct statvfs vfs; struct stat st;
    const mz_uint n = mz_zip_reader_get_num_files(&p->zip); int why = Text_Write; mz_uint files = 0; uint64_t unpacked = 0;
    if (!join(fresh, work, "/new/") || !join(homebrew, root, "/data/homebrew") || !join(title, homebrew, "/" TITLE "/") || !join(marker, title, "installed.txt")) return why;
    if (statvfs(work, &vfs) == 0 && (uint64_t)vfs.f_bavail * vfs.f_frsize < p->unpacked + (64ull << 20)) { note("needs %llu MB", (unsigned long long)(p->unpacked >> 20)); return Text_Room; }
    clear(fresh); if (!folder(fresh)) goto failed;
    char **names = calloc(n + 1, sizeof(*names)); if (!names) return why;

    for (mz_uint i = 0; i < n; ++i) {                             /* unpack; miniz holds every file against its checksum */
        mz_zip_archive_file_stat f; const char *name;
        if (!mz_zip_reader_file_stat(&p->zip, i, &f) || f.m_is_directory || !(name = inside(f.m_filename))) continue;
        if (strcmp(name, "installed.txt") == 0) continue;
        if (!folders_for(fresh, name) || !join(a, fresh, name)) goto failed2;
        sink s = { open(a, O_WRONLY | O_CREAT | O_EXCL, 0777), f.m_uncomp_size };
        if (s.fd < 0) goto failed2;
        errno = 0;
        const int ok = mz_zip_reader_extract_to_callback(&p->zip, i, to_file, &s, 0) && s.left == 0, full = errno == ENOSPC, synced = fsync(s.fd) == 0;
        fchmod(s.fd, 0777); close(s.fd);
        if (!ok || !synced) { note("could not unpack %s: %s", name, mz_zip_get_error_string(mz_zip_get_last_error(&p->zip))); why = full ? Text_Room : mz_zip_peek_last_error(&p->zip) == MZ_ZIP_WRITE_CALLBACK_FAILED ? Text_Write : Text_Broken; goto failed2; }
        if (!(names[files++] = strdup(name))) goto failed2;
        unpacked += f.m_uncomp_size; if (p->unpacked) percent = (int)(unpacked * 100 / p->unpacked);
    }
    qsort(names, files, sizeof(*names), cmp_name);

    if (is_running()) {                                            /* VeyAmux closes itself when it is told; else people do */
        char v[48]; show(&p->ver, v); stage = VEYU_READY; if (!asked) say(Text_Close, v);
        for (int i = 0; is_running(); ++i) { if (i >= (asked ? 90 : 900) * 4) { why = Text_Running; goto failed2; } usleep(250000); }
        sleep(2);                                                  /* (the console lets go of its files) */
    }
    stage = VEYU_PLACING;
    if (!folder(homebrew) || !folder(title) || !keep_hdr(fresh, title)) goto failed2;
    /* what the version before had and this one has not is removed below; the list goes first, so a stop halfway means "install again" */
    char *old = NULL; { FILE *f = fopen(marker, "r"); if (f) { if (fstat(fileno(f), &st) == 0 && st.st_size > 0 && st.st_size < (4 << 20) && (old = calloc(1, (size_t)st.st_size + 1))) old[fread(old, 1, (size_t)st.st_size, f)] = 0; fclose(f); } }
    if (unlink(marker) != 0 && errno != ENOENT) { free(old); goto failed2; }
    for (int t = 0; t < 3; ++t) for (mz_uint i = 0; i < files; ++i) {
        if (turn(names[i]) != t) continue;
        if (!folders_for(title, names[i]) || !join(a, fresh, names[i]) || !join(b, title, names[i]) || rename(a, b) != 0) { note("could not put %s in place: %s", names[i], strerror(errno)); free(old); goto failed2; }
    }
    if (old) {
        char *save = NULL; strtok_r(old, "\n", &save);            /* (the version) */
        for (char *l; (l = strtok_r(NULL, "\n", &save));) { char full[PATHS]; if (join(full, TITLE "/", l) && inside(full) && !bsearch(&l, names, files, sizeof(*names), cmp_name) && join(b, title, l) && lstat(b, &st) == 0 && S_ISREG(st.st_mode) && unlink(b) == 0) note("no longer used: %s", l); }
        free(old);
    }
    { char v[48], part[PATHS]; show(&p->ver, v); if (!join(part, marker, ".new")) goto failed2;
      FILE *f = fopen(part, "w"); if (!f) goto failed2;
      fprintf(f, "%s %llu\n", v, p->ver.build); for (mz_uint i = 0; i < files; ++i) fprintf(f, "%s\n", names[i]);
      int ok = fflush(f) == 0 && fsync(fileno(f)) == 0; ok &= fclose(f) == 0; chmod(part, 0666);
      if (!ok || rename(part, marker) != 0) goto failed2; }
    why = 0; note("%u files in place", files);
failed2:
    if (why == Text_Write && errno == ENOSPC) why = Text_Room;
    for (mz_uint i = 0; i < files; ++i) free(names[i]);
    free(names);
failed:
    clear(fresh); return why;
}

/* ---- the newest release. GitHub's answer: an asset is {"url", "name", ..., "digest": "sha256:...", "browser_download_url"} */
static int json_text(const char *from, const char *to, const char *key, char *out, size_t size) {
    char k[64]; snprintf(k, sizeof(k), "\"%s\"", key);
    for (const char *p = from; (p = strstr(p, k)) && p < to; p += strlen(k)) {
        const char *s = p + strlen(k); while (*s == ' ' || *s == '\n') ++s; if (*s != ':') continue; ++s; while (*s == ' ' || *s == '\n') ++s;
        if (*s != '"') return 0;
        size_t n = 0; for (++s; *s && *s != '"'; ++s) { if (*s == '\\' || n + 1 >= size) return 0; out[n++] = *s; }
        out[n] = 0; return *s == '"';
    }
    return 0;
}
/* 1: there is one; 0: GitHub has none for us; -1: GitHub was not reached */
static int release_at(const char *from, const char *work, version *ver, char url[PATHS], char digest[65]) {
    char path[PATHS]; if (!join(path, work, "/release.json")) return -1;
    int fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0666); if (fd < 0) return -1;
    const int status = fetch(from, fd, 4u << 20); struct stat s; char *t = NULL; int got = status < 0 ? -1 : 0;
    note("GitHub answers %d", status);
    if (status == 200 && fstat(fd, &s) == 0 && s.st_size > 0 && s.st_size < (4 << 20) && (t = calloc(1, (size_t)s.st_size + 1)) && pread(fd, t, (size_t)s.st_size, 0) == s.st_size) {
        const char *assets = strstr(t, "\"assets\"");
        for (const char *p = assets; p && !got;) {                /* an asset goes from one "name" to the next */
            const char *b = strstr(p, "\"name\""); if (!b) break;
            const char *e = strstr(b + 6, "\"name\""); if (!e) e = t + s.st_size;
            char name[256], d[128];
            if (json_text(b, e, "name", name, sizeof(name)) && package_name(name) && parse_version(name + 12, ver) && json_text(b, e, "digest", d, sizeof(d)) && strncmp(d, "sha256:", 7) == 0 && strlen(d) == 71 && json_text(b, e, "browser_download_url", url, PATHS) && strncmp(url, "http", 4) == 0 && !strpbrk(url, "'\" \\")) { snprintf(digest, 65, "%.64s", d + 7); got = 1; }
            p = b + 6;
        }
        if (!got) note("the newest release has no VeyAmux-PS5-*.zip");
    }
    free(t); close(fd); unlink(path); return got;
}
/* The newest release, or with test versions the pre-release "debug-build" when that is newer. */
static int newest_release(const char *work, int tests, version *ver, char url[PATHS], char digest[65]) {
    int got = release_at(api, work, ver, url, digest); char other[PATHS], u[PATHS], d[65]; version v; const size_t n = strlen(api);
    if (!tests || n < 7 || n + 16 > sizeof(other) || strcmp(api + n - 7, "/latest") != 0) return got;
    snprintf(other, sizeof(other), "%.*s/tags/debug-build", (int)(n - 7), api);
    const int test = release_at(other, work, &v, u, d);
    if (test == 1 && (got != 1 || compare(&v, ver, 1) > 0)) { *ver = v; memcpy(url, u, PATHS); memcpy(digest, d, 65); return 1; }
    return got < 0 && test >= 0 ? test : got;
}
static int download(const char *work, const char *url, const char *digest, const version *v, char out[PATHS]) {
    char name[80], s[48], hex[65]; show(v, s); snprintf(name, sizeof(name), "/VeyAmux-PS5-%s.zip", s); struct statvfs vfs;
    if (!join(out, work, name)) return Text_Write;
    if (statvfs(work, &vfs) == 0 && (uint64_t)vfs.f_bavail * vfs.f_frsize < (512ull << 20)) return Text_Room;
    const int fd = open(out, O_RDWR | O_CREAT | O_TRUNC, 0666); if (fd < 0) return Text_Write;
    const int status = fetch(url, fd, MAX_ZIP), ok = status == 200 && fsync(fd) == 0 && hash(fd, hex) && strcasecmp(hex, digest) == 0;
    note("download: %d, %s", status, ok ? "checksum right" : "not whole"); close(fd);
    return ok ? 0 : status == 200 ? Text_Broken : Text_Net;
}

int main(int argc, char **argv) {
    char work[PATHS], path[PATHS], p1[PATHS], url[PATHS], digest[65], shown[48];
#ifdef VEYI_HOST
    if (argc > 1) root = argv[1];
    if (argc > 2) api = argv[2];
#else
    (void)argc; (void)argv;
#endif
    signal(SIGPIPE, SIG_IGN); umask(0); lang = console_language(); dns_start(); curl_global_init(CURL_GLOBAL_DEFAULT);
    if (!join(p1, root, "/data/veyamux") || !folder(p1) || !join(p1, root, "/data/veyamux/temp") || !folder(p1) || !join(work, root, "/data/veyamux/temp/installer") || !folder(work)) { note("cannot write to /data/veyamux: %s", strerror(errno)); say(Text_Write, NULL); return 1; }
    /* one at a time: the lock goes with the process */
    if (!join(p1, work, "/lock")) return 1;
    const int lock = open(p1, O_RDWR | O_CREAT, 0666); if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB) != 0) { note("another installer is at work"); return 1; }
    if (join(p1, root, "/data/veyamux/installer.log") && (logfile = fopen(p1, "w"))) chmod(p1, 0666);
    note("VeyAmux installer, built %s", __DATE__);

    int why = 0, have = 0, local, fetched = 0; version installed, ver, online; memset(&installed, 0, sizeof(installed)); memset(&ver, 0, sizeof(ver));
    if (join(p1, root, "/data/homebrew/" TITLE "/installed.txt")) { FILE *f = fopen(p1, "r"); char l[80]; if (f) { have = fgets(l, sizeof(l), f) && parse_version(l, &installed); fclose(f); } }
    if (have) { show(&installed, shown); note("installed: version %s, build %llu", shown, installed.build); } else note("not installed by this installer before");

    const int open_before = is_running();
    if (open_before) { listen_for_veyamux(); for (int i = 0; i < 40 && wants_tests < 0; ++i) usleep(100000); }   /* (VeyAmux says so at once, if it asked for this) */
    const int chosen = setting("tests");             /* not chosen: an installer from the test versions gives test versions */
#ifndef VEYI_TESTS
#define VEYI_TESTS 0
#endif
    const int tests = wants_tests >= 0 ? wants_tests : chosen >= 0 ? chosen : VEYI_TESTS; note("test versions: %s; VeyAmux %s", tests ? "yes" : "no", !open_before ? "is closed" : asked ? "asked for this" : "is open");
    local = find_package(path, &ver);
    if (local < 1 || (have && compare(&ver, &installed, 1) <= 0)) {
        const int net = newest_release(work, tests, &online, url, digest);
        if (net == 1 && (!have || compare(&online, &installed, online.build != 0) > 0)) {
            show(&online, shown); memcpy(stage_version, shown, sizeof(shown)); percent = 0; stage = VEYU_DOWNLOADING; if (!asked) say(Text_Download, shown);
            fetched = 1; if ((why = download(work, url, digest, &online, path))) goto end;
        } else if (have) {
            show(&installed, shown); memcpy(stage_version, shown, sizeof(shown)); if (!asked) say(net == 1 ? Text_Newest : Text_Unknown, shown);
            if (net == 1) stage = VEYU_NEWEST; else { reason = net < 0 ? VEYU_NO_NETWORK : VEYU_NO_PACKAGE; stage = VEYU_FAILED; }
            goto end;
        }
        else { why = local < 0 ? Text_Broken : net < 0 ? Text_Net : Text_None; goto end; }
    }
    package p; if (!package_open(&p, path)) { why = Text_Broken; goto end; }
    show(&p.ver, shown); memcpy(stage_version, shown, sizeof(shown)); percent = 0; stage = VEYU_UNPACKING; if (!asked) say(Text_Installing, shown);
    why = install(&p, work); package_close(&p);
    if (!why) { stage = VEYU_DONE; say(Text_Done, shown); }
end:
    if (why) {
        reason = why == Text_Net ? VEYU_NO_NETWORK : why == Text_None ? VEYU_NO_PACKAGE : why == Text_Broken ? VEYU_BROKEN : why == Text_Room ? VEYU_NO_ROOM : VEYU_OTHER; stage = VEYU_FAILED;
        if (!asked || !is_running()) { say(why, NULL); if (trouble[0]) toast(trouble); } else note("failed: %s %s", kTexts[why][0], trouble);
    }
    if (fetched) unlink(path);
    if (open_before && !is_running() && (stage == VEYU_DONE || asked)) open_again();
    else if (asked) sleep(5);                                      /* (VeyAmux reads how it ended) */
    if (logfile) fclose(logfile);
    return why ? 1 : 0;
}
