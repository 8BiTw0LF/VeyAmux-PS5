/* veyamuxd - VeyAmux's helper on the console: a payload that lists the installed games, hands over their pictures and
 * starts the one picked in VeyAmux (helper/protocol.h). It answers only this console, reads only the console's own list of
 * installed titles (/user/app, /user/appmeta), changes nothing in them, and starts a game the way the home screen does: a game the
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
#include <stddef.h>
#include <sys/mman.h>
#include <sys/socket.h>
#ifndef VEYD_HOST
#include <sys/sysctl.h>
#include <ps5/kernel.h>
#include "inside.h"
#endif
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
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

/* ---- the touch pad test: the first step towards VeyAmux's menu inside the console's own games. While a game that VeyAmux
 * started is in front, the controller is read through the console's own interface (inside.h); the touch pad held for 3 seconds
 * gives a message on the screen. What happened is in /data/veyamux/games.log, which VeyAmux copies into its own log. */
static void game_name(const char *id, char *out, size_t size);
static int watching = -1;                           /* the language, -1: off */
static char watched[VEYD_TITLE + 1];                /* the game */
static const char *const heard[8] = {
    "VeyAmux saw the touch pad held for 3 seconds. The test works; the menu itself is not made yet.",
    "VeyAmux så, at du holdt touchpad'en i 3 sekunder. Testen virker; selve menuen er ikke lavet endnu.",
    "VeyAmux hat das Touchpad 3 Sekunden lang erkannt. Der Test klappt; das Menü selbst gibt es noch nicht.",
    "VeyAmux detectó el panel táctil pulsado 3 segundos. La prueba funciona; el menú aún no está hecho.",
    "VeyAmux a vu le pavé tactile maintenu 3 secondes. Le test marche ; le menu n'existe pas encore.",
    "VeyAmux såg att pekplattan hölls in i 3 sekunder. Testet fungerar; själva menyn är inte gjord ännu.",
    "VeyAmux så at pekeplaten ble holdt inne i 3 sekunder. Testen virker; selve menyen er ikke laget ennå.",
    "VeyAmux заметил удержание сенсорной панели 3 секунды. Проверка работает; само меню ещё не готово." };
static const char *const deaf[8] = {                /* # is where it stopped */
    "VeyAmux could not read the controller (step #). Open VeyAmux again and send veyamux.log.",
    "VeyAmux kunne ikke læse controlleren (trin #). Åbn VeyAmux igen, og send veyamux.log.",
    "VeyAmux konnte den Controller nicht lesen (Schritt #). Öffne VeyAmux erneut und sende veyamux.log.",
    "VeyAmux no pudo leer el mando (paso #). Abre VeyAmux de nuevo y envía veyamux.log.",
    "VeyAmux n'a pas pu lire la manette (étape #). Rouvre VeyAmux et envoie veyamux.log.",
    "VeyAmux kunde inte läsa handkontrollen (steg #). Öppna VeyAmux igen och skicka veyamux.log.",
    "VeyAmux kunne ikke lese kontrolleren (trinn #). Åpne VeyAmux igjen, og send veyamux.log.",
    "VeyAmux не смог прочитать контроллер (шаг #). Откройте VeyAmux снова и отправьте veyamux.log." };
/* 3 seconds without a break, once a hold; ms: since the last look. Returns 1 at the moment it is full. */
static int held(int down, unsigned ms) {
    static unsigned sum; static int done;
    if (!down) { sum = 0; done = 0; return 0; }
    if (done) return 0;
    sum += ms; if (sum < 3000) return 0;
    done = 1; return 1;
}
#ifndef VEYD_HOST
#define PAD_TOUCH 0x100000u
typedef struct { char unused[45]; char message[3075]; } notification;
extern int sceKernelSendNotificationRequest(int, notification *, size_t, int);
static void toast(const char *text) { notification n; memset(&n, 0, sizeof(n)); snprintf(n.message, sizeof(n.message), "%s", text); sceKernelSendNotificationRequest(0, &n, sizeof(n), 0); }
static void record(const char *format, ...) __attribute__((format(printf, 1, 2)));
static void record(const char *format, ...) {
    char text[600]; va_list a; va_start(a, format); vsnprintf(text, sizeof(text), format, a); va_end(a); note("%s", text);
    struct stat st; const int fresh = stat("/data/veyamux/games.log", &st) != 0 || st.st_size > (1 << 20); FILE *f = fopen("/data/veyamux/games.log", fresh ? "w" : "a");
    if (f) { fprintf(f, "%s\n", text); fclose(f); if (fresh) chmod("/data/veyamux/games.log", 0666); }
}
static pid_t process(const char *called) {
    int name[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0 }; size_t size = 0; pid_t found = -1;
    if (sysctl(name, 4, NULL, &size, NULL, 0) != 0) return -1;
    size += 1 << 16; unsigned char *all = malloc(size); if (!all) return -1;
    if (sysctl(name, 4, all, &size, NULL, 0) == 0)
        for (size_t at = 0; at + 464 <= size;) {        /* the console's kinfo_proc: size, pid at 72, name at 447 */
            int length, pid; memcpy(&length, all + at, 4); if (length < 464 || at + (size_t)length > size) break;
            memcpy(&pid, all + at + 72, 4); if (strcmp((const char *)all + at + 447, called) == 0) found = pid;
            at += (size_t)length;
        }
    free(all); return found;
}
static void sorry(int step) { char t[400]; const char *h = strchr(deaf[watching], '#'); snprintf(t, sizeof(t), "%.*s%d%s", (int)(h - deaf[watching]), deaf[watching], step, h + 1); toast(t); }
static void look_ahead(pid_t shell) {               /* what drawing a menu there will need; only looked up */
    static const char *const libraries[] = { "libmonosgen-2.0.sprx", "libmonosgen-2.0.0.sprx" }, *const names[] = { "mono_get_root_domain", "mono_thread_attach", "mono_domain_assembly_open", "mono_class_from_name", "mono_class_get_method_from_name", "mono_compile_method", "mono_runtime_invoke", "mono_gchandle_new", "mono_string_new" };
    for (int i = 0; i < 2; ++i) {
        uint32_t handle = 0; if (kernel_dynlib_handle(shell, libraries[i], &handle) != 0 || !handle) { record("%s: not there", libraries[i]); continue; }
        int found = 0; for (size_t k = 0; k < sizeof(names) / sizeof(names[0]); ++k) if (kernel_dynlib_dlsym(shell, handle, names[k])) ++found; else record("%s: no %s", libraries[i], names[k]);
        record("%s: %d of %d functions", libraries[i], found, (int)(sizeof(names) / sizeof(names[0])));
    }
}
#define NOTE_OF_PAGE "/system_tmp/veyamux_inside"
/* The page in the console's interface: the one from before when it still lives, else a new one. 0, or the step that failed. */
static int go_inside(pid_t shell, uint64_t *page) {
    struct inside a, b; long pid = 0; unsigned long long at = 0; int detail = 0; FILE *f = fopen(NOTE_OF_PAGE, "r");
    if (f) { if (fscanf(f, "%ld %llx", &pid, &at) != 2) pid = 0; fclose(f); }
    if (pid == shell && inside_look(shell, at, &a) && a.version == INSIDE_VERSION) { usleep(1500000); if (inside_look(shell, at, &b) && b.beats != a.beats) { *page = at; record("already inside, %u", (unsigned)b.beats); return 0; } record("inside, but it stands still"); return 20; }
    if (pid == shell && pid && inside_look(shell, at, &a)) record("an older thread is there (v%u); leaving it and going in again", (unsigned)a.version);
    else if (pid == shell && pid) record("the page is gone; going in again");
    static const char *const others[] = { "/system_tmp/padoverlay_shellui.pid", "/system_tmp/commonfps_shellui.stage" };
    for (int i = 0; i < 2; ++i) if ((f = fopen(others[i], "r"))) { long other = 0; const int n = fscanf(f, "%ld", &other); fclose(f); if (n == 1 && other == shell) { record("another overlay is there: %s", others[i]); return 22; } }
    const int e = inside_enter(shell, page, &detail, 1); record("into the interface (%d): step %d, %08x", (int)shell, e, (unsigned)detail);
    if (e) return e;
    if ((f = fopen(NOTE_OF_PAGE, "w"))) { fprintf(f, "%ld %llx\n", (long)shell, (unsigned long long)*page); fclose(f); }
    return 0;
}
static void watch(unsigned ms) {
    static int state, still, probe_said, asked, stage_said, drew, step_said; static unsigned since = 1000, playing; static char front[32]; static pid_t shell; static uint64_t page; static uint32_t beats, seen;
    if (watching < 0 || !watched[0]) { state = 0; return; }
    if ((since += ms) >= 1000) { since = 0; if (!running(front, sizeof(front))) front[0] = 0; }
    if (strncmp(front, watched, VEYD_TITLE) != 0) { if (state == 2) { record("%s has ended", watched); watched[0] = 0; } state = 0; playing = 0; held(0, 0); return; }
    if (state == 3) return;                         /* it did not work: not tried again in this game */
    if (state < 2) {                                /* the interface settles first */
        if ((playing += ms) < 12000) return;
        shell = process("SceShellUI"); char name[256]; game_name(watched, name, sizeof(name)); record("---- %s (%s), firmware %08x, interface %d", watched, name, kernel_get_fw_version(), (int)shell);
        const int e = shell > 0 ? go_inside(shell, &page) : 23; if (e) { sorry(e); state = 3; return; }
        look_ahead(shell); state = 2; still = 0; beats = seen = 0; probe_said = asked = stage_said = drew = step_said = 0; return;
    }
    struct inside s; if (!inside_look(shell, page, &s)) { record("the page cannot be read"); sorry(24); state = 3; return; }
    if (s.beats == beats) { if ((still += (int)ms) > 5000) { record("it stands still at %u: handle %d, %08x", (unsigned)s.beats, (int)s.handle, (unsigned)s.error); sorry(25); state = 3; } return; }
    beats = s.beats; still = 0;
    if (s.buttons && !seen) { seen = 1; record("the controller is read: handle %08x, buttons %08x", (unsigned)s.handle, (unsigned)s.buttons); }
    if (!seen && beats > 40 && s.handle < 0) { record("no controller there: %08x", (unsigned)s.error); sorry(26); state = 3; return; }
    /* nothing heavy happens on its own: the user asks for the menu by holding the touch pad, then the thread does the Mono look-up */
    if (!asked && held((s.buttons & PAD_TOUCH) != 0, ms)) {
        asked = 1; uint32_t one = 1; kernel_proc_copyin(shell, &one, (intptr_t)(page + offsetof(struct inside, want_probe)), 4);
        record("menu: you held the touch pad; looking at the interface now");
    }
    if (asked && s.probe_stage != stage_said) { stage_said = s.probe_stage; record("menu world: reached stage %d (if it stops here, that call is the one that fails)", s.probe_stage); }
    if (s.probed && !probe_said) { probe_said = 1;
        record("menu check: %s%s%s%s%s%s%s%s%s%s%s%s%s", s.found & 1 ? "domain " : "no-domain ", s.found & 2 ? "pui " : "NO-pui ", s.found & 4 ? "appsys " : "NO-appsys ", s.found & 8 ? "core " : "NO-core ",
            s.found & 16 ? "scene-finder " : "NO-scene-finder ", s.found & 32 ? "Scene " : "NO-Scene ", s.found & 64 ? "Widget " : "NO-Widget ", s.found & 128 ? "Label " : "NO-Label ", s.found & 256 ? "ImageBox " : "NO-ImageBox ",
            s.found & 512 ? "UIFont " : "NO-UIFont ", s.found & 1024 ? "Application " : "NO-Application ", s.found & 2048 ? "UIColor " : "NO-UIColor ", s.found & 4096 ? "guard" : "NO-guard");
        if (s.found & 4096) record("the main-thread guard is at %llx: %02x %02x %02x %02x %02x %02x", (unsigned long long)s.guard, s.guard_bytes[0], s.guard_bytes[1], s.guard_bytes[2], s.guard_bytes[3], s.guard_bytes[4], s.guard_bytes[5]);
        record("everything for the menu: %s", (s.found & 0x1fff) == 0x1fff ? "yes" : "something is missing (above)"); }
    /* the window: only once the look-up finished and found everything. Lift the "main thread" guard (one byte, from here), then draw */
    if (s.probed && !drew && (s.found & 0x1fff) == 0x1fff && s.guard > 0x10000) {
        drew = 1; const intptr_t pg = (intptr_t)(s.guard & ~(uint64_t)0x3fff); const int old = kernel_get_vmem_protection(shell, pg, 0x4000);
        const int mp = kernel_mprotect(shell, pg, 0x4000, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint8_t was[8] = { 0 }; const int rd = kernel_proc_copyout(shell, (intptr_t)s.guard, was, sizeof(was));   /* now readable; also tells us the address is real */
        record("window: guard at %llx: read %d, bytes %02x %02x %02x %02x", (unsigned long long)s.guard, rd, was[0], was[1], was[2], was[3]);
        int wr = -1;
        if (rd == 0 && was[0] != 0xc3) { uint8_t ret = 0xc3; wr = kernel_proc_copyin(shell, &ret, (intptr_t)s.guard, 1); }
        else if (rd == 0) wr = 0;                      /* already lifted */
        if (old > 0) kernel_mprotect(shell, pg, 0x4000, old);
        if (wr != 0) { record("window: could not lift the guard (mprotect %d, read %d, write %d); not drawing", mp, rd, wr); state = 3; return; }
        uint32_t one = 1; kernel_proc_copyin(shell, &one, (intptr_t)(page + offsetof(struct inside, guard_off)), 4); kernel_proc_copyin(shell, &one, (intptr_t)(page + offsetof(struct inside, want_draw)), 4);
        record("window: guard lifted, asked our thread to draw");
    }
    if (drew && s.draw_step != step_said) { step_said = s.draw_step; record("window: %s (step %d)", s.drawn ? "drawn" : "drawing", s.draw_step); if (s.drawn) toast(heard[watching]); }
}
#else
static void watch(unsigned ms) {                    /* (on a PC a file stands for the finger) */
    char path[512]; snprintf(path, sizeof(path), "%s/touch", root); (void)deaf;
    if (watching >= 0 && watched[0] && held(access(path, F_OK) == 0, ms)) note("held: %s", heard[watching]);
}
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

static int stop;
static void serve(int client) {
    char line[128]; size_t n = 0; struct timeval tv = { 5, 0 };
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)); setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    while (n + 1 < sizeof(line)) { if (recv(client, line + n, 1, 0) != 1) return; if (line[n] == '\n') break; ++n; }
    line[n] = 0; if (n && line[n - 1] == '\r') line[n - 1] = 0;
    char *id = strchr(line, ' '); if (id) *id++ = 0;
    if (strcmp(line, "HELLO") == 0) answer(client, "OK 0 veyamuxd " VEYD_VERSION "\n", NULL, 0);
    else if (strcmp(line, "LIST") == 0) list(client);
    else if (strcmp(line, "STOP") == 0) { answer(client, "OK 0\n", NULL, 0); stop = 1; }
    else if (strcmp(line, "WATCH") == 0 && id && (strcmp(id, "OFF") == 0 || (id[0] >= '0' && id[0] <= '7' && !id[1]))) { watching = id[0] == 'O' ? -1 : id[0] - '0'; answer(client, "OK 0\n", NULL, 0); }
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
    while (!stop) {
        const int quick = watching >= 0 && watched[0] && !pending[0];     /* (20 looks a second while a game is watched) */
        fd_set set; struct timeval tv = { 0, quick ? 50000 : 250000 }; FD_ZERO(&set); FD_SET(s, &set);
        if (select(s + 1, &set, NULL, NULL, &tv) > 0) { const int c = accept(s, NULL, NULL); if (c >= 0) { serve(c); close(c); } }
        struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); const uint64_t now = (uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u;
        static uint64_t last; const unsigned gone = last ? (unsigned)(now - last) : 0; last = now; watch(gone > 500 ? 0 : gone);   /* (rest mode is not a long hold) */
        if (pending[0]) {                           /* wait until nothing runs in front, at most 20 s */
            char id[32];
            if (!running(id, sizeof(id)) && ++pending_ticks >= 2) { note("start %s: 0x%08x", pending, (unsigned)launch(pending)); memcpy(watched, pending, sizeof(watched)); pending[0] = 0; }
            else if (id[0] && ++pending_ticks > 80) { note("%s still runs: %s is not started", id, pending); pending[0] = 0; }
        }
    }
    close(s); return 0;
}
