/*
 * Leica FOTOS Standalone HTTP/1.1 Daemon for Samsung NX2000 (ARMv7 -nostdlib)
 *
 * Exact drop-in replacement for BusyBox `httpd -p 192.168.0.1:80`:
 *  - Launched standalone from autoexec.sh AFTER wlan.sh brings up 192.168.0.1
 *  - Immediately daemonizes (fork + setsid + chdir("/") + /dev/null stdio) -> zero link to leica_m11
 *  - Binds ONLY 192.168.0.1:80 and sleeps silently in blocking accept() (~300 KB RAM idle)
 *  - Lazily maps 5.8 MB scan/JSON arena on first /api/photos and releases after 45s idle
 *  - Supports full SD capacity (131K photos), Film/Develop transfer gate, phone geo/time sync,
 *    streaming ZIP, EXIF metadata, fast film-print thumbnails, and built-in Chinese Leica FOTOS Web App
 */

typedef unsigned char      uint8_t;
typedef signed char        int8_t;
typedef unsigned short     uint16_t;
typedef short              int16_t;
typedef unsigned int       uint32_t;
typedef int                int32_t;
typedef unsigned long long uint64_t;
typedef long long          int64_t;
typedef unsigned long      size_t;

#ifndef NULL
#define NULL ((void *)0)
#endif

#define SYS_EXIT          1
#define SYS_FORK          2
#define SYS_READ          3
#define SYS_WRITE         4
#define SYS_OPEN          5
#define SYS_CLOSE         6
#define SYS_UNLINK        10
#define SYS_CHDIR         12
#define SYS_LSEEK         19
#define SYS_GETPID        20
#define SYS_RENAME        38
#define SYS_MKDIR         39
#define SYS_DUP2          63
#define SYS_SETSID        66
#define SYS_MUNMAP        91
#define SYS_SETPRIORITY   97
#define SYS_WAIT4         114
#define SYS_NANOSLEEP     162
#define SYS_POLL          168
#define SYS_MMAP2         192
#define SYS_GETDENTS64    217
#define SYS_CLOCK_GETTIME 263
#define SYS_SOCKET        281
#define SYS_BIND          282
#define SYS_LISTEN        284
#define SYS_ACCEPT        285
#define SYS_SEND          289

#define O_RDONLY   0
#define O_WRONLY   1
#define O_RDWR     2
#define O_CREAT    0x40
#define O_TRUNC    0x200
#define O_APPEND   0x400

#define SOCK_STREAM 1
#define POLLIN      0x0001

static inline long sc0(long nr) {
    register long r7 __asm__("r7") = nr;
    register long r0 __asm__("r0");
    __asm__ volatile("svc #0" : "=r"(r0) : "r"(r7) : "memory");
    return r0;
}

static inline long sc1(long nr, long a) {
    register long r7 __asm__("r7") = nr;
    register long r0 __asm__("r0") = a;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7) : "memory");
    return r0;
}

static inline long sc2(long nr, long a, long b) {
    register long r7 __asm__("r7") = nr;
    register long r0 __asm__("r0") = a;
    register long r1 __asm__("r1") = b;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r7) : "memory");
    return r0;
}

static inline long sc3(long nr, long a, long b, long c) {
    register long r7 __asm__("r7") = nr;
    register long r0 __asm__("r0") = a;
    register long r1 __asm__("r1") = b;
    register long r2 __asm__("r2") = c;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory");
    return r0;
}

static inline long sc4(long nr, long a, long b, long c, long d) {
    register long r7 __asm__("r7") = nr;
    register long r0 __asm__("r0") = a;
    register long r1 __asm__("r1") = b;
    register long r2 __asm__("r2") = c;
    register long r3 __asm__("r3") = d;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r3), "r"(r7) : "memory");
    return r0;
}

static inline long sc6(long nr, long a, long b, long c, long d, long e, long f) {
    register long r7 __asm__("r7") = nr;
    register long r0 __asm__("r0") = a;
    register long r1 __asm__("r1") = b;
    register long r2 __asm__("r2") = c;
    register long r3 __asm__("r3") = d;
    register long r4 __asm__("r4") = e;
    register long r5 __asm__("r5") = f;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5), "r"(r7) : "memory");
    return r0;
}

void *memset(void *dst, int v, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    for (size_t i = 0; i < n; i++) p[i] = (uint8_t)v;
    return dst;
}

void *memcpy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < n; i++) d[i] = s[i];
    return dst;
}

static uint32_t udiv32(uint32_t n, uint32_t d, uint32_t *rem_out) {
    if (d == 0) { if (rem_out) *rem_out = 0; return 0; }
    uint32_t q = 0, r = 0;
    for (int i = 31; i >= 0; i--) {
        r = (r << 1) | ((n >> i) & 1u);
        if (r >= d) { r -= d; q |= 1u << i; }
    }
    if (rem_out) *rem_out = r;
    return q;
}

unsigned int __aeabi_uidiv(unsigned int n, unsigned int d) { return udiv32(n, d, NULL); }
unsigned long long __aeabi_uidivmod(unsigned int n, unsigned int d) {
    uint32_t r = 0, q = udiv32(n, d, &r);
    return (unsigned long long)q | ((unsigned long long)r << 32);
}
int __aeabi_idiv(int n, int d) {
    if (d == 0) return 0;
    int neg = ((n < 0) ^ (d < 0));
    uint32_t un = (n < 0) ? (uint32_t)(-n) : (uint32_t)n;
    uint32_t ud = (d < 0) ? (uint32_t)(-d) : (uint32_t)d;
    uint32_t q = udiv32(un, ud, NULL);
    return neg ? -(int)q : (int)q;
}
unsigned long long __aeabi_idivmod(int n, int d) {
    if (d == 0) return 0;
    int neg_q = ((n < 0) ^ (d < 0));
    int neg_r = (n < 0);
    uint32_t un = (n < 0) ? (uint32_t)(-n) : (uint32_t)n;
    uint32_t ud = (d < 0) ? (uint32_t)(-d) : (uint32_t)d;
    uint32_t rem = 0, q = udiv32(un, ud, &rem);
    int32_t sq = neg_q ? -(int32_t)q : (int32_t)q;
    int32_t sr = neg_r ? -(int32_t)rem : (int32_t)rem;
    return (unsigned long long)(uint32_t)sq | ((unsigned long long)(uint32_t)sr << 32);
}

static void msleep(uint32_t ms) {
    struct { long tv_sec; long tv_nsec; } ts;
    uint32_t rem = 0;
    ts.tv_sec = (long)udiv32(ms, 1000u, &rem);
    ts.tv_nsec = (long)(rem * 1000000u);
    sc2(SYS_NANOSLEEP, (long)&ts, 0);
}

static int write_all(int fd, const void *buf, uint32_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    uint32_t done = 0;
    while (done < len) {
        long w = sc3(SYS_WRITE, fd, (long)(p + done), (long)(len - done));
        if (w == -4) continue;
        if (w <= 0) return -1;
        done += (uint32_t)w;
    }
    return 0;
}

static int read_all(int fd, void *buf, uint32_t len) {
    uint8_t *p = (uint8_t *)buf;
    uint32_t done = 0;
    while (done < len) {
        long r = sc3(SYS_READ, fd, (long)(p + done), (long)(len - done));
        if (r == -4) continue;
        if (r <= 0) return -1;
        done += (uint32_t)r;
    }
    return 0;
}

static int str_len(const char *s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}

static void str_copy(char *dst, const char *src, int cap) {
    int i = 0;
    for (; src[i] && i + 1 < cap; i++) dst[i] = src[i];
    dst[i] = 0;
}

static void str_cat(char *dst, const char *src, int cap) {
    int n = str_len(dst);
    int i = 0;
    for (; src[i] && n + i + 1 < cap; i++) dst[n + i] = src[i];
    dst[n + i] = 0;
}

static int str_equal(const char *a, const char *b) {
    while (*a && *b) { if (*a != *b) return 0; a++; b++; }
    return *a == *b;
}

static void int_to_str(int v, char *out) {
    char tmp[16];
    int p = 0, neg = 0;
    if (v < 0) { neg = 1; v = -v; }
    if (v == 0) { tmp[p++] = '0'; }
    else {
        uint32_t u = (uint32_t)v;
        while (u > 0) { uint32_t r = 0; u = udiv32(u, 10u, &r); tmp[p++] = (char)('0' + r); }
    }
    int o = 0;
    if (neg) out[o++] = '-';
    while (p > 0) out[o++] = tmp[--p];
    out[o] = 0;
}

static void fmt_3digit(int v, char out[4]) {
    if (v < 0) v = 0;
    if (v > 999) v = 999;
    uint32_t r1 = 0, q1 = udiv32((uint32_t)v, 100u, &r1);
    uint32_t r2 = 0, q2 = udiv32(r1, 10u, &r2);
    out[0] = (char)('0' + q1);
    out[1] = (char)('0' + q2);
    out[2] = (char)('0' + r2);
    out[3] = 0;
}

#include "mfilm_darkroom.h"

/* Minimal M11-LOOKS.CFG state for /api/looks endpoints */
#define FILM_LOOKS_CFG_PATH "/mnt/mmc/M11-LOOKS.CFG"
#define FILM_LOOKS_VER_PATH "/tmp/m11_looks_ver"

static char g_clook_name[MFILM_CUSTOM_SLOTS][28] = {
    "Leica Brass", "Leica Classic", "Leica Selenium", "", "", ""
};
static char g_clook_code[MFILM_CUSTOM_SLOTS][8] = {
    "BRS", "CLS", "SEL", "", "", ""
};
static char g_clook_desc[MFILM_CUSTOM_SLOTS][56] = {
    "Warm golden analog charm, elevated highlights",
    "Analog cinema contrast with greenish depth",
    "Classic selenium-toned silver monochrome",
    "", "", ""
};
static uint32_t g_clook_accent[MFILM_CUSTOM_SLOTS] = {
    0xFFD49B3Au, 0xFF3E8E68u, 0xFF9A8B78u, 0xFFE2001Au, 0xFFE2001Au, 0xFFE2001Au
};

static int film_parse_signed(const char **pp) {
    const char *p = *pp;
    while (*p == ' ' || *p == ',') p++;
    int neg = 0;
    if (*p == '-') { neg = 1; p++; }
    else if (*p == '+') p++;
    int v = 0;
    while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; }
    if (*p == ',') p++;
    *pp = p;
    return neg ? -v : v;
}

static uint32_t film_parse_hex32(const char *s) {
    uint32_t v = 0;
    for (int i = 0; s[i]; i++) {
        char c = s[i];
        uint32_t d;
        if (c >= '0' && c <= '9') d = (uint32_t)(c - '0');
        else if (c >= 'A' && c <= 'F') d = (uint32_t)(c - 'A' + 10);
        else if (c >= 'a' && c <= 'f') d = (uint32_t)(c - 'a' + 10);
        else continue;
        v = (v << 4) | d;
    }
    return 0xFF000000u | (v & 0x00FFFFFFu);
}

static void film_custom_looks_sync_stock(int slot) { (void)slot; }

static void film_custom_looks_load(void) {
    long fd = sc3(SYS_OPEN, (long)FILM_LOOKS_CFG_PATH, O_RDONLY, 0);
    if (fd < 0) return;
    char buf[2048];
    long n = sc3(SYS_READ, fd, (long)buf, (long)(sizeof(buf) - 1));
    sc1(SYS_CLOSE, fd);
    if (n <= 0) return;
    buf[n] = 0;
    for (int s = 0; s < MFILM_CUSTOM_SLOTS; s++) g_custom_look_used[s] = 0;
    const char *p = buf;
    while (*p) {
        const char *eol = p;
        while (*eol && *eol != '\n' && *eol != '\r') eol++;
        if (eol > p && *p >= '0' && *p <= '5' && p[1] == '|') {
            int slot = *p - '0';
            const char *q = p + 2;
            char flds[5][64];
            for (int f_i = 0; f_i < 5; f_i++) flds[f_i][0] = 0;
            for (int f_i = 0; f_i < 4 && q < eol; f_i++) {
                int o = 0;
                while (q < eol && *q != '|') { if (o + 1 < 64) flds[f_i][o++] = *q; q++; }
                flds[f_i][o] = 0;
                if (q < eol && *q == '|') q++;
            }
            if (slot >= 0 && slot < MFILM_CUSTOM_SLOTS && flds[0][0] && flds[1][0]) {
                str_copy(g_clook_code[slot], flds[0], sizeof(g_clook_code[slot]));
                str_copy(g_clook_name[slot], flds[1], sizeof(g_clook_name[slot]));
                str_copy(g_clook_desc[slot], flds[2], sizeof(g_clook_desc[slot]));
                g_clook_accent[slot] = film_parse_hex32(flds[3]);
                MFilmLook *lk = &g_custom_looks[slot];
                memset(lk, 0, sizeof(*lk));
                lk->ev = (int16_t)film_parse_signed(&q);
                lk->sat = (int16_t)film_parse_signed(&q);
                for (int k = 0; k < 3; k++) lk->cont[k] = (int16_t)film_parse_signed(&q);
                for (int k = 0; k < 3; k++) lk->pivot[k] = (int16_t)film_parse_signed(&q);
                for (int k = 0; k < 3; k++) lk->blk[k] = (uint8_t)film_parse_signed(&q);
                for (int k = 0; k < 3; k++) lk->wht[k] = (uint8_t)film_parse_signed(&q);
                for (int k = 0; k < 9; k++) lk->mat[k] = (int16_t)film_parse_signed(&q);
                lk->is_mono = (uint8_t)(film_parse_signed(&q) ? 1 : 0);
                for (int k = 0; k < 3; k++) lk->mono[k] = (uint8_t)film_parse_signed(&q);
                lk->hal_str = (uint8_t)film_parse_signed(&q);
                lk->hal_thr = (uint8_t)film_parse_signed(&q);
                for (int k = 0; k < 3; k++) lk->hal_rgb[k] = (uint8_t)film_parse_signed(&q);
                lk->grain_amp = (uint8_t)film_parse_signed(&q);
                g_custom_look_used[slot] = 1;
            }
        }
        p = eol;
        while (*p == '\n' || *p == '\r') p++;
    }
}

static void film_custom_looks_save(void) {
    char buf[2048], nb[16];
    buf[0] = 0;
    for (int s = 0; s < MFILM_CUSTOM_SLOTS; s++) {
        if (!g_custom_look_used[s]) continue;
        const MFilmLook *lk = &g_custom_looks[s];
        char s1[3] = { (char)('0' + s), '|', 0 };
        str_cat(buf, s1, sizeof(buf));
        str_cat(buf, g_clook_code[s], sizeof(buf)); str_cat(buf, "|", sizeof(buf));
        str_cat(buf, g_clook_name[s], sizeof(buf)); str_cat(buf, "|", sizeof(buf));
        str_cat(buf, g_clook_desc[s], sizeof(buf)); str_cat(buf, "|", sizeof(buf));
        static const char hx[17] = "0123456789ABCDEF";
        char hc[7];
        uint32_t a = g_clook_accent[s] & 0x00FFFFFFu;
        for (int k = 5; k >= 0; k--) { hc[k] = hx[a & 15u]; a >>= 4; }
        hc[6] = 0;
        str_cat(buf, hc, sizeof(buf)); str_cat(buf, "|", sizeof(buf));
        int vals[32] = {
            lk->ev, lk->sat,
            lk->cont[0], lk->cont[1], lk->cont[2],
            lk->pivot[0], lk->pivot[1], lk->pivot[2],
            lk->blk[0], lk->blk[1], lk->blk[2],
            lk->wht[0], lk->wht[1], lk->wht[2],
            lk->mat[0], lk->mat[1], lk->mat[2], lk->mat[3], lk->mat[4], lk->mat[5], lk->mat[6], lk->mat[7], lk->mat[8],
            lk->is_mono, lk->mono[0], lk->mono[1], lk->mono[2],
            lk->hal_str, lk->hal_thr, lk->hal_rgb[0], lk->hal_rgb[1], lk->hal_rgb[2]
        };
        for (int k = 0; k < 32; k++) {
            int_to_str(vals[k], nb);
            str_cat(buf, nb, sizeof(buf));
            str_cat(buf, ",", sizeof(buf));
        }
        int_to_str(lk->grain_amp, nb);
        str_cat(buf, nb, sizeof(buf));
        str_cat(buf, "\n", sizeof(buf));
    }
    long fd = sc3(SYS_OPEN, (long)FILM_LOOKS_CFG_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        write_all((int)fd, buf, (uint32_t)str_len(buf));
        sc1(SYS_CLOSE, fd);
    }
}

#define FOTOS_SERVER_ONLY
#include "leica_fotos.h"

void fotosd_main(void) {
    /* Exact BusyBox httpd daemonization: fork + parent exits 0 + setsid + chdir("/") + /dev/null stdio */
    long pid = sc0(SYS_FORK);
    if (pid > 0) sc1(SYS_EXIT, 0);
    if (pid < 0) sc1(SYS_EXIT, 1);

    sc0(SYS_SETSID);
    sc1(SYS_CHDIR, (long)"/");
    long dn = sc3(SYS_OPEN, (long)"/dev/null", O_RDWR, 0);
    if (dn >= 0) {
        sc2(SYS_DUP2, dn, 0);
        sc2(SYS_DUP2, dn, 1);
        sc2(SYS_DUP2, dn, 2);
        if (dn > 2) sc1(SYS_CLOSE, dn);
    }
    sc3(SYS_SETPRIORITY, 0, 0, 10); /* Always yield CPU to camera UI & shutter */
    sc1(SYS_UNLINK, (long)FOTOS_THMB_TMP_PATH);
    {
        char pbuf[20];
        int_to_str((int)sc0(SYS_GETPID), pbuf);
        str_cat(pbuf, "\n", sizeof(pbuf));
        long pfd = sc3(SYS_OPEN, (long)FOTOS_PID_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (pfd >= 0) {
            write_all((int)pfd, pbuf, (uint32_t)str_len(pbuf));
            sc1(SYS_CLOSE, pfd);
        }
    }
    film_custom_looks_load();
    fotos_server_loop(80u);
    sc1(SYS_EXIT, 0);
}

__attribute__((naked)) void _start(void) {
    __asm__ volatile(
        "bic sp, sp, #7\n"
        "bl fotosd_main\n"
        "mov r0, #0\n"
        "mov r7, #1\n"
        "svc #0\n"
    );
}
