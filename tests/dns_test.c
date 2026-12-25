/* installer/dns_ps5.c on this PC, against a DNS server on 127.0.0.1:53 (as NanoDNS on the console), with every way it can fail. */
#include <arpa/inet.h>
#include <netdb.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
static int started, settings, system_ok, server, bad; static const char *first; static unsigned char reply[4];
extern char dns_report[]; void dns_start(void);
int sceNetInit(void) { return 0; }
int sceNetCtlInit(void) { started = 1; return 0; }
int sceNetCtlGetInfo(int code, void *info) { if (!started || !settings) return (int)0x80412101; strcpy(info, code == 17 ? first : "127.0.0.2"); return 0; }
int __wrap_getaddrinfo(const char *, const char *, const struct addrinfo *, struct addrinfo **);
int __real_getaddrinfo(const char *n, const char *s, const struct addrinfo *h, struct addrinfo **r) { struct addrinfo q = *h; if (h->ai_flags & AI_NUMERICHOST) return getaddrinfo(n, s, h, r); if (!system_ok) return EAI_FAIL; q.ai_flags |= AI_NUMERICHOST; return getaddrinfo("10.9.9.9", s, &q, r); }
static void *answer(void *u) {
    for (;;) {
        unsigned char b[512]; struct sockaddr_in a; socklen_t l = sizeof(a); ssize_t n = recvfrom(server, b, 400, 0, (struct sockaddr *)&a, &l); if (n < 12) return u;
        unsigned char rr[] = { 0xc0, 12, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4, 0, 0, 0, 0 }; memcpy(rr + 12, reply, 4); b[2] |= 0x80; b[7] = 1; memcpy(b + n, rr, sizeof(rr)); sendto(server, b, (size_t)n + sizeof(rr), 0, (struct sockaddr *)&a, l);
    }
}
static void look(const char *host, const char *want, const char *what) {
    struct addrinfo h = { .ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM }, *r = NULL; char ip[64] = "";
    const int e = __wrap_getaddrinfo(host, "443", &h, &r); if (!e) { inet_ntop(AF_INET, &((struct sockaddr_in *)r->ai_addr)->sin_addr, ip, sizeof(ip)); if (((struct sockaddr_in *)r->ai_addr)->sin_port != htons(443)) strcpy(ip, "port"); freeaddrinfo(r); }
    const int ok = strcmp(ip, want) == 0; bad += !ok; printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}
int main(void) {
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(53) }; pthread_t t; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); setvbuf(stdout, NULL, _IOLBF, 0);
    server = socket(AF_INET, SOCK_DGRAM, 0); if (bind(server, (struct sockaddr *)&a, sizeof(a)) != 0) { printf("skip the DNS test needs port 53\n"); return 0; }
    pthread_create(&t, NULL, answer, NULL); dns_start(); memcpy(reply, "\x0a\x01\x02\x03", 4);
    settings = 1; first = "127.0.0.1"; look("api.github.com", "10.1.2.3", "the console's own DNS server is asked directly");
    settings = 0; look("api.github.com", "10.1.2.3", "NanoDNS is found when the settings cannot be read");
    memset(reply, 0, 4); system_ok = 1; look("example.org", "10.9.9.9", "then the system is asked");
    system_ok = 0; look("example.org", "", "a name that is blocked stays blocked"); bad += !strstr(dns_report, "blocks it"); return bad != 0;
}
