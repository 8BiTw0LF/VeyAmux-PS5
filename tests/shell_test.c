/* helper/shell.c on this PC: a made-up shell in a process of its own, with the call as it lies in the console's, starts games while the way in is
 * put there and taken away again. Only the game that was named gets the two bits; whatever stops it, the shell works on as before. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <ps5/kernel.h>
#include <ps5/mdbg.h>
#include "../helper/shell.h"
enum { PAGE = 0x4000, CODE = 13 * PAGE };
static int bad; static void check(int ok, const char *what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
static struct shared { volatile uint32_t turn, done, wrong, refuse, at; volatile uint64_t work; char title[16]; uint32_t has[4]; volatile uint32_t got[200]; } *c;
static unsigned char *code, *data; static uint64_t (*start)(void *, void *);
static int locked, closed, dead_at, writes;         /* its code cannot be read; not even when allowed to; the write that fails */
static int memory(pid_t p) { char path[64]; snprintf(path, sizeof(path), "/proc/%d/mem", (int)p); return open(path, O_RDWR); }
static int in_code(intptr_t a) { return (uint64_t)a >= (uint64_t)code && (uint64_t)a < (uint64_t)code + CODE; }
static uint32_t firmware = 0x13600000; static int reset; uint32_t kernel_get_fw_version(void) { return firmware; }
int mdbg_copyout(pid_t p, intptr_t a, void *to, size_t n) { if (locked && in_code(a)) return locked == 2 ? -1 : 0; const int f = memory(p); const ssize_t k = pread(f, to, n, a); close(f); return k == (ssize_t)n ? 0 : -1; }
/* (the SDK's ways: by the physical address when the console's own way refuses; in locked code that resets the console) */
int kernel_proc_copyout(pid_t p, intptr_t a, void *to, size_t n) { if (mdbg_copyout(p, a, to, n) == 0) return 0; if (in_code(a)) reset = 1; return -1; }
int kernel_proc_copyin(pid_t p, const void *from, intptr_t a, size_t n) { if (++writes == dead_at) return -1; if (locked && in_code(a)) { reset = 1; return -1; } const int f = memory(p); const ssize_t k = pwrite(f, from, n, a); close(f); return k == (ssize_t)n ? 0 : -1; }
int kernel_get_vmem_protection(pid_t p, intptr_t a, size_t n) { (void)p; (void)n; return in_code(a) ? PROT_EXEC | (locked ? 0 : PROT_READ) : PROT_READ | PROT_WRITE; }
static int last_right; int kernel_mprotect(pid_t p, intptr_t a, size_t n, int right) { (void)p; if (a != (intptr_t)code || n != CODE) c->wrong = 9; last_right = right; if (closed) return -1; locked = !(right & PROT_READ); return 0; }
int kernel_dynlib_handle(pid_t p, const char *l, uint32_t *h) { (void)p; (void)l; (void)h; return -1; }
intptr_t kernel_dynlib_dlsym(pid_t p, uint32_t h, const char *n) { (void)p; (void)h; (void)n; return 0; }
int raw_get(pid_t p, uint64_t a, void *to, size_t n) { (void)p; (void)a; (void)to; (void)n; return -1; }
int raw_put(pid_t p, uint64_t a, const void *from, size_t n) { (void)p; (void)a; (void)from; (void)n; return -1; }

/* what the shell calls: fills the description (the fourth argument, or the third) */
static int32_t info4(const char *title, void *x, const void *y, uint32_t *d) { if (strcmp(title, c->title) || x != (void *)&c->has || (y && 0)) c->wrong = 1; for (uint32_t i = 0; i < 200; ++i) d[i] = 0x55000000u + i; memcpy(d + c->at / 4, c->has, 16); return c->refuse ? -7 : 0x1234; }
static int32_t info3(const char *title, void *x, uint32_t *d) { return info4(title, x, NULL, d); }
/* the call with what is around it: from = 12, 11, 9 or 8 (the firmware). Its frame: [rbp-0x48] the title, [rbp-0x50] the description; r13 + 0x10: the second argument... only what the call itself needs */
static size_t shell_code(unsigned char *b, int kind) {
    size_t n = 0; uint32_t call; uint64_t to;
#define PUT(...) do { const unsigned char x[] = { __VA_ARGS__ }; memcpy(b + n, x, sizeof(x)); n += sizeof(x); } while (0)
    PUT(0x55, 0x48, 0x89, 0xe5, 0x41, 0x55, 0x41, 0x56, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x60);             /* push rbp; mov rbp, rsp; push r13, r14, r12, rbx; sub rsp, 0x60 */
    PUT(0x48, 0x89, 0xbd, 0x90, 0xff, 0xff, 0xff, 0x48, 0x89, 0xb5, 0x98, 0xff, 0xff, 0xff);                   /* [rbp-0x70] = rdi: title; [rbp-0x68] = rsi: description */
    if (kind == 12) {
        PUT(0x49, 0x89, 0xfd, 0x49, 0x8b, 0x55, 0x10, 0x48, 0x8b, 0xbd, 0x90, 0xff, 0xff, 0xff, 0x48, 0x8b, 0x8d, 0x98, 0xff, 0xff, 0xff, 0x48, 0x8d, 0x75, 0xa0, 0xe8); call = (uint32_t)n - 1; n += 4; PUT(0x41, 0x89, 0xc6);
    } else if (kind == 11) {
        PUT(0x49, 0x89, 0xfd, 0x49, 0x89, 0xf4, 0x49, 0x8b, 0x55, 0x10, 0x48, 0x8b, 0xbd, 0x90, 0xff, 0xff, 0xff, 0x48, 0x8d, 0x75, 0xa0, 0x4c, 0x89, 0xe1, 0xe8); call = (uint32_t)n - 1; n += 4; PUT(0x41, 0x89, 0xc6);
    } else if (kind == 14) {                        /* 14.40-14.42: rcx (the 4th argument) is loaded from rbx+0x10 by way of r14 */
        PUT(0x48, 0x8b, 0x5d, 0x98, 0x48, 0x83, 0xeb, 0x10, 0x49, 0x89, 0xef);     /* rbx = description - 0x10; r15 = rbp */
        PUT(0x49, 0x8b, 0x57, 0x10, 0x48, 0x8b, 0xbd, 0x90, 0xff, 0xff, 0xff, 0x4c, 0x8d, 0x73, 0x10, 0x48, 0x8d, 0x75, 0xa0, 0x4c, 0x89, 0xf1, 0xe8); call = (uint32_t)n - 1; n += 4; PUT(0x41, 0x89, 0xc7, 0x41, 0x89, 0xc6);
    } else {                                        /* 7: mov r14 = rdi (its +0x10 is read), r13 = title, r12 = description */
        PUT(0x49, 0x89, 0xfe, 0x49, 0x89, 0xfd, 0x49, 0x89, 0xf4, 0x49, 0x8b, 0x76, 0x10, 0x4c, 0x89, 0xef, 0x4c, 0x89, 0xe2, 0xe8); call = (uint32_t)n - 1; n += 4; PUT(0x85, 0xc0, 0x0f, 0x89, 0, 0, 0, 0, 0x41, 0x89, 0xc6);
    }
    PUT(0x44, 0x89, 0xf0, 0x48, 0x83, 0xc4, 0x60, 0x5b, 0x41, 0x5c, 0x41, 0x5e, 0x41, 0x5d, 0x5d, 0xc3);
    (void)to; return call;
}
/* a jump inside the shell's own code to the made-up function: what the call leads to has to be there */
static uint32_t site; static int kind_now;
static int32_t between(const char *title, void *x, const void *y, uint32_t *d) { if (x == NULL) c->wrong = 3; return kind_now == 7 ? info3(title, &c->has, (uint32_t *)(uintptr_t)y) : info4(title, &c->has, y, d); }
static void lay(int kind, uint32_t where) {         /* where: the first byte of the function */
    kind_now = kind; memset(code, 0x90, CODE - 0x1800); memset(code + CODE - 0x1800, 0, 0x1800);
    code[0x100] = 0x48; code[0x101] = 0xb8; const uint64_t f = (uint64_t)between; memcpy(code + 0x102, &f, 8); code[0x10a] = 0xff; code[0x10b] = 0xe0;     /* mov rax, between; jmp rax */
    site = where + (uint32_t)shell_code(code + where, kind); const int32_t far = (int32_t)(0x100 - (int64_t)(site + 5)); memcpy(code + site + 1, &far, 4);
    start = (uint64_t (*)(void *, void *))(uintptr_t)(code + where);
}
static void *busy(void *u) { while (!u) { ++c->work; usleep(100); } return u; }
static void shell(void) { pthread_t t; for (int i = 0; i < 3; ++i) pthread_create(&t, NULL, busy, NULL); for (uint32_t at = 0;;) { while (c->turn == at) usleep(50); at = c->turn; uint32_t d[200]; char title[32]; memcpy(title, c->title, 16); if ((int32_t)start(title, d) != (c->refuse ? -7 : 0x1234)) c->wrong = 2; for (int i = 0; i < 200; ++i) c->got[i] = d[i]; c->done = at; } }
static uint32_t turn; static uint32_t begin(const char *title, uint32_t a, uint32_t b, uint32_t a3, uint32_t at) {        /* a game starts; what it got as attribute3 */
    snprintf(c->title, sizeof(c->title), "%s", title); c->has[0] = a; c->has[1] = b; c->has[2] = a3; c->has[3] = 0x66; c->at = at; c->turn = ++turn; for (int i = 0; i < 40000 && c->done != turn; ++i) usleep(50);
    if (c->done != turn) { c->wrong = 4; return 0; }
    for (uint32_t i = 0; i < 200; ++i) if (i - at / 4 >= 4 && c->got[i] != 0x55000000u + i) c->wrong = 5;
    if (c->got[at / 4] != a || c->got[at / 4 + 1] != b || c->got[at / 4 + 3] != 0x66) c->wrong = 6;
    return c->got[at / 4 + 2];
}
static unsigned char before[CODE], after[CODE]; static void picture(pid_t p, unsigned char *to) { const int f = memory(p); if (pread(f, to, CODE, (off_t)(uintptr_t)code) != CODE) c->wrong = 7; close(f); }
static pid_t p; static void stop(void) { if (p > 0) { kill(p, SIGKILL); waitpid(p, NULL, 0); } p = 0; }
static struct shell_place at; static void go(int kind, uint32_t where) { stop(); lay(kind, where); c->wrong = c->refuse = 0; c->turn = c->done = turn = 0; if ((p = fork()) == 0) shell(); usleep(30000); picture(p, before); at.pid = p; }

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0); const int f = MAP_PRIVATE | MAP_ANONYMOUS; c = mmap(NULL, sizeof(*c), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    code = mmap(NULL, CODE + 3 * PAGE, PROT_READ | PROT_WRITE | PROT_EXEC, f, -1, 0); data = code + CODE + PAGE; memset(data, 7, 0x800);
    at = (struct shell_place){ 0, (uint64_t)code, { (uint64_t)code + CODE - 0x17c0, 0x17c0 }, { (uint64_t)data + 0x840, 0x37c0 } }; static const uint32_t has[3] = { 0x11, 0x22, 0x104 }; int d; struct shell_notes n;
    static const struct { int kind; uint32_t where, at; const char *what; } ways[] = { { 14, 0x9000, 0x214, "14.40-14.42 retail (the new call shape)" }, { 12, 0x9000, 0x214, "from 12.00 on" }, { 12, 0xfff0, 0x214, "the same, across a border of the reading" }, { 12, 0x9ff4 - 40, 0x1f4, "the attributes elsewhere than expected: found all the same" }, { 11, 0x9000, 0x1f4, "11" }, { 7, 0x9000, 0x26c, "7" } };
    for (size_t i = 0; i < sizeof(ways) / sizeof(*ways); ++i) {
        go(ways[i].kind, ways[i].where); int ok = begin("PPSA00001", 0x11, 0x22, 0x104, ways[i].at) == 0x104; const int e = shell_open(&at, "PPSA00001", has, &d); ok = ok && e == SHELL_IN && shell_is_open();
        ok = ok && begin("PPSA00002", 0x11, 0x22, 0x104, ways[i].at) == 0x104 && begin("PPSA00001", 0x11, 0x22, 0x104, ways[i].at) == 0x40144 && begin("CUSA00001", 0x11, 0x22, 0x104, ways[i].at) == 0x104;
        ok = ok && shell_look(&n) && n.calls == 3 && n.asked == 1 && n.at == (ways[i].at - SHELL_FROM) / 4 + 1 && n.before == 0x104 && n.after == 0x40144;
        ok = ok && begin("PPSA00001", 0x11, 0x23, 0x104, ways[i].at) == 0x104 && shell_look(&n) && n.asked == 2; const uint64_t w = c->work;
        ok = ok && shell_close() && !shell_is_open() && begin("PPSA00001", 0x11, 0x22, 0x104, ways[i].at) == 0x104; picture(p, after); memset(after + CODE - 0x17c0, 0, 0x17c0);
        usleep(20000); ok = ok && !memcmp(before, after, CODE) && !c->wrong && c->work > w; char t[160]; snprintf(t, sizeof(t), "firmware %s: only the game that was named gets 120 Hz, and afterwards all is as it was", ways[i].what); check(ok, t); if (!ok) printf("     %d, %x, wrong %u, at %u, %x %x\n", e, (unsigned)d, c->wrong, n.at, n.before, n.after);
    }
    go(12, 0x9000); int ok = shell_open(&at, "PPSA00001", has, &d) == SHELL_IN; const uint32_t other[3] = { 1, 2, 0x80000 }; ok = ok && shell_open(&at, "PPSA00009", other, &d) == SHELL_IN && begin("PPSA00001", 0x11, 0x22, 0x104, 0x214) == 0x104 && begin("PPSA00009", 1, 2, 0x80000, 0x214) == 0x80040;
    c->refuse = 1; ok = ok && begin("PPSA00009", 1, 2, 0x80000, 0x214) == 0x80000; c->refuse = 0; check(ok && !c->wrong, "another game after it; a game's own wish for a variable rate is kept; a refused answer is left alone");
    const uint32_t none[3] = { 0, 0, 0 }; ok = shell_open(&at, "PPSA00009", none, &d) == SHELL_IN && begin("PPSA00009", 0, 0, 0, 0x214) == 0x40040 && begin("PPSA00009", 0, 0, 0, 0x1f4) == 0; check(ok && !c->wrong, "a game whose file says nothing at all: only at the expected place");
    /* VeyAmux's helper is started anew while the call still is ours: it knows nothing, and finds that out */
    { extern int shell_forget(void); shell_forget(); const int e = !shell_is_open() && shell_open(&at, "PPSA00001", has, &d) == SHELL_IN && begin("PPSA00001", 0x11, 0x22, 0x104, 0x214) == 0x40144 && shell_close(); picture(p, after); check(e && !c->wrong && !memcmp(before, after, CODE - 0x1800), "the helper started anew: the way in is taken over, and taken away"); }
    go(12, 0x9000); locked = 1; ok = shell_open(&at, "PPSA00001", has, &d) == SHELL_IN && d == 100 && last_right == PROT_EXEC && locked && begin("PPSA00001", 0x11, 0x22, 0x104, 0x214) == 0x40144 && shell_close() && last_right == PROT_EXEC; picture(p, after); check(ok && !memcmp(before, after, CODE - 0x1800) && !c->wrong, "code that may not be read: allowed for the moment, and locked again");
    go(12, 0x9000); locked = closed = 1; ok = shell_open(&at, "PPSA00001", has, &d) == SHELL_READ; locked = closed = 0; picture(p, after); check(ok && !memcmp(before, after, CODE) && !shell_is_open(), "not even then: nothing is changed");
    firmware = 0x14420000; last_right = 0; ok = 1; for (int how = 1; how < 3; ++how) { go(12, 0x9000); locked = how; ok &= shell_open(&at, "PPSA00001", has, &d) == SHELL_READ && !last_right; locked = 0; picture(p, after); ok &= !memcmp(before, after, CODE) && !shell_is_open(); }
    check(ok && !reset, "firmware 14 with the shell's code locked: nothing is changed, and nothing is read by force"); firmware = 0x13600000;
    go(12, 0x9000); memcpy(code + 0xb000, code + 0x9000, 0x100); { const int m = memory(p); if (pwrite(m, code + 0xb000, 0x100, (off_t)(uintptr_t)(code + 0xb000)) < 0) c->wrong = 8; close(m); } ok = shell_open(&at, "PPSA00001", has, &d) == SHELL_CALL && d == 2; check(ok, "two places that look alike: nothing is changed");
    go(12, 0x9000); { const int m = memory(p); const int32_t far = (int32_t)((int64_t)(CODE + 0x4400) - (int64_t)(site + 5)); if (pwrite(m, &far, 4, (off_t)(uintptr_t)(code + site + 1)) < 0) c->wrong = 8; close(m); } picture(p, before); ok = shell_open(&at, "PPSA00001", has, &d) == SHELL_OTHER; picture(p, after); check(ok && !memcmp(before, after, CODE), "another tool has the call: it is left to it");
    ok = 1; int total = 0; closed = 1; for (dead_at = 1; dead_at < 12; ++dead_at) { go(12, 0x9ffc - 40); writes = 0; const int e = shell_open(&at, "PPSA00001", has, &d); if (e == SHELL_IN) break; ++total; picture(p, after); ok &= !memcmp(before, after, CODE - 0x1800) && begin("PPSA00001", 0x11, 0x22, 0x104, 0x214) == 0x104 && !c->wrong; }
    dead_at = 0; closed = 0; check(ok && total >= 3, "a write that fails: the call is the shell's own"); if (total < 3) printf("     %d\n", total);
    shell_close(); at.code.size = 0x80; go(12, 0x9000); ok = shell_open(&at, "PPSA00001", has, &d) == SHELL_ROOM; picture(p, after); check(ok && !memcmp(before, after, CODE), "no room: nothing is changed"); at.code.size = 0x17c0;
    ok = shell_open(&at, "PPSA00001", has, &d) == SHELL_IN; stop(); check(ok && shell_close() && !shell_is_open(), "the shell is gone: nothing to put back");
    check(!reset, "and nowhere else either"); return bad != 0;
}
