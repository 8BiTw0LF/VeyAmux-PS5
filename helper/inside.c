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

INSIDE static void *inside_loop(void *argument) {
    struct inside *const s = argument; uint32_t bad = 0, turns = 0;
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

int inside_enter(pid_t shell, uint64_t *page, int *detail) {
    static const char *const kernel[] = { "libkernel_sys.sprx", "libkernel.sprx", "libkernel_web.sprx", NULL }, *const pads[] = { "libScePad.sprx", NULL }, *const users[] = { "libSceUserService.sprx", NULL };
    struct inside s; memset(&s, 0, sizeof(s)); s.magic = INSIDE_MAGIC; s.handle = s.user = -1; s.created = -777; *detail = 0;
    s.user_of = (void *)function(shell, users, "sceUserServiceGetForegroundUser");
    s.open = (void *)function(shell, pads, "scePadOpen"); s.handle_of = (void *)function(shell, pads, "scePadGetHandle"); s.read = (void *)function(shell, pads, "scePadReadState"); s.close = (void *)function(shell, pads, "scePadClose");
    s.rest = (void *)function(shell, kernel, "sceKernelUsleep"); s.thread = (void *)function(shell, kernel, "pthread_create");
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
