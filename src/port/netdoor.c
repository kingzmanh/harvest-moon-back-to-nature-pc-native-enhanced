/* The router lets the other player's packets in: it is asked for a door to this computer, first the way most of them
 * know (UPnP: it is found by a call into the house, says in a file what it can do and gets its orders as little
 * letters), then the short one (NAT-PMP). The door closes when the game ends, and by itself after two hours.
 * Only a router in this house is spoken to, and nothing that it says is believed further than needed.
 * Tests: HMBTN_IGD=ip:port of a pretended router (build/inet.py), HMBTN_NODOOR: none. */
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <windows.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "net.h"
#define LEASE 7200
static struct { int kind; u8 ip[4], me[4]; u16 web, port, outer; char path[256], what[80]; } door;       /* kind: 1 UPnP, 2 NAT-PMP */
static CRITICAL_SECTION cs; static volatile LONG cs_on;
static void lock(void) { if (InterlockedCompareExchange(&cs_on, 1, 0) == 0) { InitializeCriticalSection(&cs); InterlockedExchange(&cs_on, 2); } while (cs_on != 2) Sleep(1); EnterCriticalSection(&cs); }
static int private_(const u8 *a) { return a[0] == 10 || (a[0] == 172 && a[1] >= 16 && a[1] < 32) || (a[0] == 192 && a[1] == 168) || (a[0] == 100 && a[1] >= 64 && a[1] < 128) || (a[0] == 127 && getenv("HMBTN_IGD")); }
static struct sockaddr_in at_(const u8 *ip, u16 p) { struct sockaddr_in s; memset(&s, 0, sizeof s); s.sin_family = AF_INET; s.sin_port = htons(p); if (ip) memcpy(&s.sin_addr, ip, 4); return s; }

/* a letter to the router's little web server and its answer; 0: none */
static char *ask(const u8 *ip, u16 p, const char *head, const char *body, u8 *me, volatile long *stop) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, 0); struct sockaddr_in a = at_(ip, p); u_long one = 1; fd_set f; struct timeval tv = { 2, 0 }; char *b, line[96]; int n = 0, k, l; u32 t0 = GetTickCount(); if (s == INVALID_SOCKET) return 0;
    ioctlsocket(s, FIONBIO, &one); connect(s, (struct sockaddr *)&a, sizeof a); FD_ZERO(&f); FD_SET(s, &f); if (select(0, 0, &f, 0, &tv) != 1) { closesocket(s); return 0; }
    if (me) { struct sockaddr_in m; l = sizeof m; if (!getsockname(s, (struct sockaddr *)&m, &l)) memcpy(me, &m.sin_addr, 4); }
    snprintf(line, sizeof line, "Host: %u.%u.%u.%u:%u\r\nConnection: close\r\n", ip[0], ip[1], ip[2], ip[3], p);
    b = malloc(262145); if (!b) { closesocket(s); return 0; } snprintf(b, 262144, "%s%s\r\n%s", head, line, body ? body : ""); l = (int)strlen(b);
    for (k = 0; k < l; ) { int d = send(s, b + k, l - k, 0); if (d > 0) k += d; else { if (WSAGetLastError() != WSAEWOULDBLOCK || GetTickCount() - t0 > 3000) break; Sleep(5); } }
    while (n < 262144 && GetTickCount() - t0 < 4000 && !(stop && *stop)) { tv.tv_sec = 0; tv.tv_usec = 200000; FD_ZERO(&f); FD_SET(s, &f); if (select(0, &f, 0, 0, &tv) != 1) continue; if ((k = recv(s, b + n, 262144 - n, 0)) <= 0) break; n += k; }
    closesocket(s); b[n] = 0; return b;
}
static char *between(const char *s, const char *a, const char *b, char *to, size_t room) { const char *p = strstr(s, a), *q; if (!p) return 0; p += strlen(a); if (!(q = strstr(p, b)) || (size_t)(q - p) >= room) return 0; memcpy(to, p, (size_t)(q - p)); to[q - p] = 0; return to; }
static int url(const char *u, u8 *ip, u16 *p, char *path, size_t room) {        /* http://a.b.c.d:port/path: only numbers, a name could be anybody */
    unsigned a[4], q = 80; int n = 0, i; if (_strnicmp(u, "http://", 7) || sscanf(u + 7, "%3u.%3u.%3u.%3u%n", a, a + 1, a + 2, a + 3, &n) != 4) return 0; u += 7 + n;
    for (i = 0; i < 4; i++) { if (a[i] > 255) return 0; ip[i] = (u8)a[i]; } if (*u == ':') { if (sscanf(u + 1, "%5u%n", &q, &n) != 1 || !q || q > 65535) return 0; u += 1 + n; }
    *p = (u16)q; if (*u && *u != '/') return 0; for (i = 0; u[i]; i++) if (u[i] <= ' ' || u[i] > '~') return 0; if (strlen(u) >= room) return 0; strcpy(path, *u ? u : "/"); return 1;
}
static char *order(const char *name, const char *args, volatile long *stop) {
    char *body = malloc(2048), *head = malloc(1024), *r; if (!body || !head) { free(body); free(head); return 0; }
    snprintf(body, 2048, "<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:%s xmlns:u=\"%s\">%s</u:%s></s:Body></s:Envelope>\r\n", name, door.what, args, name);
    snprintf(head, 1024, "POST %s HTTP/1.1\r\nContent-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"%s#%s\"\r\nContent-Length: %u\r\n", door.path, door.what, name, (unsigned)strlen(body));
    r = ask(door.ip, door.web, head, body, door.me, stop); free(body); free(head); return r;
}
static int fine(const char *r) { return r && !strncmp(r, "HTTP/1.", 7) && !strncmp(r + 8, " 200", 4); }
static int describe(const char *where, const u8 *who, volatile long *stop) {      /* what can it do */
    static const char *const SORT[3] = { "urn:schemas-upnp-org:service:WANIPConnection:2", "urn:schemas-upnp-org:service:WANIPConnection:1", "urn:schemas-upnp-org:service:WANPPPConnection:1" };
    char path[256], head[400], t[300], *x; const char *p, *e, *c; int i, ok = 0; if (!url(where, door.ip, &door.web, path, sizeof path) || memcmp(door.ip, who, 4) || !private_(door.ip)) return 0;        /* it speaks for itself only */
    snprintf(head, sizeof head, "GET %s HTTP/1.1\r\n", path); if (!(x = ask(door.ip, door.web, head, 0, door.me, stop))) return 0;
    for (i = 0; i < 3 && !ok; i++) {
        if (!(p = strstr(x, SORT[i])) || !(e = strstr(p, "</service>")) || !(c = strstr(p, "<controlURL>")) || c > e || !between(c, "<controlURL>", "</controlURL>", t, sizeof t)) continue;
        if (!_strnicmp(t, "http://", 7)) { u8 ip[4]; u16 w; if (!url(t, ip, &w, door.path, sizeof door.path) || memcmp(ip, door.ip, 4)) continue; door.web = w; }
        else { int k; if (strlen(t) + 2 > sizeof door.path) continue; for (k = 0; t[k] > ' ' && t[k] <= '~'; k++) {} if (t[k]) continue; snprintf(door.path, sizeof door.path, "%s%s", t[0] == '/' ? "" : "/", t); }
        strcpy(door.what, SORT[i]); ok = 1;
    }
    free(x); return ok;
}
static int upnp_find(volatile long *stop) {
    static const char *const WHOM[2] = { "urn:schemas-upnp-org:device:InternetGatewayDevice:1", "urn:schemas-upnp-org:device:InternetGatewayDevice:2" };
    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0); u8 all[4] = { 239, 255, 255, 250 }; u16 p = 1900; const char *e = getenv("HMBTN_IGD"); struct sockaddr_in a, me; u_long one = 1; char b[2049]; int i, k, l, ok = 0, tried = 0; u32 t0 = GetTickCount(), said = 0; if (s == INVALID_SOCKET) return 0;
    if (e) { unsigned q[5]; if (sscanf(e, "%u.%u.%u.%u:%u", q, q + 1, q + 2, q + 3, q + 4) == 5) { for (i = 0; i < 4; i++) all[i] = (u8)q[i]; p = (u16)q[4]; } }
    me = at_(0, 0); if (e) me.sin_addr.s_addr = htonl(INADDR_LOOPBACK); bind(s, (struct sockaddr *)&me, sizeof me); ioctlsocket(s, FIONBIO, &one);
    while (GetTickCount() - t0 < 3000 && !ok && tried < 6 && !*stop) {
        if (!said || GetTickCount() - said > 1000) { said = GetTickCount() | 1; a = at_(all, p); for (i = 0; i < 2; i++) { l = snprintf(b, sizeof b, "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\nST: %s\r\n\r\n", WHOM[i]); sendto(s, b, l, 0, (struct sockaddr *)&a, sizeof a); } }
        l = sizeof a; k = recvfrom(s, b, sizeof b - 1, 0, (struct sockaddr *)&a, &l); if (k <= 0) { Sleep(20); continue; }
        b[k] = 0; { char *q = b, *n, w[300]; while (q && _strnicmp(q, "location:", 9)) { q = strchr(q, '\n'); if (q) q++; } if (!q) continue; q += 9; while (*q == ' ' || *q == '\t') q++; n = q; while (*n > ' ') n++; if (n - q >= (int)sizeof w) continue; memcpy(w, q, (size_t)(n - q)); w[n - q] = 0; tried++; ok = describe(w, (u8 *)&a.sin_addr, stop); }
    }
    closesocket(s); return ok;
}
static int upnp_open(u16 port, volatile long *stop) {
    int i, lease = LEASE; char args[700], *r;
    for (i = 0; i < 4; i++) {
        u16 outer = i < 2 ? port : (u16)(port + 100 * (i - 1)); int ok;       /* the number may be taken by another computer in the house */
        snprintf(args, sizeof args, "<NewRemoteHost></NewRemoteHost><NewExternalPort>%u</NewExternalPort><NewProtocol>UDP</NewProtocol><NewInternalPort>%u</NewInternalPort><NewInternalClient>%u.%u.%u.%u</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>Harvest Moon co-op</NewPortMappingDescription><NewLeaseDuration>%d</NewLeaseDuration>", outer, port, door.me[0], door.me[1], door.me[2], door.me[3], lease);
        r = order("AddPortMapping", args, stop); ok = fine(r); if (!ok && r && strstr(r, "<errorCode>725")) lease = 0; else if (!ok && i == 0) i = 1;       /* 725: it only knows doors that stay open: ours is closed at the end */
        free(r); if (ok) { door.outer = outer; return 1; } if (*stop) break;
    }
    return 0;
}
static int pmp(const u8 *gate, u16 port, int life, u8 *outside, volatile long *stop) {
    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0); struct sockaddr_in a = at_(gate, 5351); u8 q[12] = { 0, 1 }, b[64]; int k, got = 0, tries; u_long one = 1; if (s == INVALID_SOCKET) return 0;
    q[4] = (u8)(port >> 8); q[5] = (u8)port; if (life) { q[6] = q[4]; q[7] = q[5]; } q[10] = (u8)(life >> 8); q[11] = (u8)life;
    if (connect(s, (struct sockaddr *)&a, sizeof a)) { closesocket(s); return 0; } ioctlsocket(s, FIONBIO, &one);
    for (tries = 0; tries < 4 && got != 3 && !(stop && *stop); tries++) {
        u8 w[2] = { 0, 0 }; u32 t0 = GetTickCount(); if (!(got & 1)) send(s, (char *)w, 2, 0); if (!(got & 2)) send(s, (char *)q, 12, 0);
        while (GetTickCount() - t0 < (life ? 300u : 100u) && got != 3) {
            if ((k = recv(s, (char *)b, sizeof b, 0)) <= 0) { Sleep(5); continue; }
            if (k >= 12 && b[1] == 128 && !b[2] && !b[3]) { if (outside) memcpy(outside, b + 8, 4); got |= 1; }
            if (k >= 16 && b[1] == 129 && !b[2] && !b[3] && (b[8] << 8 | b[9]) == port) { door.outer = (u16)(b[10] << 8 | b[11]); got |= 2; }
        }
    }
    closesocket(s); return got == 3 || (!life && got & 2);
}
int door_open(u16 port, u8 *outside, u16 *outside_port, volatile long *stop) {
    int ok = 0; char ip[64], *r; unsigned q[4]; WSADATA w; if (getenv("HMBTN_NODOOR") || (getenv("HMBTN_NETVIA") && !getenv("HMBTN_IGD")) || WSAStartup(MAKEWORD(2, 2), &w)) return 0; lock(); memset(outside, 0, 4);
    if (door.kind == 1 || upnp_find(stop)) {
        door.port = port; ok = upnp_open(port, stop);
        if (ok) { door.kind = 1; r = order("GetExternalIPAddress", "", stop); if (fine(r) && between(r, "<NewExternalIPAddress>", "</NewExternalIPAddress>", ip, sizeof ip) && sscanf(ip, "%3u.%3u.%3u.%3u", q, q + 1, q + 2, q + 3) == 4) { int i; for (i = 0; i < 4; i++) outside[i] = (u8)q[i]; } free(r); *outside_port = door.outer; }
    }
    if (!ok && !*stop && !getenv("HMBTN_IGD")) {
        MIB_IPFORWARDROW f; if (!GetBestRoute(inet_addr("1.1.1.1"), 0, &f) && private_((u8 *)&f.dwForwardNextHop) && pmp((u8 *)&f.dwForwardNextHop, port, LEASE, outside, stop)) { door.kind = 2; door.port = port; memcpy(door.ip, &f.dwForwardNextHop, 4); *outside_port = door.outer; ok = 1; }
    }
    if (!ok) door.kind = 0;
    LeaveCriticalSection(&cs); WSACleanup(); return ok ? private_(outside) ? 2 : 1 : 0;
}
void door_close(void) {
    char args[200]; WSADATA w; if (WSAStartup(MAKEWORD(2, 2), &w)) return; lock();
    if (door.kind == 1) { snprintf(args, sizeof args, "<NewRemoteHost></NewRemoteHost><NewExternalPort>%u</NewExternalPort><NewProtocol>UDP</NewProtocol>", door.outer); free(order("DeletePortMapping", args, 0)); }
    else if (door.kind == 2) pmp(door.ip, door.port, 0, 0, 0);
    door.kind = 0; LeaveCriticalSection(&cs); WSACleanup();
}
