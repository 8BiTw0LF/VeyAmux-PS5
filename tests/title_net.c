/* A title's sockets, made up for the PC (LD_PRELOAD): fcntl and ioctl are refused on them, and SO_NBIO (0x1200) makes one not wait. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <sys/socket.h>
#include <sys/stat.h>
static int is_socket(int fd) { struct stat s; return fstat(fd, &s) == 0 && S_ISSOCK(s.st_mode); }
static int (*real)(int, int, ...);
int fcntl64(int fd, int what, ...) {
   va_list a; va_start(a, what); void *arg = va_arg(a, void *); va_end(a);
   if (!real) real = (int (*)(int, int, ...))dlsym(RTLD_NEXT, "fcntl64");
   if (is_socket(fd)) { errno = EPERM; return -1; }
   return real(fd, what, arg);
}
int fcntl(int fd, int what, ...) { va_list a; va_start(a, what); void *arg = va_arg(a, void *); va_end(a); return fcntl64(fd, what, arg); }
int ioctl(int fd, unsigned long what, ...) {
   static int (*next)(int, unsigned long, ...); va_list a; va_start(a, what); void *arg = va_arg(a, void *); va_end(a);
   if (!next) next = (int (*)(int, unsigned long, ...))dlsym(RTLD_NEXT, "ioctl");
   if (is_socket(fd)) { errno = EPERM; return -1; }
   return next(fd, what, arg);
}
int setsockopt(int fd, int level, int name, const void *value, socklen_t size) {
   static int (*next)(int, int, int, const void *, socklen_t);
   if (!next) next = (int (*)(int, int, int, const void *, socklen_t))dlsym(RTLD_NEXT, "setsockopt");
   if (!real) real = (int (*)(int, int, ...))dlsym(RTLD_NEXT, "fcntl64");
   if (level == SOL_SOCKET && name == 0x1200) { const int f = real(fd, F_GETFL); return real(fd, F_SETFL, *(const int *)value ? f | O_NONBLOCK : f & ~O_NONBLOCK); }
   return next(fd, level, name, value, size);
}
/* No pipes either, and a socket is only made in the plain way: what is new in a library must not stop every request. */
static int no(void) { errno = EPERM; return -1; }
int pipe(int f[2]) { (void)f; return no(); }
int pipe2(int f[2], int how) { (void)f; (void)how; return no(); }
int eventfd(unsigned n, int how) { (void)n; (void)how; return no(); }
int socketpair(int domain, int type, int protocol, int f[2]) { (void)domain; (void)type; (void)protocol; (void)f; return no(); }
int socket(int domain, int type, int protocol) {
   static int (*next)(int, int, int); if (!next) next = (int (*)(int, int, int))dlsym(RTLD_NEXT, "socket");
   return type & ~0xf ? no() : next(domain, type, protocol);
}
