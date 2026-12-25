/* installer/dns_ps5.c on this PC: the system's lookup fails, and the DNS server of the console's settings (127.0.0.1) is asked. */
#include <arpa/inet.h>
#include <netdb.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
int sceNetCtlGetInfo(int code, void *info) { strcpy(info, code == 17 ? "127.0.0.1" : "127.0.0.2"); return 0; }
int __wrap_getaddrinfo(const char *, const char *, const struct addrinfo *, struct addrinfo **);
int __real_getaddrinfo(const char *n, const char *s, const struct addrinfo *h, struct addrinfo **r) { return h && (h->ai_flags & AI_NUMERICHOST) ? getaddrinfo(n, s, h, r) : EAI_AGAIN; }
static int server;
static void *answer(void *u) {
    unsigned char b[512]; struct sockaddr_in a; socklen_t l = sizeof(a); ssize_t n = recvfrom(server, b, 400, 0, (struct sockaddr *)&a, &l); (void)u;
    static const unsigned char rr[] = { 0xc0, 12, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4, 10, 1, 2, 3 }; b[2] |= 0x80; b[7] = 1; memcpy(b + n, rr, sizeof(rr)); sendto(server, b, (size_t)n + sizeof(rr), 0, (struct sockaddr *)&a, l); return NULL;
}
int main(void) {
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(53) }; pthread_t t; struct addrinfo h = { .ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM }, *r = NULL; char ip[64] = "";
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); server = socket(AF_INET, SOCK_DGRAM, 0);
    if (bind(server, (struct sockaddr *)&a, sizeof(a)) != 0) { printf("skip the DNS test needs port 53\n"); return 0; }
    pthread_create(&t, NULL, answer, NULL);
    const int e = __wrap_getaddrinfo("api.github.com", "443", &h, &r); if (!e) inet_ntop(AF_INET, &((struct sockaddr_in *)r->ai_addr)->sin_addr, ip, sizeof(ip));
    const int ok = !e && !strcmp(ip, "10.1.2.3") && ((struct sockaddr_in *)r->ai_addr)->sin_port == htons(443);
    printf("%s a failed lookup is asked of the console's own DNS server\n", ok ? "ok  " : "FAIL"); return !ok;
}
