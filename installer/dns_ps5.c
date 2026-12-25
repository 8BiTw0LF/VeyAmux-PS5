/* Looking up GitHub's address on the console, where the system's own lookup often fails for a payload, and stays broken after one
 * failure. Asked in this order, until one answers:
 *   1. the DNS servers in the console's network settings, directly (NanoDNS on 127.0.0.1, say)
 *   2. 127.0.0.1, where NanoDNS listens, if the settings could not be read
 *   3. the system
 *   4. 1.1.1.1 and 8.8.8.8, for GitHub's names only: nothing else is ever looked up there
 * After PS5 Payload Manager (github.com/itsPLK/ps5-payload-manager, src/dns_fallback_ps5.c). SPDX-License-Identifier: GPL-3.0-only */
#include "dns_fallback.h"
#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

extern int sceNetInit(void);
extern int sceNetCtlInit(void);
extern int sceNetCtlGetInfo(int code, void *info);
int __real_getaddrinfo(const char *, const char *, const struct addrinfo *, struct addrinfo **);

char dns_report[400];                               /* what each one said, for the log and the screen */
static void add(const char *format, ...) { const size_t n = strlen(dns_report); va_list a; va_start(a, format); vsnprintf(dns_report + n, sizeof(dns_report) - n, format, a); va_end(a); }

void dns_start(void) { const int net = sceNetInit(), ctl = sceNetCtlInit(); printf("[installer] network start: %08x %08x\n", (unsigned)net, (unsigned)ctl); }

static int query(const char *host, const char *text, uint32_t *found) {
    static unsigned counter; unsigned char packet[DNS_FALLBACK_MAX_PACKET]; struct sockaddr_in to; int result = -1;
    memset(&to, 0, sizeof(to)); to.sin_family = AF_INET; to.sin_port = htons(53);
    if (!inet_aton(text, &to.sin_addr) || to.sin_addr.s_addr == INADDR_ANY) return -1;
    const int s = socket(AF_INET, SOCK_DGRAM, 0); if (s < 0) { add("%s: errno %d; ", text, errno); return -1; }
    const struct timeval wait = { 3, 0 }; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait));
    for (int attempt = 0; attempt < 2 && result != 0; ++attempt) {
        const uint16_t id = (uint16_t)((unsigned)time(NULL) * 2654435761u ^ (unsigned)getpid() ^ ++counter * 40503u);
        const size_t n = dns_build_query(host, id, packet, sizeof(packet)); errno = 0;
        if (!n || connect(s, (struct sockaddr *)&to, sizeof(to)) != 0 || send(s, packet, n, 0) != (ssize_t)n) break;
        for (int stray = 0; stray < 4 && result != 0; ++stray) { const ssize_t got = recv(s, packet, sizeof(packet), 0); if (got <= 0) break; result = dns_parse_a_response(packet, (size_t)got, id, found); }
        if (errno == ECONNREFUSED) break;
    }
    if (result != 0) add(errno == ECONNREFUSED ? "%s: nobody there; " : errno ? "%s: no answer (errno %d); " : "%s: no address; ", text, errno);
    close(s);
    if (result == 0 && (*found == 0 || (ntohl(*found) >> 24) == 127)) { add("%s: blocks it; ", text); result = -1; }
    return result;
}
static int github(const char *host) {
    static const char *const names[] = { "github.com", "githubusercontent.com" }; const size_t h = strlen(host);
    for (int i = 0; i < 2; ++i) { const size_t n = strlen(names[i]); if (h >= n && strcasecmp(host + h - n, names[i]) == 0 && (h == n || host[h - n - 1] == '.')) return 1; }
    return 0;
}

int __wrap_getaddrinfo(const char *node, const char *service, const struct addrinfo *hints, struct addrinfo **res) {
    struct addrinfo h; struct in_addr numeric, found; char ip[INET_ADDRSTRLEN], own[2][256]; int got = 0;
    memset(&h, 0, sizeof(h)); if (hints) h = *hints;
    if (h.ai_family == AF_INET6) return EAI_FAMILY;
    h.ai_flags &= ~AI_ADDRCONFIG;
    if (!node || (h.ai_flags & AI_NUMERICHOST) || inet_aton(node, &numeric)) return __real_getaddrinfo(node, service, &h, res);
    dns_report[0] = 0; memset(own, 0, sizeof(own));
    for (int i = 0; i < 2 && !got; ++i) {           /* 17 and 18: the first and the second server */
        const int e = sceNetCtlGetInfo(17 + i, own[i]); own[i][255] = 0;
        if (e != 0) { own[i][0] = 0; add("settings: %08x; ", (unsigned)e); } else got = query(node, own[i], &found.s_addr) == 0;
    }
    if (!got && strcmp(own[0], "127.0.0.1") && strcmp(own[1], "127.0.0.1")) got = query(node, "127.0.0.1", &found.s_addr) == 0;
    if (!got) {
        const int e = __real_getaddrinfo(node, service, &h, res);
        if (e == 0 && ((struct sockaddr_in *)(*res)->ai_addr)->sin_addr.s_addr != 0) return 0;
        if (e == 0) freeaddrinfo(*res);
        add("system: %d; ", e);
    }
    if (!got && github(node)) got = query(node, "1.1.1.1", &found.s_addr) == 0 || query(node, "8.8.8.8", &found.s_addr) == 0;
    if (dns_report[0]) printf("[installer] lookup of %s: %s%s\n", node, dns_report, got ? "then found" : "not found");
    if (!got) return EAI_FAIL;
    if (!inet_ntop(AF_INET, &found, ip, sizeof(ip))) return EAI_FAIL;
    h.ai_flags |= AI_NUMERICHOST; return __real_getaddrinfo(ip, service, &h, res);
}
