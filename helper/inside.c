/* See inside.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include "inside.h"

#include <signal.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <machine/reg.h>
#include <ps5/kernel.h>

#include "pt/pt.h"

/* ---- what runs in the other process: copied there as it is, so it uses nothing but its argument */
#define INSIDE __attribute__((section("vey_inside"), noinline, used, no_stack_protector))
extern const unsigned char __start_vey_inside[], __stop_vey_inside[];

/* What drawing a menu needs, looked up in the interface's own Mono world. Nothing is created or changed here; the pointers come
 * from inside.h, the strings too. A bit per thing in s->found, and the "main thread only" guard's code so this side can see it. */
/* What drawing a menu needs, looked up in the interface's own Mono world. Nothing is created or changed. Every name comes from
 * s->text (NUL between, the order set on this side), because a string written in here would not be copied into the other process.
 * A bit per thing in s->found, and the "main thread only" guard's code so this side can see it. */
INSIDE static void inside_probe(struct inside *s) {
    s->probed = 1; s->found = 0;
    const char *t[32]; int n = 0; const char *p = s->text, *end = s->text + sizeof(s->text);
    while (n < 32 && p < end) { t[n++] = p; while (p < end && *p) ++p; ++p; }   /* 0 appsys-ns 1 LayerManager 2 FindContainerSceneByPath 3 ui2-ns 4 Scene 5 Widget 6 Label 7 ImageBox 8 UIFont 9 pui-ns 10 Application 11 UIColor 12 core-ns 13 Diagnostics 14 CheckRunningOnMainThread */
    if (n < 15) return;
    void *d = s->root_domain ? s->root_domain() : (void *)0; if (!d) return;
    s->found |= 1u; s->thread_attach(d); s->saved_domain = d;
    void *pui = 0, *app = 0, *core = 0, *a;
    if ((a = s->assembly_open(d, s->pui_dll))) pui = s->assembly_image(a);
    if ((a = s->assembly_open(d, s->appsys_dll))) app = s->assembly_image(a);
    if ((a = s->assembly_open(d, s->core_dll))) core = s->assembly_image(a);
    s->found |= pui ? 2u : 0u; s->found |= app ? 4u : 0u; s->found |= core ? 8u : 0u; s->saved_pui = pui; s->saved_appsys = app;
    if (app) { void *c = s->class_from(app, t[0], t[1]); if (c && s->method_from(c, t[2], 1)) s->found |= 16u; }
    if (pui) {
        if (s->class_from(pui, t[3], t[4])) s->found |= 32u;
        if (s->class_from(pui, t[3], t[5])) s->found |= 64u;
        if (s->class_from(pui, t[3], t[6])) s->found |= 128u;
        if (s->class_from(pui, t[3], t[7])) s->found |= 256u;
        if (s->class_from(pui, t[3], t[8])) s->found |= 512u;
        if (s->class_from(pui, t[9], t[10])) s->found |= 1024u;
        if (s->class_from(pui, t[9], t[11])) s->found |= 2048u;
    }
    if (core) {
        void *c = s->class_from(core, t[12], t[13]), *m = c ? s->method_from(c, t[14], 0) : (void *)0;
        void *code = m ? s->compile(m) : (void *)0;
        if (code) { s->found |= 4096u; s->guard = (uint64_t)code; for (int i = 0; i < 16; ++i) s->guard_bytes[i] = ((volatile uint8_t *)code)[i]; }
    }
}
/* The window over the game: a Label with a title, added to the game's own scene in the interface. Runs on our thread; it is only
 * reached once the "main thread" guard is lifted from this side (s->guard_off), so PUI does not refuse it. Only reads s-> pointers
 * and the names in s->text; nothing in the game is touched. s->draw_step says how far it got. */
INSIDE static void inside_set_f(struct inside *s, void *cls, void *obj, const char *name, float v) {
    void *pr = s->property_from(cls, name); void *m = pr ? s->property_set(pr) : (void *)0; void *t = m ? s->compile(m) : (void *)0;
    if (t) ((void (*)(void *, float))t)(obj, v);
}
INSIDE static void inside_set_o(struct inside *s, void *cls, void *obj, const char *name, void *v) {
    void *pr = s->property_from(cls, name); void *m = pr ? s->property_set(pr) : (void *)0; void *t = m ? s->compile(m) : (void *)0;
    if (t) ((void (*)(void *, void *))t)(obj, v);
}
INSIDE static void inside_set_b(struct inside *s, void *cls, void *obj, const char *name, int v) {
    void *pr = s->property_from(cls, name); void *m = pr ? s->property_set(pr) : (void *)0; void *t = m ? s->compile(m) : (void *)0;
    if (t) ((void (*)(void *, int))t)(obj, v);
}
INSIDE static void inside_draw(struct inside *s) {
    s->draw_step = 1;
    const char *t[32]; int n = 0; const char *p = s->text, *end = s->text + sizeof(s->text);
    while (n < 32 && p < end) { t[n++] = p; while (p < end && *p) ++p; ++p; }
    if (n < 29) return;                               /* tokens: ...14 as probe, 15 RootWidget 16 AppendChild 17 Name 18 X 19 Y 20 Text 21 Font 22 TextColor 23 FitWidthToText 24 FitHeightToText 25 .ctor 26 Game 27 VeyAmux 28 veyamux_hello */
    void *dom = s->saved_domain, *pui = s->saved_pui, *app = s->saved_appsys;
    if (!dom || !pui || !app) return;
    s->draw_step = 2;
    void *lm = s->class_from(app, t[0], t[1]); void *find = lm ? s->method_from(lm, t[2], 1) : (void *)0; if (!find) return;
    s->draw_step = 3;
    void *gstr = s->string_new(dom, t[26]); void *fargs[1] = { gstr }, *exc = (void *)0;
    void *scene = s->runtime_invoke(find, (void *)0, fargs, &exc); if (!scene || exc) return;
    s->draw_step = 4;
    void *scene_cls = s->class_from(pui, t[3], t[4]); void *rp = scene_cls ? s->property_from(scene_cls, t[15]) : (void *)0;
    void *rg = rp ? s->property_get(rp) : (void *)0; if (!rg) return;
    void *root = s->runtime_invoke(rg, scene, (void *)0, &exc); if (!root || exc) return;
    s->draw_step = 5;
    void *color_cls = s->class_from(pui, t[9], t[11]), *color = (void *)0;
    if (color_cls) { void *boxed = s->object_new(dom, color_cls); void *real = boxed ? s->object_unbox(boxed) : (void *)0;
        void *ctor = s->method_from(color_cls, t[25], 4), *ct = ctor ? s->compile(ctor) : (void *)0;
        if (real && ct) { ((void (*)(void *, float, float, float, float))ct)(real, s->col_r, s->col_g, s->col_b, s->col_a); color = real; } }
    void *font_cls = s->class_from(pui, t[3], t[8]), *font = (void *)0;
    if (font_cls) { void *boxed = s->object_new(dom, font_cls); void *real = boxed ? s->object_unbox(boxed) : (void *)0;
        void *ctor = s->method_from(font_cls, t[25], 3), *ct = ctor ? s->compile(ctor) : (void *)0;
        if (real && ct) { ((void (*)(void *, int, int, int))ct)(real, 48, 0, 0); font = real; } }
    s->draw_step = 6;
    void *label_cls = s->class_from(pui, t[3], t[6]); if (!label_cls) return;
    void *label = s->object_new(dom, label_cls); if (!label) return;
    s->object_init(label);
    inside_set_o(s, label_cls, label, t[17], s->string_new(dom, t[28]));
    inside_set_f(s, label_cls, label, t[18], s->win_x);
    inside_set_f(s, label_cls, label, t[19], s->win_y);
    inside_set_o(s, label_cls, label, t[20], s->string_new(dom, t[27]));
    if (font) inside_set_o(s, label_cls, label, t[21], font);
    if (color) inside_set_o(s, label_cls, label, t[22], color);
    inside_set_b(s, label_cls, label, t[23], 1);
    inside_set_b(s, label_cls, label, t[24], 1);
    s->draw_step = 7;
    void *wcls = s->class_from(pui, t[3], t[5]); void *ac = wcls ? s->method_from(wcls, t[16], 1) : (void *)0; if (!ac) return;
    void *aargs[1] = { label }; s->runtime_invoke(ac, root, aargs, &exc); if (exc) return;
    s->draw_step = 8;                                 /* 8: the window was added */
    s->drawn = 1;
}
INSIDE static void *inside_loop(void *argument) {
    struct inside *const s = argument; uint32_t bad = 0, turns = 0;
    if (s->probe) inside_probe(s);
    for (;;) {                                      /* it must never return: that can take the console's interface down */
        ++s->beats;
        if (s->quiet) { s->buttons = 0; s->rest(1000000); continue; }
        if (s->handle < 0) {
            int user = -1; const int who = s->user_of(&user);
            if (who == 0 && user != -1) {
                int h = s->open(user, 0, 0, (const void *)0); if (h < 0) { s->error = (uint32_t)h; h = s->handle_of(user, 0, 0); }
                if (h >= 0) { s->user = user; s->handle = h; s->error = 0; bad = 0; } else if (!s->error) s->error = (uint32_t)h;
            } else s->error = (uint32_t)who;
            if (s->handle < 0) { s->rest(1000000); continue; }
        }
        uint64_t raw[64]; for (volatile uint64_t *p = raw; p < raw + 64; ++p) *p = 0;
        const int e = s->read(s->handle, raw); const uint32_t now = (uint32_t)raw[0];
        if (e == 0) { bad = 0; s->buttons = now & 0x80000000u ? 0 : now; }      /* (the top bit: a system menu has the controller) */
        else { s->buttons = 0; s->error = (uint32_t)e; if (++bad > 30) { s->close(s->handle); s->handle = -1; } }
        if (s->want_draw && s->guard_off && !s->drawn) inside_draw(s);
        if (++turns % 128 == 0) { int user = -1; if (s->user_of(&user) == 0 && user != -1 && user != s->user) { s->close(s->handle); s->handle = -1; } }
        s->rest(33000);
    }
}
INSIDE static void inside_start(struct inside *s) {
    s->created = s->thread(&s->id, (const void *)0, inside_loop, s);
    __asm__ volatile("int3");
    for (;;) { }
}

/* ---- this side */
static intptr_t function(pid_t pid, const char *const *libraries, const char *name) {
    for (; *libraries; ++libraries) { uint32_t h = 0; if (kernel_dynlib_handle(pid, *libraries, &h) != 0 || !h) continue; const intptr_t a = kernel_dynlib_dlsym(pid, h, name); if (a) return a; }
    return 0;
}

/* From firmware 7.00 up, ptrace is refused until these kernel flags are set (ps5-payload-dev/elfldr, enable_debug_mode, by John
 * Tornblom, GPL-3.0). An ELF loader built for 14.00+ has usually set them already; this does no harm if so. Done once. */
static int debug_mode(void) {
    uint8_t target = 0, utok = 0, qa[16]; uint32_t sec = 0;
    if (kernel_get_targetid(&target) || kernel_get_secflags(&sec) || kernel_get_utokflags(&utok) || kernel_get_qaflags(qa)) return -1;
    if (target != 0x82 && kernel_set_targetid(0x82)) return -2;
    if ((utok & 0x01) != 0x01 && kernel_set_utokflags((uint8_t)(utok | 0x01))) return -3;
    if ((sec & 0x14) != 0x14 && kernel_set_secflags(sec | 0x14)) return -4;
    if (((qa[1] & 0x03) != 0x03 || (qa[2] & 0x01) != 0x01)) { qa[1] |= 0x03; qa[2] |= 0x01; if (kernel_set_qaflags(qa)) return -5; }
    return 0;
}

int inside_enter(pid_t shell, uint64_t *page, int *detail, int probe) {
    static const char *const kernel[] = { "libkernel_sys.sprx", "libkernel.sprx", "libkernel_web.sprx", NULL }, *const pads[] = { "libScePad.sprx", NULL }, *const users[] = { "libSceUserService.sprx", NULL };
    struct inside s; memset(&s, 0, sizeof(s)); s.magic = INSIDE_MAGIC; s.version = INSIDE_VERSION; s.handle = s.user = -1; s.created = -777; *detail = 0;
    s.user_of = (void *)function(shell, users, "sceUserServiceGetForegroundUser");
    s.open = (void *)function(shell, pads, "scePadOpen"); s.handle_of = (void *)function(shell, pads, "scePadGetHandle"); s.read = (void *)function(shell, pads, "scePadReadState"); s.close = (void *)function(shell, pads, "scePadClose");
    s.rest = (void *)function(shell, kernel, "sceKernelUsleep"); s.thread = (void *)function(shell, kernel, "pthread_create");
    static const char *const mono[] = { "libmonosgen-2.0.sprx", "libmonosgen-2.0.0.sprx", NULL };
    s.root_domain = (void *)function(shell, mono, "mono_get_root_domain"); s.thread_attach = (void *)function(shell, mono, "mono_thread_attach"); s.domain = (void *)function(shell, mono, "mono_domain_get");
    s.assembly_open = (void *)function(shell, mono, "mono_domain_assembly_open"); s.assembly_image = (void *)function(shell, mono, "mono_assembly_get_image");
    s.class_from = (void *)function(shell, mono, "mono_class_from_name"); s.method_from = (void *)function(shell, mono, "mono_class_get_method_from_name");
    s.compile = (void *)function(shell, mono, "mono_compile_method"); s.property_from = (void *)function(shell, mono, "mono_class_get_property_from_name");
    s.property_get = (void *)function(shell, mono, "mono_property_get_get_method"); s.property_set = (void *)function(shell, mono, "mono_property_get_set_method");
    s.runtime_invoke = (void *)function(shell, mono, "mono_runtime_invoke"); s.string_new = (void *)function(shell, mono, "mono_string_new");
    s.object_new = (void *)function(shell, mono, "mono_object_new"); s.object_init = (void *)function(shell, mono, "mono_runtime_object_init"); s.object_unbox = (void *)function(shell, mono, "mono_object_unbox");
    s.probe = probe && s.root_domain && s.class_from && s.compile;
    snprintf(s.pui_dll, sizeof(s.pui_dll), "%s", "/system_ex/common_ex/lib/Sce.PlayStation.PUI.dll");
    snprintf(s.appsys_dll, sizeof(s.appsys_dll), "%s", "/system_ex/common_ex/lib/Sce.Vsh.ShellUI.AppSystem.dll");
    snprintf(s.core_dll, sizeof(s.core_dll), "%s", "/system_ex/common_ex/lib/Sce.PlayStation.Core.dll");
    s.win_x = 120.f; s.win_y = 120.f; s.col_r = 1.f; s.col_g = 0.82f; s.col_b = 0.35f; s.col_a = 1.f;
    { static const char *const names[] = { "Sce.Vsh.ShellUI.AppSystem", "LayerManager", "FindContainerSceneByPath", "Sce.PlayStation.PUI.UI2", "Scene", "Widget", "Label", "ImageBox", "UIFont", "Sce.PlayStation.PUI", "Application", "UIColor", "Sce.PlayStation.Core.Runtime", "Diagnostics", "CheckRunningOnMainThread", "RootWidget", "AppendChild", "Name", "X", "Y", "Text", "Font", "TextColor", "FitWidthToText", "FitHeightToText", ".ctor", "Game", "VeyAmux", "veyamux_hello" };
      size_t at = 0; for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) { const size_t l = strlen(names[i]) + 1; if (at + l <= sizeof(s.text)) { memcpy(s.text + at, names[i], l); at += l; } } }
    if (!s.user_of || !s.open || !s.handle_of || !s.read || !s.close || !s.rest || !s.thread) {      /* nothing has been touched yet */
        *detail = (s.user_of ? 0 : 1) + (s.open ? 0 : 2) + (s.handle_of ? 0 : 4) + (s.read ? 0 : 8) + (s.close ? 0 : 16) + (s.rest ? 0 : 32) + (s.thread ? 0 : 64); return 1;
    }
    const size_t size = (size_t)(__stop_vey_inside - __start_vey_inside), room = (size + 0x3fff) & ~(size_t)0x3fff;
    const pid_t self = getpid(); const uint64_t before = kernel_get_ucred_authid(self); int at = 2;
    static int debug_done; if (!debug_done) { const int d = debug_mode(); if (d) { *detail = d; return 14; } debug_done = 1; }   /* ptrace needs the kernel in debug mode (14.xx) */
    if (!before || kernel_set_ucred_authid(self, 0x4800000000010003ull) != 0) return 2;
    if (pt_attach(shell) != 0) { kernel_set_ucred_authid(self, before); return 3; }
    do {
        at = 4; const intptr_t data = pt_mmap(shell, 0, 0x4000, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0); if (data <= 0) { *detail = (int)data; break; }
        at = 5; const intptr_t code = pt_mmap(shell, 0, room, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0); if (code <= 0) { *detail = (int)code; break; }
        at = 6; if (pt_copyin(shell, &s, data, sizeof(s)) != 0 || pt_copyin(shell, __start_vey_inside, code, size) != 0) break;
        at = 7; if (kernel_mprotect(shell, code, room, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) break;
        /* one stopped thread is borrowed for one call, on its own stack below what it may be using, and gets every register back */
        struct reg was, now; at = 8; if (pt_getregs(shell, &was) != 0) break;
        now = was; now.r_rip = code + (intptr_t)((const unsigned char *)inside_start - __start_vey_inside); now.r_rdi = data; now.r_rsp = ((was.r_rsp - 512) & ~(int64_t)15) - 8;
        at = 9; if (pt_setregs(shell, &now) != 0) break;
        int status = 0, sent = SIGCONT; at = 10;
        for (int i = 0; i < 16; ++i) {
            if (pt_continue(shell, sent) != 0 || waitpid(shell, &status, 0) < 0) break;
            if (WIFSTOPPED(status) && WSTOPSIG(status) == SIGTRAP) { at = 0; break; }
            if (!WIFSTOPPED(status)) break;
            sent = WSTOPSIG(status);                /* (a signal of its own: it gets it) */
        }
        *detail = status; if (pt_setregs(shell, &was) != 0) at = 11;
        if (at) break;
        struct inside back; memset(&back, 0, sizeof(back)); back.created = -778; if (pt_copyout(shell, data, &back, sizeof(back)) != 0 || back.created != 0) { at = 12; *detail = back.created; break; }
        *page = (uint64_t)data;
    } while (0);
    if (pt_detach(shell, 0) != 0 && !at) at = 13;
    kill(shell, SIGCONT); kernel_set_ucred_authid(self, before);
    return at;
}
int inside_look(pid_t shell, uint64_t page, struct inside *out) { return kernel_proc_copyout(shell, (intptr_t)page, out, sizeof(*out)) == 0 && out->magic == INSIDE_MAGIC; }
