/* helper/inside.c on this PC: a process with busy threads is stopped, gets the thread, and goes on as if nothing had happened. The
 * console's functions are stand-ins; stopping, copying, borrowing a thread and giving its registers back are the real thing. */
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/ptrace.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <machine/reg.h>
#include "../helper/inside.h"
#include "../helper/pt/pt.h"

/* ---- what the other process has: the shared page steers it */
static struct shared { volatile uint32_t buttons, refuse, opened, closed, wrong; volatile int user, fail; volatile uint64_t work; } *c;
int user_of(int *u) { *u = c->user; return 0; }
int pad_open(int u, int t, int i, const void *p) { (void)u; if (t || i || p) c->wrong = 1; ++c->opened; return c->refuse ? (int)0x809b0081 : 7; }
int pad_handle(int u, int t, int i) { (void)u; (void)t; (void)i; return c->refuse == 2 ? (int)0x80920008 : 9; }
int pad_read(int h, void *to) { if (c->fail) return (int)0x80920003; if (h != 7 && h != 9) c->wrong = 2; uint32_t b = c->buttons; memset(to, 0xAA, 120); memcpy(to, &b, 4); return 0; }
int pad_close(int h) { (void)h; ++c->closed; return 0; }
int rest(uint32_t us) { return usleep(us > 100000 ? 50000 : us); }
static void *work(void *u) {                        /* wrong if a register, the red zone or a floating point number is lost */
    double x = 1; uint64_t a = 1; (void)u;
    for (;;) { for (int i = 0; i < 1000; ++i) { a = a * 6364136223846793005u + 1442695040888963407u; x = x * 1.0000001 / 1.0000001; } if (x < .999 || x > 1.001) c->wrong = 3; c->work += 1 + (a == 0); }
}
int gone;
int kernel_dynlib_handle(pid_t p, const char *l, uint32_t *h) { (void)p; *h = strcmp(l, "libkernel_sys.sprx") ? 2 : 1; return 0; }
intptr_t kernel_dynlib_dlsym(pid_t p, uint32_t h, const char *n) {
    static const struct { const char *n; void *f; } t[] = { { "sceUserServiceGetForegroundUser", user_of }, { "scePadOpen", pad_open }, { "scePadGetHandle", pad_handle }, { "scePadReadState", pad_read }, { "scePadClose", pad_close }, { "sceKernelUsleep", rest }, { "pthread_create", pthread_create } };
    (void)p; (void)h; for (size_t i = 0; i < 7; ++i) if (!strcmp(n, t[i].n)) return gone && !strcmp(n, "scePadOpen") ? 0 : (intptr_t)t[i].f;
    return 0;
}
static uint64_t auth = 5; uint64_t kernel_get_ucred_authid(pid_t p) { (void)p; return auth; } int32_t kernel_set_ucred_authid(pid_t p, uint64_t a) { (void)p; auth = a; return 0; }
int kernel_get_targetid(uint8_t *t) { *t = 0x82; return 0; } int kernel_set_targetid(uint8_t t) { (void)t; return 0; }
int kernel_get_utokflags(uint8_t *u) { *u = 0x01; return 0; } int kernel_set_utokflags(uint8_t u) { (void)u; return 0; }
int kernel_get_secflags(uint32_t *s) { *s = 0x14; return 0; } int kernel_set_secflags(uint32_t s) { (void)s; return 0; }
int kernel_get_qaflags(uint8_t q[16]) { memset(q, 0, 16); q[1] = 0x03; q[2] = 0x01; return 0; } int kernel_set_qaflags(const uint8_t *q) { (void)q; return 0; }
int kernel_proc_copyout(pid_t p, intptr_t a, void *to, size_t n) { struct iovec l = { to, n }, r = { (void *)a, n }; return process_vm_readv(p, &l, 1, &r, 1, 0) == (ssize_t)n ? 0 : -1; }

/* ---- pt.c for Linux */
int pt_attach(pid_t p) { return ptrace(PTRACE_ATTACH, p, 0, 0) == 0 && waitpid(p, NULL, 0) == p ? 0 : -1; }
int pt_detach(pid_t p, int s) { return ptrace(PTRACE_DETACH, p, 0, (long)s) ? -1 : 0; }
int pt_continue(pid_t p, int s) { return ptrace(PTRACE_CONT, p, 0, (long)(s == SIGCONT ? 0 : s)) ? -1 : 0; }
int pt_getregs(pid_t p, struct reg *r) { return ptrace(PTRACE_GETREGS, p, 0, r) ? -1 : 0; }
int pt_setregs(pid_t p, const struct reg *r) { struct reg k = *r; if (k.r_orig >= 0 && k.r_rip != 0) k.r_orig = -1; return ptrace(PTRACE_SETREGS, p, 0, &k) ? -1 : 0; }
int pt_copyout(pid_t p, intptr_t a, void *to, size_t n) { return kernel_proc_copyout(p, a, to, n); }
int pt_copyin(pid_t p, const void *from, intptr_t a, size_t n) { struct iovec l = { (void *)from, n }, r = { (void *)a, n }; return process_vm_writev(p, &l, 1, &r, 1, 0) == (ssize_t)n ? 0 : -1; }
__asm__(".globl gate\ngate: syscall\nint3\n"); extern const char gate[];
static long far(pid_t p, long n, long a, long b, long d, long e, long f, long g) {
    struct reg was, now; int s; pt_getregs(p, &was); now = was; now.r_rip = (int64_t)gate; now.r_rax = n; now.r_rdi = a; now.r_rsi = b; now.r_rdx = d; now.r_r10 = e; now.r_r8 = f; now.r_r9 = g; now.r_orig = -1;
    ptrace(PTRACE_SETREGS, p, 0, &now); ptrace(PTRACE_CONT, p, 0, 0); waitpid(p, &s, 0); pt_getregs(p, &now); pt_setregs(p, &was); return now.r_rax;
}
intptr_t pt_mmap(pid_t p, intptr_t a, size_t n, int prot, int flags, int fd, off_t o) { return far(p, SYS_mmap, a, (long)n, prot, flags, fd, o); }
int kernel_mprotect(pid_t p, intptr_t a, size_t n, int prot) { return (int)far(p, SYS_mprotect, a, (long)n, prot, 0, 0, 0); }

static int bad; static void check(int ok, const char *what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
static struct inside now(pid_t p, uint64_t at) { struct inside s; memset(&s, 0, sizeof(s)); usleep(250000); inside_look(p, at, &s); return s; }
int main(void) {
    c = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0); c->user = 1; c->refuse = 1; setvbuf(stdout, NULL, _IOLBF, 0);
    const pid_t p = fork(); if (p == 0) { pthread_t t; for (int i = 0; i < 2; ++i) pthread_create(&t, NULL, work, NULL); work(NULL); }
    usleep(200000); uint64_t at = 0; int detail = 0; struct inside s;
    gone = 1; uint64_t before = c->work; check(inside_enter(p, &at, &detail, 0) == 1 && detail == 2 && auth == 5, "a console without the function: stopped before anything is touched"); gone = 0;
    const int e = inside_enter(p, &at, &detail, 0); check(e == 0 && at && auth == 5, "the thread is started"); if (e) { printf("step %d %08x\n", e, (unsigned)detail); kill(p, SIGKILL); return 1; }
    s = now(p, at); check(s.beats > 3 && s.handle == 9 && s.buttons == 0, "refused to open the controller, it takes the open one");
    c->buttons = 0x100000; check(now(p, at).buttons == 0x100000, "the touch pad is seen"); c->buttons = 0x80100000; check(now(p, at).buttons == 0, "but not under a system menu");
    c->buttons = 1; c->refuse = 0; c->fail = 1; usleep(1500000); check(now(p, at).buttons == 0 && c->closed, "a controller that is gone is let go"); c->fail = 0; usleep(200000); s = now(p, at); check(s.handle == 7 && s.buttons == 1, "and taken again");
    c->user = 2; for (int i = 0; i < 40 && s.user != 2; ++i) s = now(p, at); check(s.user == 2, "another player's controller");
    before = c->work; usleep(300000); int st; check(c->work > before + 20 && c->wrong == 0 && waitpid(p, &st, WNOHANG) == 0, "the process itself goes on, unharmed");
    int fine = 1; for (int i = 0; i < 25; ++i) { uint64_t more = 0; fine &= inside_enter(p, &more, &detail, 0) == 0 && more != at; } usleep(300000); before = c->work; usleep(200000);
    check(fine && c->work > before && c->wrong == 0 && waitpid(p, &st, WNOHANG) == 0, "stopped at 25 more moments, and always right again");
    kill(p, SIGKILL); return bad != 0;
}
