/* pt.c and the kernel's reading and writing for Linux, shared by the tests that go into a process */
#pragma once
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
int kernel_proc_copyin(pid_t p, const void *from, intptr_t a, size_t n) { return pt_copyin(p, from, a, n); }
