/* The way between two computers. One player invites: his game finds out its address, asks the router to open a door and
 * makes an invite code of the addresses and a secret. The other one joins with that code: his game knocks at all of the
 * addresses. Every packet is sealed (AES-GCM) with keys made from the secret, so nobody without the code can come in,
 * listen or change anything; to anybody else this port is silent. For routers that let nobody in unasked there is a reply
 * code the other way round: then both knock at the same time, and both routers let the answers in.
 * In the same house or in the same Radmin network no code is needed: the farm is found there, and the inviting player
 * lets the other one in.
 * What is sent arrives and stays in order (net_send): each piece is numbered and sent again until the other side has it,
 * small ones a few times right away, so that a lost packet costs nothing. Where he stands may get lost (net_fast).
 * All of it runs in a thread of its own: a game that loads for seconds does not lose the other one.
 * Tests: HMBTN_NETVIA=ip:port, HMBTN_NETME=ip: everything goes to a pretended internet (build/inet.py). */
#include <winsock2.h>
#include <ws2tcpip.h>
#include <mstcpip.h>
#include <iphlpapi.h>
#include <windows.h>
#include <bcrypt.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "net.h"
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif

#define NET_VERSION 1
#define PORT 27011
#define EAR 27061                   /* here an inviting game hears who looks for a farm nearby */
#define PACKET 1200                 /* fits through every line */
#define HEAD 14                     /* mark, kind, number */
#define TAG 16
#define SEG 1000
#define WIN 512
#define INSIDE (PACKET - HEAD - TAG)
#define GONE_MS 20000               /* so long without a word: he is gone */
enum { K_HI = 1, K_OK, K_DATA, K_NO, K_PUNCH, K_SEEK, K_HERE, K_ASK };
enum { F_SEG = 1, F_FAST, F_BYE };
static const u8 MARK[4] = { 'H', 'M', 'B', 'N' };
typedef struct { u8 ip[16]; u16 port; } addr_t;       /* an old address as ::ffff:a.b.c.d */

static CRITICAL_SECTION cs; static int cs_on; static HANDLE thread, wake; static volatile LONG quit, life; static WSAEVENT heard;
static SOCKET sock = INVALID_SOCKET; static int only4, role, state, refused, door_, strict_, version; static u16 port;
static struct sockaddr_in via; static u8 via_me[4]; static int sim;
static u8 sec[2][16]; static int sec_on[2];      /* 0: the one in the invite code; 1: made with somebody nearby whom the inviting player lets in. */
static addr_t cand[24]; static int ncand; static addr_t mine_[12]; static int nmine;       /* his addresses; mine */
static char code[400]; static int code_on;

static u32 now_(void) {     /* from the start of the game, not of the computer: after 60 hours the sign of a difference turns. HMBTN_CLOCK=<hours>: tests */
    static LARGE_INTEGER f; static volatile LONG64 zero; LARGE_INTEGER c; LONG64 d; if (!f.QuadPart) QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c);
    if (!zero) { const char *e = getenv("HMBTN_CLOCK"); InterlockedCompareExchange64(&zero, c.QuadPart - f.QuadPart - (e ? (LONG64)(atof(e) * 3600 * (double)f.QuadPart) : 0), 0); }
    d = c.QuadPart - zero; return (u32)(d / f.QuadPart * 10000 + d % f.QuadPart * 10000 / f.QuadPart);
}        /* tenths of a ms */
#define MS(x) ((x) * 10)
static s32 since(u32 t, u32 then) { return (s32)(t - then); }

/* ------------------------------------------------------------ sealing */
static BCRYPT_ALG_HANDLE alg_mac, alg_aes;
static int dice(void *p, u32 n) { return BCryptGenRandom(0, p, n, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0; }
static int crypt_init(void) {
    static int ok = -1; if (ok >= 0) return ok;
    return ok = !BCryptOpenAlgorithmProvider(&alg_mac, BCRYPT_SHA256_ALGORITHM, 0, BCRYPT_ALG_HANDLE_HMAC_FLAG) && !BCryptOpenAlgorithmProvider(&alg_aes, BCRYPT_AES_ALGORITHM, 0, 0)
        && !BCryptSetProperty(alg_aes, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_GCM, sizeof BCRYPT_CHAIN_MODE_GCM, 0);
}
static int mac(const u8 *key, u8 out[32], const void *a, u32 na, const void *b, u32 nb) {
    BCRYPT_HASH_HANDLE h; int ok; if (BCryptCreateHash(alg_mac, &h, 0, 0, (PUCHAR)key, 16, 0)) return 0;
    ok = !BCryptHashData(h, (PUCHAR)a, na, 0) && (!nb || !BCryptHashData(h, (PUCHAR)b, nb, 0)) && !BCryptFinishHash(h, out, 32, 0); BCryptDestroyHash(h); return ok;
}
static int same(const u8 *a, const u8 *b, int n) { int d = 0; while (n--) d |= *a++ ^ *b++; return !d; }        /* takes as long whether it is right or not */
static int seal(BCRYPT_KEY_HANDLE k, int open, u64 no, const u8 *head, const u8 *in, u32 n, u8 *out, u8 *tag) {
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO m; u8 iv[12] = { 0 }; ULONG done = 0; memcpy(iv, &no, 8);
    BCRYPT_INIT_AUTH_MODE_INFO(m); m.pbNonce = iv; m.cbNonce = 12; m.pbAuthData = (PUCHAR)head; m.cbAuthData = HEAD; m.pbTag = tag; m.cbTag = TAG;
    return (open ? BCryptDecrypt(k, (PUCHAR)in, n, &m, 0, 0, out, n, &done, 0) : BCryptEncrypt(k, (PUCHAR)in, n, &m, 0, 0, out, n, &done, 0)) == 0 && done == n;
}

/* ------------------------------------------------------------ the two sides of a session */
typedef struct { int on, sec; u8 gn[16], hn[16]; BCRYPT_KEY_HANDLE tx, rx; u64 no, most, seen; } keys_t;      /* no: my last number; most, seen: his highest and which of the 64 below it were here */
static keys_t cur, soon;            /* soon: he has knocked, but has not yet said anything with these keys */
static addr_t to; static u32 session, last_rx, last_tx, last_try;
typedef struct { u32 seq, sent, copy; u16 n; u8 ok, copies; u8 d[SEG]; } seg_t;
static seg_t *txs, *rxs;            /* rxs: what came before its turn */
static u32 tx_una, tx_next, tx_end, rx_next, owed, owed_n, rack, cut_at, his_ts, his_at; static float cwnd, ssth, srtt, rttvar;
#define FASTS 32
typedef struct { u8 *p; u32 n, at, room; } fifo_t; static fifo_t pend, got; static u32 sent_all, got_all;
static struct { u32 no, at; u16 n; u8 d[SEG]; } fast_out, fast_in[FASTS], look_in[FASTS]; static u32 look_at[FASTS]; static int fast_new, nfast, nlook; static u32 fast_no, fast_most;
static u32 win_n, win_got; static float loss_; static int bye;

static net_told_t st; static s32 last_ping;       /* counted for the report */
static int push(fifo_t *f, const void *p, u32 n) {
    if (f->at && (f->at == f->n || f->at > 65536)) { memmove(f->p, f->p + f->at, f->n - f->at); f->n -= f->at; f->at = 0; }
    if (f->n + n > f->room) { u32 room = (f->n + n) * 2; u8 *q = realloc(f->p, room); if (!q) return 0; f->p = q; f->room = room; }
    memcpy(f->p + f->n, p, n); f->n += n; return 1;
}
static void keys_off(keys_t *k) { if (k->tx) BCryptDestroyKey(k->tx); if (k->rx) BCryptDestroyKey(k->rx); memset(k, 0, sizeof *k); }
static int keys_make(keys_t *k, const u8 *key, const u8 *gn, const u8 *hn) {
    u8 b[36] = "keys", o[32]; BCRYPT_KEY_HANDLE a = 0, c = 0; memcpy(b + 4, gn, 16); memcpy(b + 20, hn, 16);
    if (!mac(key, o, b, 36, 0, 0) || BCryptGenerateSymmetricKey(alg_aes, &a, 0, 0, o, 16, 0) || BCryptGenerateSymmetricKey(alg_aes, &c, 0, 0, o + 16, 16, 0)) { if (a) BCryptDestroyKey(a); return 0; }
    keys_off(k); k->tx = role == 1 ? a : c; k->rx = role == 1 ? c : a; memcpy(k->gn, gn, 16); memcpy(k->hn, hn, 16); k->on = 1; SecureZeroMemory(o, sizeof o); return 1;
}
static void fresh(void) {           /* a new session: nothing said yet */
    tx_una = tx_next = tx_end = rx_next = owed = owed_n = his_ts = his_at = 0; rack = cut_at = now_();        /* never 0: that may lie ahead of now */
    cwnd = 16; ssth = 200; srtt = 0; rttvar = 0; pend.n = pend.at = got.n = got.at = 0; sent_all = got_all = 0;
    memset(txs, 0, WIN * sizeof *txs); memset(rxs, 0, WIN * sizeof *rxs); fast_new = nfast = nlook = 0; fast_no = fast_most = 0; win_n = win_got = 0; loss_ = 0; bye = 0; refused = 0;
    if (!++session) session = 1; last_rx = last_tx = now_(); state = NET_ON;
}
static void apart(void) { keys_off(&cur); keys_off(&soon); if (state == NET_ON) state = role == 1 ? NET_OPEN : NET_TRYING; if (role == 2) dice(soon.gn, 16); last_try = now_() - MS(10000); }

/* ------------------------------------------------------------ the socket */
static void v4(addr_t *a, const u8 *ip, u16 p) { memset(a, 0, sizeof *a); a->ip[10] = a->ip[11] = 255; memcpy(a->ip + 12, ip, 4); a->port = p; }
static int is4(const addr_t *a) { static const u8 m[12] = { 0,0,0,0,0,0,0,0,0,0,255,255 }; return !memcmp(a->ip, m, 12); }
static int eq(const addr_t *a, const addr_t *b) { return a->port == b->port && !memcmp(a->ip, b->ip, 16); }
static void out_(const addr_t *a, const u8 *p, int n) {
    if (sock == INVALID_SOCKET || !a->port) return;
    if (sim) { u8 b[PACKET + 6]; if (!is4(a) || n > PACKET) return; memcpy(b, a->ip + 12, 4); b[4] = (u8)(a->port >> 8); b[5] = (u8)a->port; memcpy(b + 6, p, n); sendto(sock, (char *)b, n + 6, 0, (struct sockaddr *)&via, sizeof via); return; }
    if (only4) { struct sockaddr_in s; if (!is4(a)) return; memset(&s, 0, sizeof s); s.sin_family = AF_INET; s.sin_port = htons(a->port); memcpy(&s.sin_addr, a->ip + 12, 4); sendto(sock, (const char *)p, n, 0, (struct sockaddr *)&s, sizeof s); }
    else { struct sockaddr_in6 s; memset(&s, 0, sizeof s); s.sin6_family = AF_INET6; s.sin6_port = htons(a->port); memcpy(&s.sin6_addr, a->ip, 16); sendto(sock, (const char *)p, n, 0, (struct sockaddr *)&s, sizeof s); }
}
static SOCKET ear = INVALID_SOCKET;
static int in_(SOCKET sock, addr_t *a, u8 *p, int room) {
    struct sockaddr_storage s; int l = sizeof s, k = recvfrom(sock, (char *)p, room, 0, (struct sockaddr *)&s, &l); if (k < 0) return WSAGetLastError() == WSAEWOULDBLOCK ? -1 : 0;
    if (sim) { if (k < 6) return 0; v4(a, p, (u16)(p[4] << 8 | p[5])); memmove(p, p + 6, k - 6); return k - 6; }
    if (s.ss_family == AF_INET) { struct sockaddr_in *q = (void *)&s; v4(a, (u8 *)&q->sin_addr, ntohs(q->sin_port)); } else { struct sockaddr_in6 *q = (void *)&s; memcpy(a->ip, &q->sin6_addr, 16); a->port = ntohs(q->sin6_port); }
    return k;
}
static int loop_(void) { static int on = -1; if (on < 0) on = getenv("HMBTN_NETLOOP") != 0; return on; }        /* tests: the real thing, but only within this computer */
static int socket_open(void) {
    int i, off = 0, big = 1 << 20; DWORD no = 0, got_; const char *e = getenv("HMBTN_NETVIA"); sim = 0; only4 = 0;
    if (e) { char t[64]; char *c; snprintf(t, sizeof t, "%s", e); if (!(c = strchr(t, ':'))) return 0; *c = 0; memset(&via, 0, sizeof via); via.sin_family = AF_INET; via.sin_port = htons((u_short)atoi(c + 1)); via.sin_addr.s_addr = inet_addr(t); { u32 m = inet_addr(getenv("HMBTN_NETME") ? getenv("HMBTN_NETME") : "10.0.0.2"); memcpy(via_me, &m, 4); } sim = only4 = 1; }
    if (!sim) { sock = socket(AF_INET6, SOCK_DGRAM, 0); if (sock != INVALID_SOCKET && setsockopt(sock, IPPROTO_IPV6, IPV6_V6ONLY, (char *)&off, sizeof off)) { closesocket(sock); sock = INVALID_SOCKET; } if (sock == INVALID_SOCKET) only4 = 1; }
    if (only4 && (sock = socket(AF_INET, SOCK_DGRAM, 0)) == INVALID_SOCKET) return 0;
    for (i = role == 1 && !sim ? 0 : 20; ; i++) {       /* the inviting one: the usual number if it is free, so that a door made by hand works too */
        u16 p = i < 20 ? (u16)(PORT + i) : 0; int k;
        if (only4) { struct sockaddr_in s; memset(&s, 0, sizeof s); s.sin_family = AF_INET; s.sin_port = htons(p); s.sin_addr.s_addr = htonl(sim || loop_() ? INADDR_LOOPBACK : INADDR_ANY); k = bind(sock, (struct sockaddr *)&s, sizeof s); }
        else { struct sockaddr_in6 s; memset(&s, 0, sizeof s); s.sin6_family = AF_INET6; s.sin6_port = htons(p); if (loop_()) { u8 *q = (u8 *)&s.sin6_addr; q[10] = q[11] = 255; q[12] = 127; q[15] = 1; } k = bind(sock, (struct sockaddr *)&s, sizeof s); }
        if (!k) break;
        if (i >= 20) { closesocket(sock); sock = INVALID_SOCKET; return 0; }
    }
    { struct sockaddr_storage s; int l = sizeof s; if (getsockname(sock, (struct sockaddr *)&s, &l)) { closesocket(sock); sock = INVALID_SOCKET; return 0; } port = ntohs(((struct sockaddr_in *)&s)->sin_port); }
    setsockopt(sock, SOL_SOCKET, SO_RCVBUF, (char *)&big, sizeof big); setsockopt(sock, SOL_SOCKET, SO_SNDBUF, (char *)&big, sizeof big);
    WSAIoctl(sock, SIO_UDP_CONNRESET, &no, sizeof no, 0, 0, &got_, 0, 0);        /* nobody there at one address: no reason to stop */
    heard = WSACreateEvent(); WSAEventSelect(sock, heard, FD_READ);
    if (role == 1 && (ear = socket(AF_INET, SOCK_DGRAM, 0)) != INVALID_SOCKET) {       /* a call to everybody is only sure to arrive at a plain one */
        for (i = 0; i < 3; i++) { struct sockaddr_in s; memset(&s, 0, sizeof s); s.sin_family = AF_INET; s.sin_port = htons((u16)(EAR + i)); s.sin_addr.s_addr = htonl(sim || loop_() ? INADDR_LOOPBACK : INADDR_ANY); if (!bind(ear, (struct sockaddr *)&s, sizeof s)) break; }
        if (i == 3) { closesocket(ear); ear = INVALID_SOCKET; } else { WSAIoctl(ear, SIO_UDP_CONNRESET, &no, sizeof no, 0, 0, &got_, 0, 0); WSAEventSelect(ear, heard, FD_READ); if (sim) { char z[6] = { 0 }; sendto(ear, z, 6, 0, (struct sockaddr *)&via, sizeof via); } }
    }
    return 1;       /* and it does not block any more */
}

/* ------------------------------------------------------------ what is my address (STUN: a server says from where it hears me) */
#define NSTUN 4
static struct { addr_t at; u8 id[12]; int asked, done; addr_t me; } stun[NSTUN]; static int nstun; static u32 stun_at, began;
static void stun_ask(int i) { u8 b[20] = { 0, 1, 0, 0, 0x21, 0x12, 0xA4, 0x42 }; if (!stun[i].asked) { dice(stun[i].id, 12); stun[i].asked = 1; } memcpy(b + 8, stun[i].id, 12); out_(&stun[i].at, b, 20); }
static int stun_hear(const u8 *p, int n) {
    int i, at = 20, end; if (n < 20 || p[0] != 1 || p[1] != 1 || memcmp(p + 4, "\x21\x12\xA4\x42", 4)) return 0;
    for (i = 0; i < nstun && memcmp(stun[i].id, p + 8, 12); i++) {} if (i == nstun || !stun[i].asked) return 1;
    end = 20 + (p[2] << 8 | p[3]); if (end > n) end = n;
    while (at + 4 <= end) {
        int t = p[at] << 8 | p[at + 1], l = p[at + 2] << 8 | p[at + 3], k; const u8 *v = p + at + 4; if (at + 4 + l > end) break;
        if (t == 0x20 && l >= 8 && v[1] == 1) { u8 ip[4]; for (k = 0; k < 4; k++) ip[k] = v[4 + k] ^ p[4 + k]; v4(&stun[i].me, ip, (u16)((v[2] << 8 | v[3]) ^ 0x2112)); stun[i].done = 1; }
        else if (t == 0x20 && l >= 20 && v[1] == 2) { for (k = 0; k < 16; k++) stun[i].me.ip[k] = v[4 + k] ^ p[4 + k]; stun[i].me.port = (u16)((v[2] << 8 | v[3]) ^ 0x2112); stun[i].done = 1; }
        at += 4 + ((l + 3) & ~3);
    }
    return 1;
}

/* ------------------------------------------------------------ the codes: letters and digits that cannot be mistaken for each other */
static const char LET[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
static u16 crc(const u8 *p, int n) { u16 c = 0xFFFF; int k; while (n--) { c ^= (u16)(*p++ << 8); for (k = 0; k < 8; k++) c = c & 0x8000 ? (u16)(c << 1 ^ 0x1021) : (u16)(c << 1); } return c; }
static int put_addr(u8 *b, const addr_t *a) { int n = 0; b[n++] = is4(a) ? 4 : 6; if (is4(a)) { memcpy(b + n, a->ip + 12, 4); n += 4; } else { memcpy(b + n, a->ip, 16); n += 16; } b[n++] = (u8)(a->port >> 8); b[n++] = (u8)a->port; return n; }
static void badge(u8 o[4]) { u8 h[32]; memset(h, 0, 32); mac(sec[0], h, "which", 5, 0, 0); memcpy(o, h, 4); }
static void make_code(void) {
    u8 b[220]; int n = 0, i, bits = 0, k = 0; u32 v = 0; u16 c; b[n++] = (u8)(NET_VERSION << 4 | role);
    if (role == 1) { memcpy(b + n, sec[0], 16); n += 16; } else { badge(b + n); n += 4; }
    for (i = 0; i < nmine && n < 190; i++) n += put_addr(b + n, &mine_[i]);
    c = crc(b, n); b[n++] = (u8)(c >> 8); b[n++] = (u8)c;
    k = sprintf(code, role == 1 ? "HMINVITE" : "HMREPLY");
    for (i = 0; i < n || bits > 0; ) { if (bits < 5 && i < n) { v = v << 8 | b[i++]; bits += 8; } if (bits < 5) { v <<= 5 - bits; bits = 5; } { static int at; if (!k) at = 0; if (k == (role == 1 ? 8 : 7)) at = 0; if (at++ % 8 == 0) code[k++] = '-'; } code[k++] = LET[v >> (bits - 5) & 31]; bits -= 5; }
    code[k] = 0; SecureZeroMemory(b, sizeof b); code_on = 1;
}
static int read_code(const char *s, int want, u8 *key, addr_t *a, int room) {       /* the number of addresses, -1: that is not such a code. It may stand in the middle of a message */
    static const char *const NAME[3] = { 0, "HMINVITE-", "HMREPLY-" }; const char *p = s; u8 b[260]; int n = 0, bits = 0, at, na = 0, keep = want == 1 ? 16 : 4; u32 v = 0; size_t l = strlen(NAME[want]);
    for (; *p && _strnicmp(p, NAME[want], l); p++) {} if (!*p) return -1; p += l;
    for (; *p; p++) {
        char c = *p; const char *q; if (c == '-' || c == '\r' || c == '\n') continue; if (c >= 'a' && c <= 'z') c -= 32; if (c == 'O') c = '0'; if (c == 'I' || c == 'L') c = '1';
        if (!(q = strchr(LET, c))) break; v = (v << 5 | (u32)(q - LET)) & 0xFFFFF; bits += 5; if (bits >= 8) { if (n >= (int)sizeof b) return -1; b[n++] = (u8)(v >> (bits - 8)); bits -= 8; }
    }
    if (n < 1 + keep + 2) return -1;
    for (at = n; at >= 1 + keep + 2; at--) if (crc(b, at - 2) == (b[at - 2] << 8 | b[at - 1])) break;       /* a word behind it that looks like more of it */
    if (at < 1 + keep + 2 || b[0] != (NET_VERSION << 4 | want)) return -1;
    n = at - 2; memcpy(key, b + 1, keep); at = 1 + keep;
    while (at < n && na < room) { if (b[at] == 4 && at + 7 <= n) { v4(&a[na], b + at + 1, (u16)(b[at + 5] << 8 | b[at + 6])); at += 7; } else if (b[at] == 6 && at + 19 <= n) { memcpy(a[na].ip, b + at + 1, 16); a[na].port = (u16)(b[at + 17] << 8 | b[at + 18]); at += 19; } else break; if (a[na].port) na++; }
    SecureZeroMemory(b, sizeof b); return na;
}
static void add_mine(const addr_t *a) { int i; if (!a->port) return; for (i = 0; i < nmine; i++) if (eq(&mine_[i], a)) return; if (nmine < (int)(sizeof mine_ / sizeof *mine_)) mine_[nmine++] = *a; }
static void add_cand(const addr_t *a) { int i; if (!a->port) return; for (i = 0; i < ncand; i++) if (eq(&cand[i], a)) return; if (ncand < (int)(sizeof cand / sizeof *cand)) cand[ncand++] = *a; }

/* ------------------------------------------------------------ what takes long: names, the router. A thread of its own, which nobody waits for */
typedef struct { LONG life; u16 port; int door; } help_t;
static volatile LONG helper_done, door_mine;
static addr_t outside; static int home_n; static addr_t home[6];
typedef struct { u8 ip[4]; int bits, kind, air; } net_t; static net_t nets[12]; static int nnets;      /* the networks that this computer is in; kind: NET_WAY_...; air: 2 Wi-Fi, 1 cable */
static u32 be(const u8 *p) { return (u32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static int in_net(const net_t *n, const u8 *ip) { u32 m = n->bits > 0 ? ~0u << (32 - n->bits) : 0; return (be(n->ip) & m) == (be(ip) & m); }
static int look_nets(net_t *o, int most) {       /* those with Radmin and the like first, then those with a way out, then the others */
    ULONG n = 32768; const ULONG how = GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER; IP_ADAPTER_ADDRESSES *b, *a; int pass, k = 0;
    if (getenv("HMBTN_NETVIA")) {        /* tests */
        u32 m = inet_addr(getenv("HMBTN_NETVPN") ? getenv("HMBTN_NETVPN") : "0.0.0.0"); if (m) { memcpy(o[k].ip, &m, 4); o[k].bits = 8; o[k].air = 0; o[k++].kind = NET_WAY_RADMIN; }
        m = inet_addr(getenv("HMBTN_NETME") ? getenv("HMBTN_NETME") : "10.0.0.2"); memcpy(o[k].ip, &m, 4); o[k].bits = 24; o[k].air = 1; o[k++].kind = NET_WAY_HOME; return k;
    }
    if (loop_()) { o->ip[0] = 127; o->ip[1] = o->ip[2] = 0; o->ip[3] = 1; o->bits = 32; o->air = 0; o->kind = NET_WAY_HOME; return 1; }
    b = malloc(n); if (b && GetAdaptersAddresses(AF_INET, how, 0, b, &n) == ERROR_BUFFER_OVERFLOW) { free(b); b = malloc(n); }
    if (b && !GetAdaptersAddresses(AF_INET, how, 0, b, &n)) for (pass = 0; pass < 3; pass++) for (a = b; a; a = a->Next) {
        IP_ADAPTER_UNICAST_ADDRESS *u; int kind = NET_WAY_HOME, p;
        if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        if (wcsstr(a->Description, L"Radmin") || wcsstr(a->FriendlyName, L"Radmin")) kind = NET_WAY_RADMIN; else if (wcsstr(a->Description, L"Tailscale") || wcsstr(a->Description, L"ZeroTier") || wcsstr(a->Description, L"Hamachi") || wcsstr(a->FriendlyName, L"Tailscale") || wcsstr(a->FriendlyName, L"ZeroTier") || wcsstr(a->FriendlyName, L"Hamachi")) kind = NET_WAY_VPN;
        p = kind != NET_WAY_HOME ? 0 : a->FirstGatewayAddress ? 1 : 2; if (p != pass) continue;
        for (u = a->FirstUnicastAddress; u && k < most; u = u->Next) { const u8 *ip = (u8 *)&((struct sockaddr_in *)u->Address.lpSockaddr)->sin_addr; if (ip[0] == 127 || (ip[0] == 169 && ip[1] == 254)) continue; memcpy(o[k].ip, ip, 4); o[k].bits = u->OnLinkPrefixLength > 32 ? 32 : u->OnLinkPrefixLength; o[k].air = kind != NET_WAY_HOME || !a->FirstGatewayAddress ? 0 : a->IfType == IF_TYPE_IEEE80211 ? 2 : a->IfType == IF_TYPE_ETHERNET_CSMACD ? 1 : 0; o[k++].kind = kind; }
    }
    free(b); return k;
}
static int way_of(const addr_t *a) { int i; if (is4(a)) for (i = 0; i < nnets; i++) if (in_net(&nets[i], a->ip + 12)) return nets[i].kind; return NET_WAY_INTERNET; }
static void my_home(void) {        /* the addresses in my own house and in private networks like Radmin VPN */
    int i; nnets = look_nets(nets, 12); home_n = 0; for (i = 0; i < nnets && home_n < 6; i++) v4(&home[home_n++], nets[i].ip, port);
}
static void nets_again(LONG mine) { net_t n[12]; int k = look_nets(n, 12); EnterCriticalSection(&cs); if (life == mine) { memcpy(nets, n, sizeof n); nnets = k; } LeaveCriticalSection(&cs); }        /* Radmin may be switched on later */

/* ------------------------------------------------------------ nearby: in the same house or in the same Radmin network. Whoever looks for a farm calls into these networks, the inviting
 * game answers with its name and half of a key. Nobody comes in like this by himself: the inviting player lets him in or not. Never answered: anybody out on the internet */
#define PUB 64
static BCRYPT_KEY_HANDLE pair; static u8 my_pub[PUB]; static int local_ = 1, asking; static u16 my_name[8];
static struct { int on, said; u8 pub[PUB], key[16]; u16 name[8]; addr_t from; u32 at; } guest_;       /* who asks; said: 1 let in, 2 no */
static int pair_make(void) {
    static BCRYPT_ALG_HANDLE alg; u8 b[8 + PUB]; ULONG n = 0; if (pair) { BCryptDestroyKey(pair); pair = 0; }
    if (!alg && BCryptOpenAlgorithmProvider(&alg, BCRYPT_ECDH_P256_ALGORITHM, 0, 0)) { alg = 0; return 0; }
    if (BCryptGenerateKeyPair(alg, &pair, 256, 0) || BCryptFinalizeKeyPair(pair, 0) || BCryptExportKey(pair, 0, BCRYPT_ECCPUBLIC_BLOB, b, sizeof b, &n, 0) || n != sizeof b) { if (pair) BCryptDestroyKey(pair); pair = 0; return 0; }
    memcpy(my_pub, b + 8, PUB); return 1;
}
static int pair_with(const u8 *his, int i_am_guest, u8 key[16]) {       /* the secret that only the two can make */
    BCRYPT_ALG_HANDLE alg; BCRYPT_KEY_HANDLE h = 0; BCRYPT_SECRET_HANDLE z = 0; u8 b[8 + PUB], raw[32], salt[16] = "hmbtn nearby", t[32 + 2 * PUB], o[32]; ULONG n = 0; int ok = 0; ULONG head[2] = { BCRYPT_ECDH_PUBLIC_P256_MAGIC, 32 }; BCryptBuffer kind = { sizeof BCRYPT_SHA256_ALGORITHM, KDF_HASH_ALGORITHM, (PVOID)BCRYPT_SHA256_ALGORITHM }; BCryptBufferDesc how = { BCRYPTBUFFER_VERSION, 1, &kind };
    if (!pair || BCryptOpenAlgorithmProvider(&alg, BCRYPT_ECDH_P256_ALGORITHM, 0, 0)) return 0;
    memcpy(b, head, 8); memcpy(b + 8, his, PUB);
    if (!BCryptImportKeyPair(alg, 0, BCRYPT_ECCPUBLIC_BLOB, &h, b, sizeof b, 0) && !BCryptSecretAgreement(pair, h, &z, 0) && !BCryptDeriveKey(z, BCRYPT_KDF_HASH, &how, raw, sizeof raw, &n, 0) && n == 32) {
        memcpy(t, raw, 32); memcpy(t + 32, i_am_guest ? his : my_pub, PUB); memcpy(t + 32 + PUB, i_am_guest ? my_pub : his, PUB); if (mac(salt, o, t, sizeof t, 0, 0)) { memcpy(key, o, 16); ok = 1; }
    }
    SecureZeroMemory(raw, sizeof raw); SecureZeroMemory(t, sizeof t); if (z) BCryptDestroySecret(z); if (h) BCryptDestroyKey(h); BCryptCloseAlgorithmProvider(alg, 0); return ok;
}
#define NEARBY 128                    /* all of them are as long: nobody gets back more than he has sent */
static void near_packet(u8 *b, int kind) { memset(b, 0, NEARBY); memcpy(b, MARK, 4); b[4] = (u8)kind; b[5] = NET_VERSION; b[6] = (u8)version; memcpy(b + 8, my_name, 16); memcpy(b + 24, my_pub, PUB); }
static void near_begin(void) { memset(&guest_, 0, sizeof guest_); pair_make(); }
static void near_end(void) { if (pair) BCryptDestroyKey(pair); pair = 0; memset(&guest_, 0, sizeof guest_); }
static void near_ask(void) { u8 b[NEARBY]; near_packet(b, K_ASK); memcpy(b + 88, soon.gn, 16); out_(&cand[0], b, NEARBY); }
static void hello_(int kind, int k, const addr_t *a, const u8 *x, const u8 *y, u8 what);
static void near_hear(const addr_t *a, const u8 *p, int n, u32 t) {
    u8 b[NEARBY]; if (role != 1 || !local_ || !pair || n != NEARBY || way_of(a) == NET_WAY_INTERNET) return;
    if (p[4] == K_SEEK) { near_packet(b, K_HERE); b[7] = cur.on; out_(a, b, NEARBY); return; }
    if (p[5] != NET_VERSION || p[6] != (u8)version || cur.on) return;
    if (guest_.on && !memcmp(guest_.pub, p + 24, PUB)) { guest_.at = t; guest_.from = *a; if (guest_.said == 2) { u8 k[16]; memcpy(k, sec[1], 16); memcpy(sec[1], guest_.key, 16); hello_(K_NO, 1, a, p + 88, 0, NET_NO_DECLINED); memcpy(sec[1], k, 16); } return; }
    if (guest_.on && since(t, guest_.at) < MS(5000)) return;        /* one after the other */
    memset(&guest_, 0, sizeof guest_); if (!pair_with(p + 24, 0, guest_.key)) return;
    memcpy(guest_.pub, p + 24, PUB); memcpy(guest_.name, p + 8, 16); guest_.from = *a; guest_.at = t; guest_.on = 1; rt_log("net: somebody nearby asks to come in\n");
}
static DWORD WINAPI helper(void *arg) {
    static const char *const NAME[2][2] = { { "stun.cloudflare.com", "3478" }, { "stun.l.google.com", "19302" } }; help_t h = *(help_t *)arg; int i, d = 0; u8 ip[4]; u16 op = 0; free(arg);
    for (i = 0; i < 2 && life == h.life; i++) {
        struct addrinfo hint, *r = 0, *q; int four = 0, six = 0; memset(&hint, 0, sizeof hint); hint.ai_socktype = SOCK_DGRAM; hint.ai_family = AF_UNSPEC;
        if (sim) { static const u8 PRET[2][4] = { { 198, 51, 100, 1 }, { 198, 51, 100, 2 } }; EnterCriticalSection(&cs); if (life == h.life) { v4(&stun[nstun].at, PRET[i], 3478); nstun++; } LeaveCriticalSection(&cs); SetEvent(wake); continue; }
        if (getaddrinfo(NAME[i][0], NAME[i][1], &hint, &r)) continue;
        EnterCriticalSection(&cs);
        if (life == h.life) for (q = r; q && nstun < NSTUN; q = q->ai_next) {
            if (q->ai_family == AF_INET && !four) { struct sockaddr_in *s = (void *)q->ai_addr; four = 1; v4(&stun[nstun++].at, (u8 *)&s->sin_addr, ntohs(s->sin_port)); }
            else if (q->ai_family == AF_INET6 && !six && !only4) { struct sockaddr_in6 *s = (void *)q->ai_addr; six = 1; memcpy(stun[nstun].at.ip, &s->sin6_addr, 16); stun[nstun++].at.port = ntohs(s->sin6_port); }
        }
        LeaveCriticalSection(&cs); freeaddrinfo(r); SetEvent(wake);
    }
    if (h.door && life == h.life) {
        d = door_open(h.port, ip, &op, &quit); EnterCriticalSection(&cs);
        if (d && life == h.life) { door_ = d; if (ip[0]) v4(&outside, ip, op); }
        LeaveCriticalSection(&cs); if (d && life != h.life) door_close();
    }
    if (life == h.life) { helper_done = 1; SetEvent(wake); }
    for (i = 1; life == h.life; i++) { Sleep(500); if (i % 10 == 0 && life == h.life) nets_again(h.life); if (d && i % 3600 == 0 && life == h.life) door_open(h.port, ip, &op, &quit); }       /* the router forgets it after two hours: every half hour again */
    return 0;
}
static void address_step(u32 t) {   /* until my code is made, and after it so that the way stays open */
    int i, left = 0, some = 0; if (cur.on) return;
    if (since(t, stun_at) >= 0) { stun_at = t + (code_on ? MS(12000) : MS(400)); for (i = 0; i < nstun; i++) if (code_on || !stun[i].done) stun_ask(i); }
    if (code_on) return;
    for (i = 0; i < nstun; i++) if (stun[i].done) some++; else left++;
    if ((helper_done && nstun && !left && since(t, began) > 0) || since(t, began) > MS(role == 1 ? 9000 : 5000) || (some && since(t, began) > MS(6000)) || (helper_done && some && since(t, began) > MS(2500))) {
        const addr_t *first = 0; nmine = 0; add_mine(&outside);
        for (i = 0; i < nstun; i++) if (stun[i].done) { if (is4(&stun[i].me)) { if (!first) first = &stun[i].me; else if (!memcmp(first->ip, stun[i].me.ip, 16) && first->port != stun[i].me.port) strict_ = 1; } add_mine(&stun[i].me); }
        if (door_ == 1 && first && memcmp(first->ip, outside.ip, 16)) door_ = 2;        /* the router's own address is not the one that the world sees */
        if (door_ == 1) strict_ = 0;
        for (i = 0; i < home_n; i++) add_mine(&home[i]);
        make_code(); if (state == NET_OPENING) state = NET_OPEN;
        rt_log("net: the code is ready, %d addresses, router %s%s\n", nmine, door_ == 1 ? "has opened" : door_ ? "is behind another one" : "has not opened", strict_ ? ", strict" : "");
    }
}

/* ------------------------------------------------------------ knocking */
static void hello_(int kind, int k, const addr_t *a, const u8 *x, const u8 *y, u8 what) {       /* mark, kind, version, 2 more, 16 and 16 bytes, seal */
    u8 b[72], m[32]; memset(b, 0, sizeof b); memcpy(b, MARK, 4); b[4] = (u8)kind; b[5] = NET_VERSION; b[6] = (u8)version; b[7] = what; if (x) memcpy(b + 8, x, 16); if (y) memcpy(b + 24, y, 16);
    if (mac(sec[k], m, b, 40, 0, 0)) { memcpy(b + 40, m, 16); out_(a, b, 56); }
}
static int hello_ok(const u8 *p, int n) { u8 m[32]; int k; if (n == 56) for (k = 0; k < 2; k++) if (sec_on[k] && mac(sec[k], m, p, 40, 0, 0) && same(m, p + 40, 16)) return k; return -1; }
static void hello_hear(const addr_t *a, const u8 *p, int n, u32 t) {
    int k = hello_ok(p, n); if (k < 0) { if (n == 56) st.strange++; return; }
    if (role == 1 && p[4] == K_HI) st.knocks++; else if (role == 2) st.back++;
    if (role == 1 && p[4] == K_HI) {
        if (p[5] != NET_VERSION || p[6] != (u8)version) { hello_(K_NO, k, a, p + 8, 0, NET_NO_VERSION); return; }
        if (cur.on && same(cur.gn, p + 8, 16)) { hello_(K_OK, k, a, cur.gn, cur.hn, 0); return; }
        if (cur.on && since(t, last_rx) < MS(3000)) { hello_(K_NO, k, a, p + 8, 0, NET_NO_BUSY); return; }
        if (!soon.on || !same(soon.gn, p + 8, 16)) { u8 hn[16]; if (!dice(hn, 16) || !keys_make(&soon, sec[k], p + 8, hn)) return; soon.sec = k; }
        hello_(K_OK, k, a, soon.gn, soon.hn, 0);
    } else if (role == 2 && !cur.on) {
        if (p[4] == K_PUNCH) { add_cand(a); return; }       /* that is where he really is */
        if (!same(soon.gn, p + 8, 16)) return;
        if (p[4] == K_NO) { refused = p[7]; return; }
        if (p[4] == K_OK) { if (!keys_make(&cur, sec[k], p + 8, p + 24)) return; to = *a; fresh(); last_tx = t - MS(1000); add_cand(a); }
    }
}

/* ------------------------------------------------------------ what comes and what goes */
static u32 r32(const u8 *p) { u32 v; memcpy(&v, p, 4); return v; }
static void acked(seg_t *s) { if (s->ok) return; s->ok = 1; if (since(s->sent, rack) > 0) rack = s->sent; if (cwnd < ssth) cwnd += 1; else cwnd += 1 / cwnd; if (cwnd > 400) cwnd = 400; }
static void heard_(const u8 *p, int n, u32 t) {
    int at = 24; u32 ts, echo, held, ack, sack[2], i; if (n < 24) return;
    ts = r32(p); echo = r32(p + 4); held = p[8] | p[9] << 8; ack = r32(p + 12); sack[0] = r32(p + 16); sack[1] = r32(p + 20);
    if (since(ts, his_ts) > 0 || !his_at) { his_ts = ts; his_at = t | 1; }
    if (echo && held < 65535) { s32 r = since(t, echo) - (s32)held; if (r >= 0 && r < MS(10000)) { float f = (float)r; if (!st.pings || (u32)r < st.ping_min) st.ping_min = (u32)r; if ((u32)r > st.ping_max) st.ping_max = (u32)r; if (st.pings) st.ping_step += abs(r - last_ping); st.ping_sum += r; last_ping = r; st.pings++; if (!srtt) { srtt = f + 0.1f; rttvar = f / 2; } else { rttvar += (fabsf(f - srtt) - rttvar) / 4; srtt += (f - srtt) / 8; } } }
    if (ack - tx_una <= tx_next - tx_una) {
        for (i = 0; i < 64; i++) if (sack[i / 32] >> i % 32 & 1) { u32 q = ack + 1 + i; if (q - tx_una < tx_next - tx_una && txs[q % WIN].seq == q) acked(&txs[q % WIN]); }
        while (tx_una != ack) { acked(&txs[tx_una % WIN]); tx_una++; }
        while (tx_una != tx_next && txs[tx_una % WIN].ok) tx_una++;
    }
    while (at < n) {
        int k = p[at++];
        if (k == F_SEG) {
            u32 q, l; if (at + 6 > n) return; q = r32(p + at); l = p[at + 4] | p[at + 5] << 8; at += 6; if (l > SEG || at + (int)l > n) return;
            if (!owed) owed = t | 1; owed_n++;
            if (q - rx_next < WIN) { seg_t *s = &rxs[q % WIN]; if (!s->ok) { s->ok = 1; s->seq = q; s->n = (u16)l; memcpy(s->d, p + at, l); } while (rxs[rx_next % WIN].ok) { s = &rxs[rx_next % WIN]; if (!push(&got, s->d, s->n)) { net_drop(); return; } got_all += s->n; s->ok = 0; rx_next++; } }
            at += (int)l;
        } else if (k == F_FAST) {
            u32 no, o, l; if (at + 10 > n) return; no = r32(p + at); o = r32(p + at + 4); l = p[at + 8] | p[at + 9] << 8; at += 10; if (l > SEG || at + (int)l > n) return;
            if ((s32)(no - fast_most) > 0) { if (nfast == FASTS) { memmove(fast_in, fast_in + 1, sizeof fast_in - sizeof *fast_in); nfast--; } fast_most = no; fast_in[nfast].no = no; fast_in[nfast].at = o; fast_in[nfast].n = (u16)l; memcpy(fast_in[nfast].d, p + at, l); if (nlook == FASTS) { memmove(look_in, look_in + 1, sizeof look_in - sizeof *look_in); memmove(look_at, look_at + 1, sizeof look_at - sizeof *look_at); nlook--; } look_in[nlook] = fast_in[nfast]; look_at[nlook++] = t; nfast++; }
            at += (int)l;
        } else if (k == F_BYE) { st.why = NET_END_BYE; rt_log("net: he has said good-bye\n"); apart(); return; }
        else return;
    }
}
static void data_hear(const addr_t *a, const u8 *p, int n, u32 t) {
    u64 no; u8 b[PACKET]; int l = n - HEAD - TAG; if (l < 0 || l > INSIDE) return; memcpy(&no, p + 6, 8);
    if (cur.on) {
        if (no <= cur.most && (cur.most - no >= 64 || cur.seen >> (cur.most - no) & 1)) return;       /* an old one */
        if (seal(cur.rx, 1, no, p, p + HEAD, (u32)l, b, (u8 *)p + HEAD + l)) {
            if (no > cur.most) { u64 d = no - cur.most; st.due += d > 1000 ? 1000 : (u32)d; cur.seen = d < 64 ? cur.seen << d | 1 : 1; win_n += d > 1000 ? 1000 : (u32)d; cur.most = no; to = *a; } else cur.seen |= 1ull << (cur.most - no);        /* his address may change on the way: the newest counts */
            st.came++; st.in += (u32)n + 28; { u32 q = (u32)since(t, last_rx) / 10; if (q < 1000000) { if (q > st.silent) st.silent = q; if (q > 250) st.holes++; } } win_got++; if (win_n >= 100) { float f = win_got >= win_n ? 0 : 1 - (float)win_got / win_n; loss_ += (f - loss_) * 0.3f; win_n = win_got = 0; }
            last_rx = t; heard_(b, l, t); return;
        }
    }
    if (role == 1 && soon.on && (!cur.on || since(t, last_rx) >= MS(3000)) && seal(soon.rx, 1, no, p, p + HEAD, (u32)l, b, (u8 *)p + HEAD + l)) {        /* the first word with the new keys: it is him, now */
        if (cur.on) st.why = NET_END_AGAIN;
        keys_off(&cur); cur = soon; memset(&soon, 0, sizeof soon); cur.most = no; cur.seen = 1; to = *a; fresh(); last_rx = t; last_tx = t - MS(1000); heard_(b, l, t);
    }
}
static void hear_all(u32 t) {
    u8 b[2048]; addr_t a; int n, k; if (ear != INVALID_SOCKET) for (k = 0; k < 50 && (n = in_(ear, &a, b, sizeof b)) >= 0; k++) if (n == NEARBY && !memcmp(b, MARK, 4) && b[4] == K_SEEK) near_hear(&a, b, n, t);
    for (k = 0; k < 400 && (n = in_(sock, &a, b, sizeof b)) >= 0; k++) {
        if (n >= 20 && stun_hear(b, n)) continue;
        if (n < HEAD + TAG || n > PACKET || memcmp(b, MARK, 4)) continue;
        if (b[4] == K_DATA) data_hear(&a, b, n, t); else if (b[4] == K_SEEK || b[4] == K_ASK) near_hear(&a, b, n, t); else hello_hear(&a, b, n, t);
    }
}
static void packet(u8 *in, int n, u32 t, int everywhere) {     /* in: 24 bytes of room, then the frames */
    u8 b[PACKET]; u32 v[6], i; int k; u32 held; memset(v, 0, sizeof v);
    v[0] = t ? t : 1; held = his_at ? t - his_at : 65535; v[1] = his_at ? his_ts : 0; v[2] = held > 65535 ? 65535 : held; v[3] = rx_next; for (i = 0; i < 64; i++) { u32 q = rx_next + 1 + i; if (rxs[q % WIN].ok && rxs[q % WIN].seq == q) v[4 + i / 32] |= 1u << i % 32; }
    memcpy(in, v, 24); memcpy(b, MARK, 4); b[4] = K_DATA; b[5] = 0; cur.no++; memcpy(b + 6, &cur.no, 8);
    if (!seal(cur.tx, 0, cur.no, b, in, (u32)n, b + HEAD, b + HEAD + n)) return;
    out_(&to, b, HEAD + n + TAG); if (everywhere) for (k = 0; k < ncand; k++) if (!eq(&cand[k], &to)) out_(&cand[k], b, HEAD + n + TAG);
    last_tx = t; owed = owed_n = 0; st.out += (u32)n + HEAD + TAG + 28;
}
static int put_seg(u8 *f, int *n, const seg_t *s) { if (*n + 7 + s->n > INSIDE) return 0; f[(*n)++] = F_SEG; memcpy(f + *n, &s->seq, 4); memcpy(f + *n + 4, &s->n, 2); memcpy(f + *n + 6, s->d, s->n); *n += 6 + s->n; return 1; }
static int due(const seg_t *s, u32 t) { float rto = srtt ? srtt + 4 * rttvar + MS(20) : MS(400), reo = srtt / 4 + MS(6); int c = s->copies > 6 ? 6 : s->copies; if (rto < MS(60)) rto = MS(60); rto *= c > 1 ? (float)c : 1; if (rto > MS(2000)) rto = MS(2000); return since(t, s->sent) > (s32)rto || since(rack, s->sent) > (s32)reo; }
static void send_all(u32 t) {
    int burst; u32 q, room; u8 f[INSIDE + 8]; if (!cur.on) return;
    for (room = 0, q = tx_una; q != tx_next; q++) if (!txs[q % WIN].ok) room += txs[q % WIN].n + 60u;
    while (pend.n > pend.at && tx_end - tx_una < WIN && tx_end - tx_next < 8) { seg_t *s = &txs[tx_end % WIN]; u32 l = pend.n - pend.at; if (l > SEG) l = SEG; s->seq = tx_end++; s->n = (u16)l; s->ok = s->copies = 0; s->sent = s->copy = t; memcpy(s->d, pend.p + pend.at, l); pend.at += l; }
    for (burst = 0; burst < 24; burst++) {
        int n = 24;
        if (fast_new) { fast_new = 0; f[n++] = F_FAST; memcpy(f + n, &fast_out.no, 4); memcpy(f + n + 4, &fast_out.at, 4); memcpy(f + n + 8, &fast_out.n, 2); memcpy(f + n + 10, fast_out.d, fast_out.n); n += 10 + fast_out.n; }
        for (q = tx_una; q != tx_next; q++) { seg_t *s = &txs[q % WIN]; if (s->ok) continue; if (due(s, t)) { if (!put_seg(f, &n, s)) break; if (since(s->sent, cut_at) > 0) { ssth = cwnd * 0.6f; if (ssth < 16) ssth = 16; cwnd = ssth; cut_at = t; } s->sent = s->copy = t; s->copies++; st.again++; } }
        while (tx_next != tx_end && room < cwnd * SEG) { seg_t *s = &txs[tx_next % WIN]; if (!put_seg(f, &n, s)) break; room += s->n + 60u; s->sent = s->copy = t; s->copies = 1; tx_next++; }
        if (n > 24) for (q = tx_una; q != tx_next; q++) { seg_t *s = &txs[q % WIN]; if (s->ok || s->n > 400 || s->copies > 4 || since(t, s->copy) < MS(12)) continue; if (n + 7 + s->n > 900 || !put_seg(f, &n, s)) break; s->copy = t; s->copies++; }        /* small ones ride along again until he has them */
        if (n > 24 || (owed && (owed_n > 1 || since(t, owed) > MS(12))) || since(t, last_tx) > MS(100)) packet(f, n, t, since(t, last_rx) > MS(1500) && burst == 0); else break;
        if (n == 24) break;
    }
}
static void step_(u32 t) {
    int i; address_step(t);
    if (cur.on && since(t, last_rx) > MS(GONE_MS)) { st.why = NET_END_SILENT; st.silent = GONE_MS; st.holes++; rt_log("net: no word from the other game for %d s\n", GONE_MS / 1000); apart(); }
    if (!cur.on && role == 2 && since(t, last_try) >= MS(250)) { last_try = t; if (asking) near_ask(); for (i = 0; i < ncand; i++) hello_(K_HI, 0, &cand[i], soon.gn, 0, 0); }
    if (!cur.on && role == 1 && ncand && since(t, last_try) >= MS(250)) { u8 r[16]; last_try = t; dice(r, 16); for (i = 0; i < ncand; i++) hello_(K_PUNCH, 0, &cand[i], r, 0, 0); }
    send_all(t);
}
static DWORD WINAPI worker(void *arg) {
    HANDLE h[2] = { heard, wake }; (void)arg;
    while (!quit) {
        u32 t; WaitForMultipleObjects(2, h, FALSE, cur.on ? 5 : 50); WSAResetEvent(heard);
        EnterCriticalSection(&cs); t = now_(); hear_all(t); step_(t); LeaveCriticalSection(&cs);
    }
    return 0;
}

/* ------------------------------------------------------------ for the game */
static int start(int door) {
    WSADATA w; help_t *h; if (!cs_on) { InitializeCriticalSection(&cs); wake = CreateEventA(0, FALSE, FALSE, 0); cs_on = 1; atexit(net_stop); }
    if (!crypt_init()) return NET_NOCRYPT;
    if (WSAStartup(MAKEWORD(2, 2), &w)) return NET_NOSOCKET;
    if (!socket_open()) { WSACleanup(); return NET_NOSOCKET; }
    if (!txs) { txs = calloc(WIN, sizeof *txs); rxs = calloc(WIN, sizeof *rxs); if (!txs || !rxs) { closesocket(sock); sock = INVALID_SOCKET; WSACleanup(); return NET_NOSOCKET; } }
    quit = 0; memset(&st, 0, sizeof st); InterlockedIncrement(&life); keys_off(&cur); keys_off(&soon); if (role == 2) dice(soon.gn, 16); refused = door_ = strict_ = 0; nstun = nmine = 0; code_on = 0; helper_done = 0; memset(stun, 0, sizeof stun); memset(&outside, 0, sizeof outside);
    began = stun_at = now_(); last_try = began - MS(10000); my_home();
    h = malloc(sizeof *h); h->life = life; h->port = port; h->door = door; { HANDLE t = CreateThread(0, 0, helper, h, 0, 0); if (t) CloseHandle(t); else { free(h); helper_done = 1; } }
    door_mine = door; thread = CreateThread(0, 0, worker, 0, 0, 0); return NET_OK;
}
void net_version(int v) { version = v; }
int net_invite(int door) { int r; if (role) return NET_NOSOCKET; if (!crypt_init() || !dice(sec[0], 16)) return NET_NOCRYPT; sec_on[0] = 1; sec_on[1] = 0; role = 1; ncand = 0; state = NET_OPENING; near_begin(); if ((r = start(door)) != NET_OK) { role = 0; state = NET_OFF; } return r; }
int net_join(const char *c, int door) {
    addr_t a[24]; u8 key[16]; int n, r; if (role) return NET_NOSOCKET; (void)door;
    if ((n = read_code(c, 1, key, a, 24)) <= 0) return NET_BADCODE;
    memcpy(sec[0], key, 16); sec_on[0] = 1; sec_on[1] = 0; asking = 0; memcpy(cand, a, sizeof *a * (size_t)n); ncand = n; role = 2; state = NET_TRYING; if ((r = start(0)) != NET_OK) { role = 0; state = NET_OFF; } return r;
}
int net_reply(const char *c) {
    addr_t a[24]; u8 key[16], me[4]; int n, i; if (role != 1) return NET_BADCODE; if ((n = read_code(c, 2, key, a, 24)) <= 0) return NET_BADCODE;
    badge(me); if (memcmp(me, key, 4)) return NET_NOTMINE;
    EnterCriticalSection(&cs); ncand = 0; for (i = 0; i < n; i++) add_cand(&a[i]); last_try = now_() - MS(10000); LeaveCriticalSection(&cs); SetEvent(wake); return NET_OK;
}
void net_stop(void) {
    if (!role) return;
    EnterCriticalSection(&cs); if (cur.on) { int i; u8 f[32]; for (i = 0; i < 3; i++) { f[24] = F_BYE; packet(f, 25, now_(), 0); } } InterlockedExchange(&quit, 1); InterlockedIncrement(&life); LeaveCriticalSection(&cs);
    SetEvent(wake); if (thread) { WaitForSingleObject(thread, 3000); CloseHandle(thread); thread = 0; }
    EnterCriticalSection(&cs); closesocket(sock); sock = INVALID_SOCKET; if (ear != INVALID_SOCKET) closesocket(ear); ear = INVALID_SOCKET; WSACloseEvent(heard); keys_off(&cur); keys_off(&soon); SecureZeroMemory(sec, sizeof sec); sec_on[0] = sec_on[1] = 0; asking = 0; near_end(); memset(code, 0, sizeof code); code_on = ncand = nmine = 0; role = 0; state = NET_OFF; LeaveCriticalSection(&cs);
    if (door_) door_close(); door_ = 0; WSACleanup();
}
#define LOCKED(type, def, what) type r_ = def; if (!cs_on || !role) return r_; EnterCriticalSection(&cs); what; LeaveCriticalSection(&cs); return r_
int net_state(void) { LOCKED(int, NET_OFF, r_ = state); }
int net_refused(void) { LOCKED(int, 0, r_ = refused); }
int net_door(void) { LOCKED(int, 0, r_ = door_); }
int net_strict(void) { LOCKED(int, 0, r_ = strict_); }
int net_code(char *p, u32 room) { LOCKED(int, 0, if (code_on) { snprintf(p, room, "%s", code); r_ = 1; }); }
u32 net_session(void) { LOCKED(u32, 0, r_ = cur.on ? session : 0); }
void net_drop(void) { if (!cs_on || !role) return; EnterCriticalSection(&cs); if (cur.on) { u8 f[32]; f[24] = F_BYE; packet(f, 25, now_(), 0); st.why = NET_END_MINE; apart(); } LeaveCriticalSection(&cs); }
u32 net_quiet(void) { LOCKED(u32, 0, if (cur.on) r_ = (now_() - last_rx) / 10); }
int net_ping(void) { LOCKED(int, 0, r_ = (int)(srtt / 10 + 0.5f)); }
void net_look(char *o) { o[0] = 0; if (!cs_on) return; EnterCriticalSection(&cs); sprintf(o, "out %u of %u, window %.0f, waits %u, his %u+%u read %u, his place %d waits from %u", tx_next - tx_una, tx_end - tx_una, cwnd, pend.n - pend.at, rx_next, got_all, got.at == got.n, nfast, nfast ? fast_in[0].at : 0); LeaveCriticalSection(&cs); }        /* tests */
int net_loss(void) { LOCKED(int, 0, r_ = (int)(loss_ * 1000 + 0.5f)); }
void net_send(const void *p, u32 n) { if (!cs_on || !role || !n) return; EnterCriticalSection(&cs); if (cur.on && !bye) { if (pend.n - pend.at > 16000000 || !push(&pend, p, n)) { st.why = NET_END_FULL; apart(); } else sent_all += n; } LeaveCriticalSection(&cs); }
void net_flush(void) { if (cs_on && role) SetEvent(wake); }
void net_fast(const void *p, u32 n) { if (!cs_on || !role || n > SEG) return; EnterCriticalSection(&cs); if (cur.on) { fast_out.no = ++fast_no; fast_out.at = sent_all; fast_out.n = (u16)n; memcpy(fast_out.d, p, n); fast_new = 1; } LeaveCriticalSection(&cs); SetEvent(wake); }
u32 net_read(void *p, u32 room) { LOCKED(u32, 0, r_ = got.n - got.at; if (r_ > room) r_ = room; if (r_) { memcpy(p, got.p + got.at, r_); got.at += r_; }); }
u32 net_fast_look(void *p, u32 room, float *ago) {      /* all of them, as soon as they are here: only to look at */
    LOCKED(u32, 0, if (nlook) { r_ = look_in[0].n < room ? look_in[0].n : room; memcpy(p, look_in[0].d, r_); *ago = (float)since(now_(), look_at[0]) / MS(1); nlook--; memmove(look_in, look_in + 1, sizeof *look_in * (size_t)nlook); memmove(look_at, look_at + 1, sizeof *look_at * (size_t)nlook); });
}
u32 net_fast_read(void *p, u32 room) {        /* only when everything that he had sent before it has been read */
    LOCKED(u32, 0, if (nfast && got.at == got.n && (s32)(got_all - fast_in[0].at) >= 0) { r_ = fast_in[0].n < room ? fast_in[0].n : room; memcpy(p, fast_in[0].d, r_); nfast--; memmove(fast_in, fast_in + 1, sizeof *fast_in * (size_t)nfast); });
}
int net_way(void) { LOCKED(int, 0, if (cur.on) r_ = way_of(&to)); }
void net_local(int on) { local_ = on; }
void net_tell(net_told_t *o) {
    int i; memset(o, 0, sizeof *o); if (!cs_on || !role) return; EnterCriticalSection(&cs); *o = st; memset(&st, 0, sizeof st);
    o->code = code_on; o->door = door_; o->strict = strict_; o->asked = nstun; for (i = 0; i < nstun; i++) o->answered += stun[i].done;
    for (i = 0; i < nmine; i++) if (way_of(&mine_[i]) == NET_WAY_INTERNET) { if (is4(&mine_[i])) o->old_++; else o->new_++; }
    for (i = 0; i < nnets; i++) { if (nets[i].kind == NET_WAY_HOME) o->home++; else if (nets[i].kind == NET_WAY_RADMIN) o->radmin++; else o->vpn++; if (!o->air) o->air = nets[i].air; }
    for (i = 0; i < ncand; i++) { int w = way_of(&cand[i]); if (w == NET_WAY_INTERNET) o->at_out++; else if (w == NET_WAY_HOME) o->at_home++; else o->at_vpn++; }
    o->six = cur.on && !is4(&to); o->waits = (int)(pend.n - pend.at); LeaveCriticalSection(&cs);
}
void net_name(const u16 *n) { if (cs_on) EnterCriticalSection(&cs); memcpy(my_name, n, 16); if (cs_on) LeaveCriticalSection(&cs); }
int net_asks(u16 *name, int *way) {        /* somebody nearby would like to come in */
    LOCKED(int, 0, if (role == 1 && guest_.on && !guest_.said && !cur.on && since(now_(), guest_.at) < MS(5000)) { r_ = 1; memcpy(name, guest_.name, 16); if (way) *way = way_of(&guest_.from); });
}
void net_let(int in) {
    if (!cs_on || role != 1) return; EnterCriticalSection(&cs);
    if (guest_.on && !guest_.said) { guest_.said = in ? 1 : 2; if (in) { memcpy(sec[1], guest_.key, 16); sec_on[1] = 1; } }
    LeaveCriticalSection(&cs);
}
/* who looks for a farm: a socket of its own, as long as the page is open */
static SOCKET seek_s = INVALID_SOCKET; static struct sockaddr_in seek_via; static int seek_sim;
static struct { addr_t at; u8 pub[PUB]; u16 name[8]; int busy, way, other; u32 seen; } found[8]; static int nfound_;
void net_seek(int on) {
    static u32 last, looked; static net_t n[12]; static int nn; WSADATA w; u32 t = now_(); int i, k, l; u8 b[2048]; struct sockaddr_in s;
    if (!on || !local_ || role) { if (seek_s != INVALID_SOCKET) { closesocket(seek_s); seek_s = INVALID_SOCKET; WSACleanup(); } nfound_ = 0; return; }
    if (seek_s == INVALID_SOCKET) {
        int one = 1; u_long yes = 1; DWORD no = 0, g; const char *e = getenv("HMBTN_NETVIA"); if (WSAStartup(MAKEWORD(2, 2), &w)) return;
        if ((seek_s = socket(AF_INET, SOCK_DGRAM, 0)) == INVALID_SOCKET) { WSACleanup(); return; }
        seek_sim = 0; if (e && strchr(e, ':')) { char h[64]; snprintf(h, sizeof h, "%s", e); *strchr(h, ':') = 0; memset(&seek_via, 0, sizeof seek_via); seek_via.sin_family = AF_INET; seek_via.sin_port = htons((u_short)atoi(strchr(e, ':') + 1)); seek_via.sin_addr.s_addr = inet_addr(h); seek_sim = 1; }
        setsockopt(seek_s, SOL_SOCKET, SO_BROADCAST, (char *)&one, sizeof one); ioctlsocket(seek_s, FIONBIO, &yes); WSAIoctl(seek_s, SIO_UDP_CONNRESET, &no, sizeof no, 0, 0, &g, 0, 0);
        memset(&s, 0, sizeof s); s.sin_family = AF_INET; s.sin_addr.s_addr = htonl(seek_sim || loop_() ? INADDR_LOOPBACK : INADDR_ANY); bind(seek_s, (struct sockaddr *)&s, sizeof s); last = t - MS(5000); looked = t - MS(9000); nfound_ = 0;
    }
    if (since(t, looked) >= MS(6000)) { looked = t; nn = look_nets(n, 12); }
    if (since(t, last) >= MS(1000)) {
        last = t; near_packet(b, K_SEEK); memset(b + 24, 0, PUB);
        for (i = 0; i < nn; i++) for (k = 0; k < 3; k++) {       /* everybody in this network; the inviting game listens at the first of these numbers that was free */
            u32 a = be(n[i].ip) | (n[i].bits < 32 ? ~0u >> n[i].bits : 0); memset(&s, 0, sizeof s); s.sin_family = AF_INET; s.sin_addr.s_addr = htonl(a); s.sin_port = htons((u_short)(EAR + k));
            if (seek_sim) { u8 q[NEARBY + 6]; memcpy(q, &s.sin_addr, 4); memcpy(q + 4, &s.sin_port, 2); memcpy(q + 6, b, NEARBY); sendto(seek_s, (char *)q, NEARBY + 6, 0, (struct sockaddr *)&seek_via, sizeof seek_via); } else sendto(seek_s, (char *)b, NEARBY, 0, (struct sockaddr *)&s, sizeof s);
        }
    }
    for (l = sizeof s; (k = recvfrom(seek_s, (char *)b, sizeof b, 0, (struct sockaddr *)&s, &l)) >= 0; l = sizeof s) {
        addr_t a; u8 *p = b; int way = 0; if (seek_sim) { if (k < 6) continue; v4(&a, b, (u16)(b[4] << 8 | b[5])); p += 6; k -= 6; } else v4(&a, (u8 *)&s.sin_addr, ntohs(s.sin_port));
        if (k != NEARBY || memcmp(p, MARK, 4) || p[4] != K_HERE) continue;
        for (i = 0; i < nn && !way; i++) if (in_net(&n[i], a.ip + 12)) way = n[i].kind; if (!way) continue;
        for (i = 0; i < nfound_ && memcmp(found[i].pub, p + 24, PUB); i++) {}        /* the same farm through two networks is one farm */
        if (i == nfound_) { if (nfound_ == 8) continue; nfound_++; memcpy(found[i].pub, p + 24, PUB); found[i].at = a; found[i].way = way; } else if (way == NET_WAY_HOME && found[i].way != way) { found[i].at = a; found[i].way = way; }        /* the shorter way */
        memcpy(found[i].name, p + 8, 16); found[i].busy = p[7] != 0; found[i].other = p[5] != NET_VERSION || p[6] != (u8)version; found[i].seen = t;
    }
    for (i = 0; i < nfound_; ) if (since(t, found[i].seen) > MS(4000)) { memmove(found + i, found + i + 1, sizeof *found * (size_t)(nfound_ - i - 1)); nfound_--; } else i++;
}
int net_found(int i, u16 *name, int *way, int *how) { if (i < 0 || i >= nfound_) return 0; memcpy(name, found[i].name, 16); *way = found[i].way; *how = found[i].other ? NET_NO_VERSION : found[i].busy ? NET_NO_BUSY : 0; return 1; }
int net_join_found(int i) {
    int r; u8 pub[PUB]; addr_t a; if (role || i < 0 || i >= nfound_) return NET_BADCODE; if (!crypt_init()) return NET_NOCRYPT;
    memcpy(pub, found[i].pub, PUB); a = found[i].at; if (!pair_make() || !pair_with(pub, 1, sec[0])) return NET_NOCRYPT;
    net_seek(0); sec_on[0] = 1; sec_on[1] = 0; cand[0] = a; ncand = 1; asking = 1; role = 2; state = NET_TRYING; if ((r = start(0)) != NET_OK) { role = 0; state = NET_OFF; asking = 0; } return r;
}
int net_asking(void) { return role == 2 && asking && net_state() == NET_TRYING; }
