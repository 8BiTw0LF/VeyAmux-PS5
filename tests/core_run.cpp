// Runs a core built for the PS5 on a Linux PC, without a console: VeyAmux's own loader (app/core/loader.cpp) and core host
// (app/retro.cpp) with the C library's differences bridged here. Both are x86-64 and call functions the same way; what differs
// is a few structures and numbers, FreeBSD's on the console and Linux' here.
//
//   core-run CORE.so GAME FRAMES OUT.ppm        exit 0: it loaded, drew FRAMES pictures, saved and read a state, and closed
//
// What it cannot show: the console's own library, its memory rules and its speed.
// SPDX-License-Identifier: GPL-3.0-or-later
#include <cerrno>
#include <cmath>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <fstream>
#include <vector>
#include <map>
#include <mutex>
#include <string>
#include <thread>

#include <arpa/inet.h>
#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <malloc.h>
#include <wchar.h>
#include <pthread.h>
#include <signal.h>
#include <ucontext.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include "../app/retro.h"
extern "C" void say(const char *f, ...) { va_list a; va_start(a, f); std::vfprintf(stderr, f, a); va_end(a); std::fputc('\n', stderr); }

extern "C" void vey_core_leave(const char *);
namespace {
struct FbStat { uint32_t dev, ino; uint16_t mode, nlink; uint32_t uid, gid, rdev; timespec at, mt, ct; int64_t size, blocks; int32_t blksize; uint32_t flags, gen; int32_t spare; timespec birth; };
int give(int r, const struct stat &s, FbStat *o) { if (r) return r; *o = {}; o->dev = uint32_t(s.st_dev); o->ino = uint32_t(s.st_ino); o->mode = uint16_t(s.st_mode); o->nlink = uint16_t(s.st_nlink); o->at = s.st_atim; o->mt = s.st_mtim; o->ct = s.st_ctim; o->size = s.st_size; o->blocks = s.st_blocks; o->blksize = int32_t(s.st_blksize); return 0; }
int xStat(const char *p, FbStat *o) { struct stat s; return give(stat(p, &s), s, o); }
int xLstat(const char *p, FbStat *o) { struct stat s; return give(lstat(p, &s), s, o); }
int xFstat(int f, FbStat *o) { struct stat s; return give(fstat(f, &s), s, o); }
int xOpen(const char *p, int f, int m) { return open(p, (f & 3) | (f & 0x200 ? O_CREAT : 0) | (f & 0x400 ? O_TRUNC : 0) | (f & 0x800 ? O_EXCL : 0) | (f & 8 ? O_APPEND : 0), m); }
struct FbDirent { uint32_t ino; uint16_t reclen; uint8_t type, namlen; char name[256]; };
FbDirent *xReaddir(DIR *d) { static thread_local FbDirent o; const dirent *e = readdir(d); if (!e) return nullptr; o.ino = uint32_t(e->d_ino); o.type = e->d_type; o.namlen = uint8_t(std::strlen(e->d_name)); o.reclen = sizeof(o); std::strcpy(o.name, e->d_name); return &o; }
int xClock(int id, timespec *t) { return clock_gettime(id == 0 || id == 9 || id == 10 ? CLOCK_REALTIME : CLOCK_MONOTONIC, t); }
long xSysconf(int n) { return n == 47 ? 16384 : n == 57 || n == 58 ? 4 : -1; }
void *xMmap(void *a, size_t n, int p, int f, int d, off_t o) { return mmap(a, n, p, (f & 3) | (f & 0x10 ? MAP_FIXED : 0) | (f & 0x1000 ? MAP_ANONYMOUS : 0), d, o); }
void xAssert(const char *fn, const char *file, int line, const char *e) { std::fprintf(stderr, "assert: %s %s:%d %s\n", fn, file, line, e); std::abort(); }
int zero() { return 0; }
// (the console's mutex is one pointer, empty until it is first used)
std::mutex making;
pthread_mutex_t *mutexOf(void **m) { std::lock_guard l(making); if (reinterpret_cast<uintptr_t>(*m) < 4096) { auto *n = new pthread_mutex_t; pthread_mutexattr_t a; pthread_mutexattr_init(&a); pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE); pthread_mutex_init(n, &a); *m = n; } return static_cast<pthread_mutex_t *>(*m); }
pthread_cond_t *condOf(void **c) { std::lock_guard l(making); if (reinterpret_cast<uintptr_t>(*c) < 4096) { auto *n = new pthread_cond_t; pthread_cond_init(n, nullptr); *c = n; } return static_cast<pthread_cond_t *>(*c); }
int mInit(void **m, void *) { *m = nullptr; mutexOf(m); return 0; } int mLock(void **m) { return pthread_mutex_lock(mutexOf(m)); } int mUnlock(void **m) { return pthread_mutex_unlock(mutexOf(m)); } int mTry(void **m) { return pthread_mutex_trylock(mutexOf(m)); } int mDestroy(void **m) { *m = nullptr; return 0; }
int cInit(void **c, void *) { *c = nullptr; condOf(c); return 0; } int cWait(void **c, void **m) { return pthread_cond_wait(condOf(c), mutexOf(m)); } int cTimed(void **c, void **m, const timespec *t) { return pthread_cond_timedwait(condOf(c), mutexOf(m), t) ? 60 : 0; }
int cSignal(void **c) { return pthread_cond_signal(condOf(c)); } int cAll(void **c) { return pthread_cond_broadcast(condOf(c)); } int cDestroy(void **c) { *c = nullptr; return 0; }
pthread_rwlock_t *rwOf(void **m) { std::lock_guard l(making); if (reinterpret_cast<uintptr_t>(*m) < 4096) { auto *n = new pthread_rwlock_t; pthread_rwlock_init(n, nullptr); *m = n; } return static_cast<pthread_rwlock_t *>(*m); }
int rRead(void **m) { return pthread_rwlock_rdlock(rwOf(m)); } int rWrite(void **m) { return pthread_rwlock_wrlock(rwOf(m)); } int rFree(void **m) { return pthread_rwlock_unlock(rwOf(m)); } int rInit(void **m, void *) { *m = nullptr; return 0; }
int aInit(void **a) { auto *n = new pthread_attr_t; pthread_attr_init(n); *a = n; return 0; } int aStack(void **a, size_t s) { return pthread_attr_setstacksize(static_cast<pthread_attr_t *>(*a), s); }
int tCreate(pthread_t *t, void **a, void *(*f)(void *), void *x) { return pthread_create(t, a ? static_cast<pthread_attr_t *>(*a) : nullptr, f, x); }
// the console's heap gives blocks on 32 bytes, and its compiler counts on it
void *heapAligned(size_t a, size_t n) { return memalign(std::max<size_t>(a, 32), n ? n : 1); }
void *heap(size_t n) { return heapAligned(32, n); }
void *heapZero(size_t c, size_t n) { void *p = heap(c * n); if (p) std::memset(p, 0, c * n); return p; }
void *heapAgain(void *p, size_t n) { if (!p) return heap(n); void *q = heap(n); if (q) { std::memcpy(q, p, std::min(n, malloc_usable_size(p))); free(p); } return q; }
char *heapText(const char *t) { const size_t n = std::strlen(t) + 1; return static_cast<char *>(std::memcpy(heap(n), t, n)); }
int one() { return 1; }
char nothing[64];
struct Runes { char magic[8], encoding[32]; void *get, *put; int invalid; uint64_t type[256]; int low[256], up[256]; char rest[256]; };
uint32_t runeType(int c) { if (c < 0 || c > 127) return 0; uint32_t t = 0;
    if (isalpha(c)) t |= 0x100; if (iscntrl(c)) t |= 0x200; if (isdigit(c)) t |= 0x400 | uint32_t(c - '0'); if (isgraph(c)) t |= 0x800; if (islower(c)) t |= 0x1000; if (ispunct(c)) t |= 0x2000; if (isspace(c)) t |= 0x4000; if (isupper(c)) t |= 0x8000;
    if (isxdigit(c)) t |= 0x10000 | uint32_t(isdigit(c) ? c - '0' : tolower(c) - 'a' + 10); if (isblank(c)) t |= 0x20000; if (isprint(c)) t |= 0x40000; return t; }
Runes *runes() { static Runes r = [] { Runes v{}; std::memcpy(v.magic, "RuneMagi", 8); for (int i = 0; i < 256; ++i) { v.type[i] = runeType(i); v.low[i] = tolower(i); v.up[i] = toupper(i); } return v; }(); return &r; }
Runes *runesFor(void *, int *max) { if (max) *max = 1; return runes(); }
int xSnprintfL(char *o, size_t n, void *, const char *f, ...) { va_list a; va_start(a, f); const int r = std::vsnprintf(o, n, f, a); va_end(a); return r; }
int xAsprintfL(char **o, void *, const char *f, ...) { va_list a; va_start(a, f); const int r = vasprintf(o, f, a); va_end(a); return r; }
int xSscanfL(const char *t, void *, const char *f, ...) { va_list a; va_start(a, f); const int r = std::vsscanf(t, f, a); va_end(a); return r; }
// (wide characters are 16 bits there)
using W = char16_t;
size_t wLen(const W *a) { size_t n = 0; while (a[n]) ++n; return n; }
int wCmp(const W *a, const W *b) { while (*a && *a == *b) ++a, ++b; return int(*a) - int(*b); }
W *wCpy(W *o, const W *a) { W *r = o; while ((*o++ = *a++)) {} return r; }
size_t wToM(char *o, const W *a, size_t n) { size_t i = 0; for (; a[i]; ++i) if (o) { if (i >= n) return i; o[i] = char(a[i]); } if (o && i < n) o[i] = 0; return i; }
size_t mToW(W *o, const char *a, size_t n) { size_t i = 0; for (; a[i]; ++i) if (o) { if (i >= n) return i; o[i] = W(uint8_t(a[i])); } if (o && i < n) o[i] = 0; return i; }
long wToL(const W *a, W **e, int b) { std::string t; for (const W *q = a; *q; ++q) t += char(*q); char *x; const long r = std::strtol(t.c_str(), &x, b); if (e) *e = const_cast<W *>(a) + (x - t.c_str()); return r; }
size_t mRtoW(W *o, const char *a, size_t n, void *) { if (!a) return 0; if (!n) return size_t(-2); if (o) *o = W(uint8_t(*a)); return *a ? 1 : 0; }
int mBtoW(W *o, const char *a, size_t n) { return int(mRtoW(o, a, n, nullptr)); }
size_t wRtoM(char *o, W c, void *) { if (o) *o = char(c); return 1; }
size_t mSNtoW(W *o, const char **a, size_t n, size_t room, void *) { size_t i = 0; while (i < n && (!o || i < room)) { const uint8_t c = uint8_t((*a)[i]); if (o) o[i] = c; if (!c) { if (o) *a = nullptr; return i; } ++i; } if (o) *a += i; return i; }
size_t wSNtoM(char *o, const W **a, size_t n, size_t room, void *) { size_t i = 0; while (i < n && (!o || i < room)) { const W c = (*a)[i]; if (o) o[i] = char(c); if (!c) { if (o) *a = nullptr; return i; } ++i; } if (o) *a += i; return i; }
size_t mSRtoW(W *o, const char **a, size_t room, void *) { return mSNtoW(o, a, size_t(-1) / 4, room, nullptr); }
int normal(double v) { return std::isnormal(v); } int signD(double v) { return std::signbit(v); } int signF(float v) { return std::signbit(v); }
// (near: the code must be within 2 GB of that address, as on the console)
void *execGive(size_t n, uintptr_t near) {
    const int p = PROT_READ | PROT_WRITE | PROT_EXEC, f = MAP_PRIVATE | MAP_ANONYMOUS;
    for (uintptr_t step = 0x4000000; near && step < 0x70000000; step += 0x4000000) for (const uintptr_t at : { near - step, near + step })
        if (void *m = mmap(reinterpret_cast<void *>(at & ~uintptr_t(0xffff)), n, p, f | MAP_FIXED_NOREPLACE, -1, 0); m != MAP_FAILED) return m;
    void *m = mmap(nullptr, n, p, f, -1, 0); return m == MAP_FAILED ? nullptr : m; }
int execFree(void *) { return 0; }
long long lLL(const char *a, char **e, int b, void *) { return std::strtoll(a, e, b); } unsigned long long lULL(const char *a, char **e, int b, void *) { return std::strtoull(a, e, b); }
double lD(const char *a, char **e, void *) { return std::strtod(a, e); } float lF(const char *a, char **e, void *) { return std::strtof(a, e); } long double lLD(const char *a, char **e, void *) { return std::strtold(a, e); }
// Faults: fast emulators make them on purpose and mend them in their handler. The console's structures (FreeBSD's, with 48
// bytes more before the registers) are filled from Linux' and the registers taken back.
struct FbAction { void *handler; int flags; uint32_t mask[4]; };
struct FbInfo { int signo, error, code, pid; uint32_t uid; int status; void *address; uint64_t rest[8]; };
FbAction faults[2];
constexpr int kRegisters[][2] = { { 1, REG_RDI }, { 2, REG_RSI }, { 3, REG_RDX }, { 4, REG_RCX }, { 5, REG_R8 }, { 6, REG_R9 }, { 7, REG_RAX }, { 8, REG_RBX }, { 9, REG_RBP }, { 10, REG_R10 }, { 11, REG_R11 },
    { 12, REG_R12 }, { 13, REG_R13 }, { 14, REG_R14 }, { 15, REG_R15 }, { 19, REG_ERR }, { 20, REG_RIP }, { 22, REG_EFL }, { 23, REG_RSP } };
void onFault(int n, siginfo_t *i, void *u) {
    const FbAction &a = faults[n == SIGBUS];
    if (reinterpret_cast<uintptr_t>(a.handler) < 2) { signal(n, SIG_DFL); return; }
    greg_t *r = static_cast<ucontext_t *>(u)->uc_mcontext.gregs;
    FbInfo info{}; info.signo = n == SIGBUS ? 10 : n; info.code = i->si_code; info.address = i->si_addr;
    alignas(16) uint64_t context[160] = {}; uint64_t *m = context + 8;
    for (const auto &k : kRegisters) m[k[0]] = uint64_t(r[k[1]]);
    m[17] = reinterpret_cast<uint64_t>(i->si_addr);
    reinterpret_cast<void (*)(int, FbInfo *, void *)>(a.handler)(info.signo, &info, context);
    for (const auto &k : kRegisters) r[k[1]] = greg_t(m[k[0]]);
}
int xSigaction(int n, const FbAction *a, FbAction *old) {
    if (n != 10 && n != 11) { if (old) *old = {}; return 0; }
    FbAction &f = faults[n == 10]; if (old) *old = f; if (!a) return 0;
    f = *a; struct sigaction s{}; s.sa_sigaction = onFault; s.sa_flags = SA_SIGINFO | SA_NODEFER | (a->flags & 1 ? SA_ONSTACK : 0); return sigaction(n == 10 ? SIGBUS : SIGSEGV, &s, nullptr);
}
int xShmOpen(const char *name, int, int) { return reinterpret_cast<uintptr_t>(name) == 1 ? memfd_create("core", 0) : (errno = ENOSYS, -1); }   // (as on the console: without a name only)
// the platform layer's shared memory and address ranges (ps5platform/shm.h)
struct Shm { int64_t start; size_t bytes; };
int shmCreate(size_t n, Shm *s) { const int f = memfd_create("shm", 0); if (f < 0 || ftruncate(f, off_t(n))) return -1; *s = { f, (n + 0xffff) & ~size_t(0xffff) }; return ftruncate(f, off_t(s->bytes)); }
void shmDestroy(Shm *s) { if (s->bytes) close(int(s->start)); *s = {}; }
int shmMap(const Shm *s, size_t at, size_t n, void *where, int p, unsigned flags, void **view) { void *m = mmap(where, n, p, MAP_SHARED | (flags & 1 ? MAP_FIXED : 0), int(s->start), off_t(at)); if (m == MAP_FAILED) return -1; *view = m; return 0; }
int shmUnmap(void *v, size_t n, unsigned flags) { return flags & 2 ? (mmap(v, n, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0) == MAP_FAILED ? -1 : 0) : munmap(v, n); }
int rangeReserve(size_t n, void *hint, size_t align, void **base) {
    void *m = mmap(hint, n + align, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); if (m == MAP_FAILED) return -1;
    *base = reinterpret_cast<void *>((reinterpret_cast<uintptr_t>(m) + align - 1) / align * align); return 0; }
int rangeRelease(void *b, size_t n) { return munmap(b, n); }
void memoryReport(const char *e, size_t n, int r) { std::fprintf(stderr, "memory: %s %zu %d\n", e, n, r); }
int xSysctl(const int *, unsigned, void *, size_t *, const void *, size_t) { errno = ENOSYS; return -1; }
// (network waiting, FreeBSD's way: there is no network in these tests)
int xKqueue() { return open("/dev/null", O_RDONLY); }
int xKevent(int, const void *, int, void *, int n, const timespec *) { if (n) std::this_thread::sleep_for(std::chrono::milliseconds(20)); return 0; }
void ended() { vey_core_leave("exit"); std::_Exit(1); }
int get(FILE *f) { return std::getc(f); }
std::map<std::string, void *> cxx;
}  // namespace
extern "C" void *ps5_core_dlopen(const char *, int); extern "C" void *ps5_core_dlsym(void *, const char *);
std::vector<uintptr_t> framesEarly;
extern "C" void vey_test_frames(uintptr_t eh, bool add) {
    const auto f = cxx.find(add ? "__unw_add_dynamic_eh_frame_section" : "__unw_remove_dynamic_eh_frame_section");
    if (f != cxx.end()) reinterpret_cast<void (*)(uintptr_t)>(f->second)(eh); else if (add) framesEarly.push_back(eh);
}
static void loadCxx(const std::string &so, const std::string &names) {
    void *m = ps5_core_dlopen(so.c_str(), 2); std::ifstream f(names); std::map<std::string, void *> all;
    if (!m) { std::printf("the C++ library did not load\n"); std::exit(1); }
    for (std::string n; f >> n;) if (void *a = ps5_core_dlsym(m, n.c_str())) all[n] = a;
    cxx = std::move(all); for (uintptr_t e : framesEarly) vey_test_frames(e, true);
}
extern "C" { int fbSetjmp(void *); void fbLongjmp(void *, int); void *__emutls_get_address(void *); double __powidf2(double, int); unsigned __int128 __fixunsdfti(double); int __cpu_indicator_init(void); extern char __cpu_model; }
asm(R"(
.text
.globl fbSetjmp
fbSetjmp: mov (%rsp),%rdx; mov %rdx,(%rdi); mov %rbx,8(%rdi); mov %rsp,16(%rdi); mov %rbp,24(%rdi); mov %r12,32(%rdi); mov %r13,40(%rdi); mov %r14,48(%rdi); mov %r15,56(%rdi); xor %eax,%eax; ret
.globl fbLongjmp
fbLongjmp: mov (%rdi),%rdx; mov 8(%rdi),%rbx; mov 16(%rdi),%rsp; mov 24(%rdi),%rbp; mov 32(%rdi),%r12; mov 40(%rdi),%r13; mov 48(%rdi),%r14; mov 56(%rdi),%r15; mov %esi,%eax; test %eax,%eax; jnz 1f; inc %eax; 1: mov %rdx,(%rsp); ret
)");

extern "C" void *ps5_core_import(const char *name) {
    static int threaded = 1;
    static const std::map<std::string, void *> ours = {
#define F(n, f) { n, reinterpret_cast<void *>(f) }
        F("__error", __errno_location), F("kqueue", xKqueue), F("sysctl", xSysctl), F("ps5_shm_create", shmCreate), F("ps5_shm_destroy", shmDestroy), F("ps5_shm_map", shmMap), F("ps5_shm_unmap", shmUnmap), F("ps5_vrange_reserve", rangeReserve), F("ps5_vrange_release", rangeRelease), F("ps5_memory_pressure", zero), F("ps5_memory_report", memoryReport), F("sigaction", xSigaction), F("sigaltstack", zero), F("sigprocmask", zero), F("pthread_sigmask", zero), F("shm_open", xShmOpen), F("kevent", xKevent), F("ps5_exec_allocate", execGive), F("ps5_exec_release", execFree), F("strtoll_l", lLL), F("strtoull_l", lULL), F("strtod_l", lD), F("strtof_l", lF), F("strtold_l", lLD), F("exit", ended), F("_exit", ended), F("abort", ended), F("__stdinp", &stdin), F("__stdoutp", &stdout), F("__stderrp", &stderr), F("__isthreaded", &threaded), F("__assert", xAssert), F("stat", xStat), F("lstat", xLstat), F("fstat", xFstat),
        F("open", xOpen), F("readdir", xReaddir), F("clock_gettime", xClock), F("sysconf", xSysconf), F("mmap", xMmap), F("setjmp", fbSetjmp), F("_setjmp", fbSetjmp), F("sigsetjmp", fbSetjmp), F("longjmp", fbLongjmp), F("_longjmp", fbLongjmp), F("siglongjmp", fbLongjmp),
        F("__inet_pton", inet_pton), F("__inet_ntoa", inet_ntoa), F("__inet_ntop", inet_ntop), F("__emutls_get_address", __emutls_get_address), F("__powidf2", __powidf2), F("__fixunsdfti", __fixunsdfti), F("posix_fadvise", zero), F("pthread_set_name_np", zero),
        F("pthread_mutex_init", mInit), F("pthread_mutex_lock", mLock), F("pthread_mutex_unlock", mUnlock), F("pthread_mutex_trylock", mTry), F("pthread_mutex_destroy", mDestroy), F("pthread_cond_init", cInit), F("pthread_cond_wait", cWait), F("pthread_cond_timedwait", cTimed),
        F("pthread_cond_signal", cSignal), F("pthread_cond_broadcast", cAll), F("pthread_cond_destroy", cDestroy), F("pthread_rwlock_init", rInit), F("pthread_rwlock_rdlock", rRead), F("pthread_rwlock_wrlock", rWrite), F("pthread_rwlock_unlock", rFree), F("pthread_rwlock_destroy", zero), F("pthread_mutexattr_init", zero), F("pthread_mutexattr_settype", zero), F("pthread_mutexattr_destroy", zero), F("pthread_condattr_init", zero), F("pthread_condattr_destroy", zero), F("pthread_condattr_setclock", zero),
        F("pthread_attr_init", aInit), F("pthread_attr_setstacksize", aStack), F("pthread_attr_destroy", zero), F("pthread_attr_setschedpolicy", zero), F("pthread_attr_setschedparam", zero), F("pthread_attr_setdetachstate", zero), F("pthread_attr_setinheritsched", zero), F("pthread_setschedparam", zero), F("pthread_create", tCreate),
        F("malloc", heap), F("calloc", heapZero), F("realloc", heapAgain), F("aligned_alloc", heapAligned), F("memalign", heapAligned), F("strdup", heapText), F("_DefaultRuneLocale", runes()), F("___runetype_l", runeType), F("___runetype", runeType), F("___tolower_l", tolower), F("___toupper_l", toupper),
        F("___tolower", tolower), F("___toupper", toupper), F("___mb_cur_max_l", one), F("___mb_cur_max", one), F("__runes_for_locale", runesFor), F("__getCurrentRuneLocale", runes), F("__inet_addr", inet_addr), F("__inet_aton", inet_aton), F("_umtx_op", zero), F("btowc_l", btowc), F("wctob_l", wctob), F("localeconv_l", localeconv), F("mbrlen_l", mbrlen), F("mbrtowc_l", mRtoW), F("mbsrtowcs_l", mSRtoW), F("mbrtowc", mRtoW), F("mbsnrtowcs_l", mSNtoW), F("wcslen", wLen), F("wcscmp", wCmp), F("wcscpy", wCpy), F("wcstombs", wToM), F("mbstowcs", mToW), F("wcstol", wToL), F("wcstoul", wToL), F("__srget", get), F("__swbuf", putc), F("__isfinite", finite), F("__isfinitef", finitef), F("__isnormal", normal), F("__cpu_indicator_init", __cpu_indicator_init), F("__cpu_model", &__cpu_model), F("__signbit", signD), F("__signbitf", signF),
        F("mbtowc_l", mBtoW), F("mbtowc", mBtoW), F("wcrtomb_l", wRtoM), F("wcrtomb", wRtoM), F("wcsnrtombs_l", wSNtoM), F("snprintf_l", xSnprintfL), F("asprintf_l", xAsprintfL), F("sscanf_l", xSscanfL), F("__eh_frame_start", nothing), F("__eh_frame_end", nothing), F("__eh_frame_hdr_start", nothing), F("__eh_frame_hdr_end", nothing),
    };
    const auto i = ours.find(name);
    if (i != ours.end()) return i->second;
    const auto c = cxx.find(name);                     // the console's own C++ library, itself loaded by VeyAmux's loader
    return c != cxx.end() ? c->second : dlsym(RTLD_DEFAULT, name);
}
extern "C" unsigned ps5_core_threads_live() { return 0; }
extern "C" void ps5_core_threads_start() {}

int main(int argc, char **argv) {
    using namespace vey;
    if (argc < 5) return 2;
    if (argc > 6) loadCxx(argv[5], argv[6]);
    const std::string dir = "/tmp/core-run"; const int frames = std::atoi(argv[3]);
    for (const char *d : { "", "/bios", "/saves", "/states", "/options", "/temp" }) mkdir((dir + d).c_str(), 0777);
    RetroPlayer p; RetroGame g;
    if (void *v = dlopen("libvulkan.so.1", RTLD_NOW)) { static void *proc; proc = dlsym(v, "vkGetInstanceProcAddr"); p.vulkan = [] { return proc; }; } g.core = argv[1]; g.rom = argv[2]; g.systemDir = dir + "/bios"; g.saveDir = dir + "/saves"; g.stateDir = dir + "/states"; g.optionsDir = dir + "/options"; g.tempDir = dir + "/temp"; g.resume = false;
    p.open(g);
    RetroPlayer::Frame f; int drawn = 0, heard = 0, coloured = 0; std::string said;
    const auto began = std::chrono::steady_clock::now();
    const auto late = [&](int s) { return std::chrono::steady_clock::now() - began > std::chrono::seconds(s); };
    while (p.state() == RetroPlayer::State::Loading && !late(40)) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    if (p.state() != RetroPlayer::State::Running) { std::printf("NOT STARTED: %s\n", p.error().c_str()); std::fflush(stdout); return 1; }
    const int limit = std::getenv("CORE_RUN_SECONDS") ? std::atoi(std::getenv("CORE_RUN_SECONDS")) : 60;
    int asked = 0;
    const bool slow = std::getenv("CORE_RUN_SECONDS");   // until so many pictures are drawn, not only asked for
    for (; (slow ? drawn : asked) < frames && !late(limit) && p.state() == RetroPlayer::State::Running; ++asked) {
        RetroPad pad; if (asked % 60 < 6) pad.buttons = asked % 120 < 60 ? 1u << 3 : 1u << 8;     // (Start and A, now and then)
        p.pads(&pad, 1); p.refresh(p.fps() > 1 ? p.fps() : 60); std::this_thread::sleep_for(std::chrono::milliseconds(4));
        drawn += p.take(f); int16_t s[1600]; p.audio(s, 800); for (int16_t v : s) heard += v != 0;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(200)); p.take(f);
    const auto one = [&] { const RetroPlayer::Note n = p.message(); return n.text ? std::string(n.text->in[0]) : std::string(); };
    const auto wait = [&] { for (int i = 0; i < 1000 && (said = one()).empty(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(3)); return said; };
    p.saveState(); const std::string a = wait(); p.loadState(); const std::string b = wait();
    std::map<uint32_t, int> colours; for (size_t i = 0; i + 3 < f.rgba.size(); i += 4) { uint32_t c; std::memcpy(&c, &f.rgba[i], 4); ++colours[c]; } coloured = int(colours.size());
    if (FILE *o = std::fopen(argv[4], "wb")) { std::fprintf(o, "P6\n%d %d\n255\n", f.w, f.h); for (size_t i = 0; i + 3 < f.rgba.size(); i += 4) std::fwrite(&f.rgba[i], 1, 3, o); std::fclose(o); }
    const std::string name = p.coreName(); const double fps = p.fps();
    p.close();
    if (f.rgba.empty()) { std::printf("NO PICTURE from %s\n", name.c_str()); std::fflush(stdout); return 1; }
    std::printf("OK %s | %.2f fps | %d pictures %dx%d, %d colours | sound %s | state %s/%s\n", name.c_str(), fps, drawn, f.w, f.h, coloured, heard ? "yes" : "silent", a.c_str(), b.c_str());
    return 0;
}
