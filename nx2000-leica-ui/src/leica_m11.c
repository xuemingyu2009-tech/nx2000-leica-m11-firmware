/*
 * Leica M11-P Full Interactive OS & LiveView HUD for Samsung NX2000 (v1.18)
 *
 * Self-contained static ARMv7 Linux ELF executable:
 *  - Connects directly to Xorg (/tmp/.X11-unix/X0) without killing di-camera-app
 *  - Landscape 800x480 rotated -90 deg (270 deg) into NX2000 480x800 portrait X11
 *  - Alpha=0xFF (0xFFRRGGBB) so DRIMe4 32bpp hardware OSD is crisp & opaque
 *  - Three view modes:
 *      VIEW_FULL     : Fullscreen M11-P Status Card / Menus / Pickers (800x480)
 *      VIEW_LIVEVIEW : Authentic Leica M11-P Top + Bottom LiveView Bars (middle uncovered for LiveView & Touch-AF)
 *      VIEW_PILL     : Compact [ M ] red-dot pill in corner while Samsung Playback/Menu is open (auto-raised!)
 *  - Ultra-fast responsiveness:
 *      - Single-call `/usr/bin/prefman dump 1` (~15ms) instead of 13 separate forks
 *      - Dirty-rectangle partial blitting (`x11_blit_rect`) so button taps never flash the whole page
 *      - Immediate page jumps + non-blocking double-forked camera sync (`usleep 350000`)
 */

typedef unsigned char uint8_t;
typedef signed char int8_t;
typedef unsigned short uint16_t;
typedef short int16_t;
typedef unsigned int uint32_t;
typedef int int32_t;

#define NULL ((void *)0)

/* ---- Linux ARM EABI Syscall Numbers ---- */
#define SYS_EXIT 1
#define SYS_FORK 2
#define SYS_READ 3
#define SYS_WRITE 4
#define SYS_OPEN 5
#define SYS_CLOSE 6
#define SYS_UNLINK 10
#define SYS_EXECVE 11
#define SYS_LSEEK 19
#define SYS_GETPID 20
#define SYS_KILL 37
#define SYS_RENAME 38
#define SYS_MKDIR 39
#define SYS_PIPE 42
#define SYS_IOCTL 54
#define SYS_DUP2 63
#define SYS_GETPPID 64
#define SYS_MUNMAP 91
#define SYS_SETPRIORITY 97
#define SYS_WAIT4 114
#define SYS_NANOSLEEP 162
#define SYS_POLL 168
#define SYS_PRCTL 172
#define SYS_MMAP2 192
#define SYS_GETDENTS64 217
#define SYS_CLOCK_GETTIME 263
#define SYS_UTIMES 269
#define SYS_SOCKET 281
#define SYS_BIND 282
#define SYS_CONNECT 283
#define SYS_LISTEN 284
#define SYS_ACCEPT 285
#define SYS_SEND 289
#define SYS_SHMAT 305
#define SYS_SHMDT 306
#define SYS_SHMGET 307
#define SYS_SHMCTL 308

#define O_RDONLY   0
#define O_WRONLY   1
#define O_RDWR     2
#define O_CREAT    0x40
#define O_TRUNC    0x200
#define O_APPEND   0x400
#define O_NONBLOCK 0x800
#define O_CLOEXEC  0x80000
#define AF_UNIX 1
#define SOCK_STREAM 1
#define POLLIN 0x0001

/* Verified from NX2000 /proc/bus/input/devices + M11-KEYS.TXT + xmodmap:
 * d4-keys (event0): S1=125, S2=126, POWER=116, JOG_CW=177, JOG_CCW=178, JOG_PUSH=179
 * d4keys-polled (event1): PLAYBACK=171(0xAB -> X11 179 XF86Tools), REC=212(0xD4 -> X11 220 XF86WebCam), HOME=217(0xD9 -> X11 225 XF86Search) */
enum { INPUT_CAMERA_KEYS = 1, INPUT_TOUCH_MT = 2, NX_PLAYBACK = 171, NX_REC = 212, NX_HOME = 217, X11_EVDEV_OFFSET = 8 };

#ifndef HOST_PREVIEW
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
#else
static inline long sc0(long nr) { (void)nr; return -1; }
static inline long sc1(long nr, long a) { (void)nr; (void)a; return -1; }
static inline long sc2(long nr, long a, long b) { (void)nr; (void)a; (void)b; return -1; }
static inline long sc3(long nr, long a, long b, long c) { (void)nr; (void)a; (void)b; (void)c; return -1; }
static inline long sc4(long nr, long a, long b, long c, long d) { (void)nr; (void)a; (void)b; (void)c; (void)d; return -1; }
static inline long sc6(long nr, long a, long b, long c, long d, long e, long f) { (void)nr; (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; return -1; }
#endif

void *memset(void *dst, int c, uint32_t n) {
    uint8_t *p = (uint8_t *)dst;
    while (n--) *p++ = (uint8_t)c;
    return dst;
}

void *memcpy(void *dst, const void *src, uint32_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    while (n--) *d++ = *s++;
    return dst;
}

static uint32_t udiv32(uint32_t n, uint32_t d, uint32_t *rem_out) {
    uint32_t q = 0, r = 0;
    for (int i = 31; i >= 0; i--) {
        r = (r << 1) | ((n >> i) & 1u);
        if (r >= d) {
            r -= d;
            q |= (1u << i);
        }
    }
    if (rem_out) *rem_out = r;
    return q;
}

uint32_t __aeabi_uidiv(uint32_t n, uint32_t d) { return udiv32(n, d, NULL); }
unsigned long long __aeabi_uidivmod(uint32_t n, uint32_t d) {
    uint32_t rem = 0;
    uint32_t q = udiv32(n, d, &rem);
    return (unsigned long long)q | ((unsigned long long)rem << 32);
}
int32_t __aeabi_idiv(int32_t n, int32_t d) {
    int neg = ((n < 0) ^ (d < 0));
    uint32_t un = (n < 0) ? (uint32_t)(-n) : (uint32_t)n;
    uint32_t ud = (d < 0) ? (uint32_t)(-d) : (uint32_t)d;
    uint32_t q = udiv32(un, ud, NULL);
    return neg ? -(int32_t)q : (int32_t)q;
}
unsigned long long __aeabi_idivmod(int32_t n, int32_t d) {
    int neg_q = ((n < 0) ^ (d < 0));
    int neg_r = (n < 0);
    uint32_t un = (n < 0) ? (uint32_t)(-n) : (uint32_t)n;
    uint32_t ud = (d < 0) ? (uint32_t)(-d) : (uint32_t)d;
    uint32_t rem = 0;
    uint32_t q = udiv32(un, ud, &rem);
    int32_t sq = neg_q ? -(int32_t)q : (int32_t)q;
    int32_t sr = neg_r ? -(int32_t)rem : (int32_t)rem;
    return (unsigned long long)(uint32_t)sq | ((unsigned long long)(uint32_t)sr << 32);
}

/* ---- Minimal helpers ---- */
static void msleep(uint32_t ms) {
    struct { long tv_sec; long tv_nsec; } ts;
    uint32_t rem = 0;
    ts.tv_sec = (long)udiv32(ms, 1000, &rem);
    ts.tv_nsec = (long)(rem * 1000000u);
    sc2(SYS_NANOSLEEP, (long)&ts, 0);
}

static uint32_t monotonic_ms(void) {
    struct { uint32_t sec, nsec; } ts = {0, 0};
    sc2(SYS_CLOCK_GETTIME, 1, (long)&ts); /* CLOCK_MONOTONIC */
    return ts.sec * 1000u + ts.nsec / 1000000u;
}

static int active_xfd = -1;
static int g_child_close_fds[10];
static int g_child_close_cnt = 0;

static void close_inherited_hw_fds(void) {
#ifndef HOST_PREVIEW
    for (int i = 0; i < g_child_close_cnt; i++) {
        if (g_child_close_fds[i] >= 0) sc1(SYS_CLOSE, g_child_close_fds[i]);
    }
#endif
}

static uint32_t suspend_offset(uint32_t now) {
    struct { uint32_t sec, nsec; } ts;
    if (sc2(SYS_CLOCK_GETTIME, 7, (long)&ts) < 0) return 0;
    return ts.sec * 1000u + ts.nsec / 1000000u - now;
}

static int write_all(int fd, const void *buf, uint32_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    uint32_t done = 0;
    while (done < len) {
        long w = sc3(SYS_WRITE, fd, (long)(p + done), (long)(len - done));
        if (w == -4) continue;
        if (w <= 0) {
            if (fd == active_xfd) {
                sc3(SYS_WRITE, 1, (long)"[m11] X socket write failed\n", 28);
                sc1(SYS_EXIT, 75);
            }
            return -1;
        }
        done += (uint32_t)w;
    }
    return 0;
}

static int read_all(int fd, void *buf, uint32_t len) {
    uint8_t *p = (uint8_t *)buf;
    uint32_t done = 0;
    while (done < len) {
        long r = sc3(SYS_READ, fd, (long)(p + done), (long)(len - done));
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

static int str_equal(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static void str_copy(char *dst, const char *src, int maxlen) {
    int i = 0;
    while (i + 1 < maxlen && src[i]) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = 0;
}


static void int_to_str(int v, char *out) {
    if (v == 0) { out[0] = '0'; out[1] = 0; return; }
    char tmp[16];
    int n = 0;
    int neg = v < 0;
    uint32_t u = neg ? (uint32_t)(-v) : (uint32_t)v;
    while (u > 0) {
        uint32_t rem = 0;
        u = udiv32(u, 10, &rem);
        tmp[n++] = (char)('0' + rem);
    }
    int k = 0;
    if (neg) out[k++] = '-';
    while (n > 0) out[k++] = tmp[--n];
    out[k] = 0;
}

static char g_diag_buf[2048];
static int g_diag_len = 0;

static void diag_append(const char *s, int n) {
    for (int i = 0; i < n && g_diag_len + 1 < (int)sizeof(g_diag_buf); i++) {
        g_diag_buf[g_diag_len++] = s[i];
    }
    g_diag_buf[g_diag_len] = 0;
}

static void diag_flush_ram(void) {
#ifdef HOST_PREVIEW
    return;
#else
    long fd = sc3(SYS_OPEN, (long)"/tmp/M11-DIAG.TXT", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        sc3(SYS_WRITE, fd, (long)g_diag_buf, g_diag_len);
        sc1(SYS_CLOSE, fd);
    }
#endif
}

static void log_msg(const char *s) {
    int n = str_len(s);
    sc3(SYS_WRITE, 1, (long)s, n);
    diag_append(s, n);
}

static void log_hex(const char *tag, uint32_t v) {
    char buf[64];
    int k = 0;
    while (tag[k] && k < 48) { buf[k] = tag[k]; k++; }
    buf[k++] = '0'; buf[k++] = 'x';
    for (int i = 28; i >= 0; i -= 4) {
        uint32_t nib = (v >> i) & 0xFu;
        buf[k++] = (char)(nib < 10 ? ('0' + nib) : ('a' + nib - 10));
    }
    buf[k++] = '\n';
    sc3(SYS_WRITE, 1, (long)buf, k);
    diag_append(buf, k);
}

static int run_cmd_status(const char *path, char *const argv[], char *capture_buf, int cap_max, int expected_exit) {
    int pipefd[2] = {-1, -1};
    if (capture_buf && sc1(SYS_PIPE, (long)pipefd) < 0) return -1;
    long pid = sc0(SYS_FORK);
    if (pid == 0) {
        if (capture_buf) {
            sc1(SYS_CLOSE, pipefd[0]);
            sc2(SYS_DUP2, pipefd[1], 1);
            sc1(SYS_CLOSE, pipefd[1]);
        } else {
            long devnull = sc3(SYS_OPEN, (long)"/dev/null", O_RDWR, 0);
            if (devnull >= 0) {
                sc2(SYS_DUP2, devnull, 0);
                sc2(SYS_DUP2, devnull, 1);
                sc2(SYS_DUP2, devnull, 2);
                if (devnull > 2) sc1(SYS_CLOSE, devnull);
            }
        }
        char *envp[] = {
            "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin",
            "DISPLAY=:0",
            "LD_LIBRARY_PATH=/usr/lib:./lib",
            NULL
        };
        sc3(SYS_EXECVE, (long)path, (long)argv, (long)envp);
        sc1(SYS_EXIT, 127);
    }
    if (pid < 0) {
        if (capture_buf) {
            sc1(SYS_CLOSE, pipefd[0]);
            sc1(SYS_CLOSE, pipefd[1]);
        }
        return -1;
    }
    int total = 0, status = 0;
    uint32_t deadline = monotonic_ms() + 1500;
    if (capture_buf) {
        sc1(SYS_CLOSE, pipefd[1]);
        char discard[512];
        while (1) {
            int left = (int32_t)(deadline - monotonic_ms());
            struct { int fd; short events, revents; } pollfd = {pipefd[0], POLLIN, 0};
            if (left <= 0 || sc3(SYS_POLL, (long)&pollfd, 1, left) <= 0) break;
            int room = cap_max - 1 - total;
            long n = sc3(SYS_READ, pipefd[0], (long)(room ? capture_buf + total : discard),
                         room ? room : (int)sizeof(discard));
            if (n <= 0) break;
            if (room) total += (int)n;
        }
        capture_buf[total] = 0;
        sc1(SYS_CLOSE, pipefd[0]);
    }
    for (;;) {
        long result = sc4(SYS_WAIT4, pid, (long)&status, 1, 0);
        if (result == pid) return status == (expected_exit << 8) ? total : -1;
        if (result < 0 && result != -4) return -1;
        if ((int32_t)(deadline - monotonic_ms()) <= 0) {
            sc2(37, pid, 9);
            while (sc4(SYS_WAIT4, pid, 0, 0, 0) == -4) {}
            return -1;
        }
        msleep(5);
    }
}

static int run_cmd(const char *path, char *const argv[], char *buf, int size) {
    return run_cmd_status(path, argv, buf, size, 0);
}

/* ---- NX2000 Camera Parameter Tables ---- */
typedef struct {
    int32_t ss_val;       /* 0x10 APPPREF_SHUTTER_SPEED_INDEX (M/S) */
    int32_t ss_other_val; /* 0x14 APPPREF_SHUTTER_SPEED_INDEX_OTHER_MODE (P/A live AE) */
    int32_t fno_val;      /* 0x08 APPPREF_FNO_INDEX (A/M) */
    int32_t fno_other_val;/* 0x0c APPPREF_FNO_INDEX_OTHER_MODE (P/S live AE) */
    int32_t iso_val;      /* 0x64 APPPREF_ISO_PAS (1-stop) */
    int32_t iso_1_3_val;  /* 0x6c APPPREF_ISO_PAS_1_3 (1/3-stop) */
    int32_t iso_step_val; /* 0x220 APPPREF_ISO_STEP (0=1EV, 1=1/3EV) */
    int32_t iso_auto_max; /* 0x228 APPPREF_AUTO_ISO_RANGE (0=200..4=3200) */
    int32_t iso_auto_max3;/* 0x22c APPPREF_AUTO_ISO_RANGE_1_3 (0=125..14=3200) */
    int32_t ev_val;       /* 0x18 APPPREF_EVC */
    int32_t mode_val;     /* 0x480 APPPREF_MODE_SELECT_EXPERT (NX2000 v1.18) (0=P,1=A,2=S,3=M) */
    int32_t quality_val;  /* 0x5c APPPREF_QUALITY */
    int32_t wb_val;       /* 0x74 APPPREF_WB_TYPE */
    int32_t meter_val;    /* 0x214 APPPREF_METERING */
    int32_t drive_val;    /* 0x1cc APPPREF_DRIVE_P */
    int32_t peaking_val;  /* 0x1b8 APPPREF_FOCUS_PEAKING (0=Off,1=White,2=Red,3=Green) */
    int32_t peaking_lvl;  /* 0x7c0 APPPREF_FOCUS_PEAKING_LEVEL on NX2000 v1.18 (0=Low,1=Norm,2=High) */
    int32_t af_mode_val;  /* 0x184 APPPREF_AF_MODE_P (0=AF-S,1=AF-C,2=MF) */
    int32_t high_iso_nr;  /* 0x230 APPPREF_HIGH_ISO_NR (0=Off,1=Low,2=Normal,3=High) */
    int32_t long_nr;      /* 0x234 APPPREF_LONG_TERM_NR (0=Off,1=On) */
    int32_t grid_val;     /* 0x274 APPPREF_GRID_LINE */
    int32_t nolens_val;   /* 0x30c APPPREF_B_ENABLE_NO_LENS_RELEASE */
    int32_t cspace_val;   /* 0x21c APPPREF_COLOR_SPACE */
    int32_t effect_val;   /* 0xb0 APPPREF_EFFECT_MODE */
    int32_t aflamp_val;   /* 0x278 APPPREF_AF_LAMP */
    int32_t qview_val;    /* 0x294 APPPREF_Q_VIEW */
    int32_t powersave_val;/* 0x2ac APPPREF_POWER_SAVE */
    int32_t dis_pwrsave;  /* 0x304 APPPREF_B_DISABLE_POWER_SAVE */
    int32_t sound_val;    /* 0x2d0 APPPREF_SOUND_VOLUME */
    int32_t bat_level;
    int32_t wifi_on;
    int32_t live_m_ev;    /* Hardware DRIMe4 live M-mode AE meter (0..18, 9=0.0 EV, -1=unknown) */
    uint32_t remain_shots;
    char storage_str[28];
} CamState;

static const int32_t SHUTTER_VALS[55] = {
    -96, -80, -75, -69, -64, -59, -53, -48, -43, -37,
    -32, -27, -21, -16, -11, -5, 0, 5, 11, 16,
    21, 27, 32, 37, 43, 48, 53, 59, 64, 69,
    75, 80, 85, 91, 96, 101, 107, 112, 117, 123,
    128, 133, 139, 144, 149, 155, 160, 165, 171, 176,
    181, 187, 192, 197, 202
};

static const char *const SHUTTER_NAMES[55] = {
    "BULB", "30 s", "25 s", "20 s", "15 s", "13 s", "10 s", "8 s", "6 s", "5 s",
    "4 s", "3 s", "2.5 s", "2 s", "1.6 s", "1.3 s", "1 s", "0.8 s", "0.6 s", "0.5 s",
    "0.4 s", "0.3 s", "1/4", "1/5", "1/6", "1/8", "1/10", "1/13", "1/15", "1/20",
    "1/25", "1/30", "1/40", "1/50", "1/60", "1/80", "1/100", "1/125", "1/160", "1/200",
    "1/250", "1/320", "1/400", "1/500", "1/640", "1/800", "1/1000", "1/1250", "1/1600", "1/2000",
    "1/2500", "1/3200", "1/4000", "1/5000", "1/6000"
};

static const char *const EV_NAMES[19] = {
    "-3.0", "-2.7", "-2.3", "-2.0", "-1.7", "-1.3", "-1.0", "-0.7", "-0.3",
    "0", "+0.3", "+0.7", "+1.0", "+1.3", "+1.7", "+2.0", "+2.3", "+2.7", "+3.0"
};

static const char *const ISO_NAMES[10] = {
    "AUTO", "100", "200", "400", "800", "1600", "3200", "6400", "12800", "25600"
};

static const char *const ISO_NAMES_1_3[26] = {
    "AUTO", "100", "125", "160", "200", "250", "320", "400", "500", "640",
    "800", "1000", "1250", "1600", "2000", "2500", "3200", "4000", "5000",
    "6400", "8000", "10000", "12800", "16000", "20000", "25600"
};

static const char *const QUALITY_NAMES[7] = {
    "S.Fine", "Fine", "Normal", "RAW", "RAW+SF", "RAW+F", "RAW+N"
};

static const char *const WB_NAMES[8] = {
    "Auto", "Daylight", "Cloudy", "Fluo W", "Fluo N", "Fluo D", "Tungsten", "Custom"
};
static const char *const WB_SHORT[8] = {
    "AWB", "DAY", "CLD", "FL-W", "FL-N", "FL-D", "TUNG", "CWB"
};

static const char *const METER_NAMES[3] = { "Multi", "Center", "Spot" };
static const char *const DRIVE_NAMES[5] = { "Single", "Cont.", "Burst", "Timer 2s", "Timer10s" };
static const char *const PEAK_NAMES[4]  = { "Off", "White", "Red", "Green" };
static const char *const GRID_NAMES[4]  = { "Off", "3x3", "Cross", "Diag" };
static const char *const STYLE_NAMES[9] = {
    "Standard", "Vivid", "Portrait", "Landscape", "Forest", "Retro", "Cool", "Calm", "Classic"
};
static const char *const QVIEW_NAMES[4]   = { "Off", "1 sec", "3 sec", "Hold" };
static const char *const PWRSAVE_NAMES[6] = { "Off", "1 min", "3 min", "5 min", "10 min", "30 min" };
static const char *const SOUND_NAMES[4]   = { "Off", "Low", "Medium", "High" };

static int hex_nib(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}



static void parse_prefman_dump(const char *txt, CamState *st) {
    uint8_t mem[0x800];
    uint8_t valid[0x800];
    memset(valid, 0, sizeof(valid));

    int i = 0;
    while (txt[i]) {
        if (txt[i] == '[') {
            int ok = 1;
            uint32_t addr = 0;
            for (int k = 1; k <= 8; k++) {
                int h = hex_nib(txt[i + k]);
                if (h < 0) { ok = 0; break; }
                addr = (addr << 4) | (uint32_t)h;
            }
            if (ok && txt[i + 9] == ']') {
                i += 10;
                uint32_t cur = addr;
                while (txt[i] && txt[i] != '\n' && txt[i] != '\r') {
                    while (txt[i] == ' ' || txt[i] == '\t') i++;
                    int h1 = hex_nib(txt[i]);
                    int h2 = h1 >= 0 ? hex_nib(txt[i + 1]) : -1;
                    if (h1 >= 0 && h2 >= 0) {
                        if (cur < sizeof(mem)) {
                            mem[cur] = (uint8_t)((h1 << 4) | h2);
                            valid[cur] = 1;
                        }
                        cur++;
                        i += 2;
                    } else {
                        break;
                    }
                }
                continue;
            }
        }
        i++;
    }

    #define READ_I32(off, dst) do { \
        if ((off) + 3 < sizeof(mem) && valid[(off)] && valid[(off)+1] && valid[(off)+2] && valid[(off)+3]) { \
            uint32_t u = (uint32_t)mem[(off)] | ((uint32_t)mem[(off)+1] << 8) | \
                         ((uint32_t)mem[(off)+2] << 16) | ((uint32_t)mem[(off)+3] << 24); \
            (dst) = (int32_t)u; \
        } \
    } while (0)

    READ_I32(0x08,  st->fno_val);
    READ_I32(0x0c,  st->fno_other_val);
    READ_I32(0x10,  st->ss_val);
    READ_I32(0x14,  st->ss_other_val);
    READ_I32(0x64,  st->iso_val);
    READ_I32(0x6c,  st->iso_1_3_val);
    READ_I32(0x220, st->iso_step_val);
    READ_I32(0x228, st->iso_auto_max);
    READ_I32(0x22c, st->iso_auto_max3);
    READ_I32(0x18,  st->ev_val);
    READ_I32(0x480, st->mode_val);
    READ_I32(0x5c,  st->quality_val);
    READ_I32(0x74,  st->wb_val);
    READ_I32(0x214, st->meter_val);
    READ_I32(0x1cc, st->drive_val);
    READ_I32(0x184, st->af_mode_val);
    READ_I32(0x1b8, st->peaking_val);
    READ_I32(0x7c0, st->peaking_lvl); /* NX2000 v1.18: -4 shift at >=0x480 puts FOCUS_PEAKING_LEVEL at 0x7c0 */
    READ_I32(0x230, st->high_iso_nr);
    READ_I32(0x234, st->long_nr);
    READ_I32(0x274, st->grid_val);
    READ_I32(0x30c, st->nolens_val);
    READ_I32(0x21c, st->cspace_val);
    READ_I32(0xb0,  st->effect_val);
    READ_I32(0x278, st->aflamp_val);
    READ_I32(0x294, st->qview_val);
    READ_I32(0x2ac, st->powersave_val);
    READ_I32(0x304, st->dis_pwrsave);
    READ_I32(0x2d0, st->sound_val);
    #undef READ_I32
}

static char dump_buf[8192];

static int parse_battery_level(const char *text) {
    const char *prefix = "memory/Battery/Capacity, value = ";
    for (; *text; text++) {
        int i = 0;
        while (prefix[i] && text[i] == prefix[i]) i++;
        if (prefix[i]) continue;
        const char *p = text + i;
        if (p[0] < '0' || p[0] > '4' || p[1] != ' ') return -1;
        return p[0] - '0';
    }
    return -1;
}

/* Returns: 1=READY, 0=STARTING, -1=FAILED */
static int check_wifi_active(void) {
#ifdef HOST_PREVIEW
    return 1;
#else
    long fd = sc3(SYS_OPEN, (long)"/tmp/m11-wifi.state", O_RDONLY, 0);
    if (fd >= 0) {
        char buf[16];
        long n = sc3(SYS_READ, fd, (long)buf, (long)(sizeof(buf) - 1));
        sc1(SYS_CLOSE, fd);
        if (n > 0) {
            buf[n] = 0;
            if (buf[0] == 'R') return 1;
            if (buf[0] == 'F') return -1;
            return 0;
        }
    }
    fd = sc3(SYS_OPEN, (long)"/var/run/hostapd.pid", O_RDONLY, 0);
    if (fd >= 0) {
        sc1(SYS_CLOSE, fd);
        return 1;
    }
    return 0;
#endif
}

static void str_cat(char *dst, const char *src, int maxlen) {
    int n = str_len(dst);
    int i = 0;
    while (n + 1 < maxlen && src[i]) {
        dst[n++] = src[i++];
    }
    dst[n] = 0;
}

static void parse_storage_df(const char *txt, int32_t quality_val, char *out, int maxlen, uint32_t *shots_out) {
    /* Find the last '%' in BusyBox df -k output and extract the 3 numbers before it: total, used, avail (KB) */
    int pct = -1;
    for (int i = 0; txt[i]; i++) {
        if (txt[i] == '%') pct = i;
    }
    if (pct < 0) return;

    uint32_t nums[4] = {0, 0, 0, 0};
    int ncount = 0;
    int pos = pct - 1;
    while (pos >= 0 && ncount < 4) {
        while (pos >= 0 && (txt[pos] < '0' || txt[pos] > '9')) pos--;
        if (pos < 0) break;
        int end = pos;
        while (pos >= 0 && txt[pos] >= '0' && txt[pos] <= '9') pos--;
        uint32_t val = 0;
        for (int k = pos + 1; k <= end; k++) {
            uint32_t d = (uint32_t)(txt[k] - '0');
            if (val > 400000000u) val = 400000000u;
            else val = val * 10u + d;
        }
        nums[ncount++] = val;
    }
    /* nums[0]=use%, nums[1]=avail_kb, nums[2]=used_kb, nums[3]=total_kb */
    if (ncount < 4 || nums[3] == 0) return;

    uint32_t avail_kb = nums[1];
    uint32_t total_kb = nums[3];
    uint32_t total_gb = udiv32(total_kb + 524288u, 1048576u, NULL);
    if (total_gb < 1u) total_gb = 1u;

    uint32_t shot_kb = (quality_val >= 3) ? 28672u : 6144u;
    uint32_t shots = udiv32(avail_kb, shot_kb, NULL);
    if (shots_out) *shots_out = shots;

    char num_s[16];
    out[0] = 0;
    if (shots >= 1000u) {
        uint32_t k = udiv32(shots, 1000u, NULL);
        int_to_str((int)k, num_s);
        str_cat(out, num_s, maxlen);
        str_cat(out, "k free / ", maxlen);
    } else {
        int_to_str((int)shots, num_s);
        str_cat(out, num_s, maxlen);
        str_cat(out, " free / ", maxlen);
    }
    int_to_str((int)total_gb, num_s);
    str_cat(out, num_s, maxlen);
    str_cat(out, " GB", maxlen);
}

static void read_cam_state(CamState *st, int do_bat, int do_df) {
    char *argv[] = {"/usr/bin/prefman", "dump", "1", NULL};
    int n = run_cmd("/usr/bin/prefman", argv, dump_buf, sizeof(dump_buf));
    if (n > 0) parse_prefman_dump(dump_buf, st);

    if (do_bat) {
        char reply[256];
        char *battery[] = {"/usr/bin/vconftool", "get", "memory/Battery/Capacity", NULL};
        int bn = run_cmd(battery[0], battery, reply, sizeof(reply));
        if (bn > 0) {
            int lvl = parse_battery_level(reply);
            if (lvl >= 0) st->bat_level = lvl;
        }
    }
    if (do_df) {
        char df_out[512];
        char *df_cmd[] = {"/bin/df", "-k", "/mnt/mmc", NULL};
        int dn = run_cmd(df_cmd[0], df_cmd, df_out, sizeof(df_out));
        if (dn > 0) parse_storage_df(df_out, st->quality_val, st->storage_str, sizeof(st->storage_str), &st->remain_shots);
    }
    st->wifi_on = check_wifi_active();
}

static void send_st_key(const char *a, const char *b, const char *c) {
    char *argv[6];
    argv[0] = "/usr/bin/st";
    argv[1] = "key";
    argv[2] = (char *)a;
    argv[3] = (char *)b;
    argv[4] = (char *)c;
    argv[5] = NULL;
    run_cmd("/usr/bin/st", argv, NULL, 0);
}

static void write_prefman_only(uint32_t offset, int32_t val) {
    char off_s[16], val_s[16];
    off_s[0] = '0'; off_s[1] = 'x';
    int k = 2;
    for (int sh = 12; sh >= 0; sh -= 4) {
        uint32_t nib = (offset >> sh) & 0xFu;
        off_s[k++] = (char)(nib < 10 ? ('0' + nib) : ('a' + nib - 10));
    }
    off_s[k] = 0;
    int_to_str(val, val_s);
    char *argv[] = {"/usr/bin/prefman", "set", "1", off_s, "l", val_s, NULL};
    run_cmd("/usr/bin/prefman", argv, NULL, 0);
}

/* Keep only the latest value for each edited menu preference. */
typedef struct {
    struct { uint32_t offset; int value; } items[16];
    int count;
    long worker;
    uint32_t due;
} MenuWrites;

static void reload_di_camera_mode(int32_t mode_val) {
    /* On NX2000, di-camera-app only reloads prefman changes (shutter 0x10, ISO 0x64/0x6c,
     * peaking, drive, metering, etc.) into DRIMe4 hardware upon a mode transition. */
    const char *m_cur = "m";
    const char *m_tmp = "s";
    if (mode_val == 0 || mode_val == 6 || mode_val == 1 || mode_val == 7) { m_cur = "p"; m_tmp = "s"; }
    else if (mode_val == 2 || mode_val == 8) { m_cur = "s"; m_tmp = "m"; }
    char *t1[] = {"/usr/bin/st", "key", "mode", (char *)m_tmp, NULL};
    char *t2[] = {"/usr/bin/st", "key", "mode", (char *)m_cur, NULL};
    run_cmd(t1[0], t1, NULL, 0);
    msleep(220);
    run_cmd(t2[0], t2, NULL, 0);
}

static void flush_menu_writes(MenuWrites *writes, int wait, int32_t cur_mode_val) {
    if (writes->worker > 0) {
        long result;
        do {
            result = sc4(SYS_WAIT4, writes->worker, 0, wait ? 0 : 1, 0);
        } while (result == -4);
        if (result == 0) return;
        writes->worker = 0;
    }
    if (!writes->count) return;
    int need_reload = 0;
    for (int i = 0; i < writes->count; i++) {
        uint32_t o = writes->items[i].offset;
        if (o == 0x1b4 || o == 0x1b8 || o == 0x7c0 || o == 0x184 || o == 0x274 || o == 0x30c ||
            o == 0x1cc || o == 0x214 || o == 0x74 || o == 0x5c ||
            o == 0xb0 || o == 0xb8 || (o >= 0xec && o <= 0x178) ||
            o == 0x228 || o == 0x22c || o == 0x230 || o == 0x234 || o == 0x294 ||
            o == 0x2a8 || o == 0x2ac || o == 0x300 || o == 0x304) {
            need_reload = 1;
        }
    }
    long pid = wait ? -1 : sc0(SYS_FORK);
    if (pid <= 0) {
        for (int i = 0; i < writes->count; i++)
            write_prefman_only(writes->items[i].offset, writes->items[i].value);
        if (need_reload && cur_mode_val >= 0) reload_di_camera_mode(cur_mode_val);
        if (pid == 0) sc1(SYS_EXIT, 0);
    } else {
        writes->worker = pid;
    }
    writes->count = 0;
}

static void queue_menu_write(MenuWrites *writes, uint32_t offset, int value, uint32_t now) {
    int i = 0;
    while (i < writes->count && writes->items[i].offset != offset) i++;
    if (i == 16) {
        flush_menu_writes(writes, 1, 3);
        i = 0;
    }
    if (i == writes->count) writes->count++;
    writes->items[i].offset = offset;
    writes->items[i].value = value;
    writes->due = now + 100;
}

static int lookup_shutter_idx(int32_t val) {
    if (val <= -90) return 0; /* BULB (e.g. -96 from MultiNX/ESP32 8421 dial) */
    int best = 40;
    int32_t best_d = 999999;
    for (int i = 1; i < 55; i++) {
        int32_t d = val - SHUTTER_VALS[i];
        if (d < 0) d = -d;
        if (d < best_d) { best_d = d; best = i; }
    }
    return best;
}

static int32_t effective_ss(const CamState *st) {
    /* M(3) & S(2) use 0x10; P(0) & A(1) live AE writes 0x14 (APPPREF_SHUTTER_SPEED_INDEX_OTHER_MODE) */
    if (st->mode_val == 2 || st->mode_val == 8 || st->mode_val == 3 || st->mode_val == 9) return st->ss_val;
    return st->ss_other_val;
}

static const char *const AUTO_ISO_MAX_1[5] = {
    "200", "400", "800", "1600", "3200"
};

static const char *const AUTO_ISO_MAX_1_3[15] = {
    "125", "160", "200", "250", "320", "400", "500", "640",
    "800", "1000", "1250", "1600", "2000", "2500", "3200"
};

static int is_auto_iso(const CamState *st) {
    if (st->iso_step_val == 1) return st->iso_1_3_val == 0;
    return st->iso_val == 0;
}

static const char *auto_iso_max_str(const CamState *st) {
    if (st->iso_step_val == 1) {
        if (st->iso_auto_max3 >= 0 && st->iso_auto_max3 < 15) return AUTO_ISO_MAX_1_3[st->iso_auto_max3];
    }
    if (st->iso_auto_max >= 0 && st->iso_auto_max < 5) return AUTO_ISO_MAX_1[st->iso_auto_max];
    return "3200";
}

static const char *effective_iso_str(const CamState *st) {
    if (st->iso_step_val == 1) {
        int i3 = st->iso_1_3_val;
        if (i3 >= 0 && i3 < 26) return ISO_NAMES_1_3[i3];
    }
    int ii = st->iso_val;
    return (ii >= 0 && ii < 10) ? ISO_NAMES[ii] : "AUTO";
}

static const char *status_iso_value(const CamState *st) {
    /* When Auto ISO is active, show "AUTO" (with MAX ceiling in label) so it never looks stuck at 3200. */
    if (is_auto_iso(st)) return "AUTO";
    return effective_iso_str(st);
}

/* Live exposure meter index (0..18, 9=0.0 EV):
 * In P/S modes returns user EV compensation (0x18);
 * In M mode returns real hardware DRIMe4 live AE meter read from Samsung's EV_BAR swallows! */
static int effective_meter_ev_idx(const CamState *st) {
    if (st->mode_val == 3 || st->mode_val == 9) {
        if (st->ss_val <= -90) return 9; /* BULB */
        if (st->live_m_ev >= 0 && st->live_m_ev <= 18) return st->live_m_ev;
        return 9;
    }
    int ev = (int)st->ev_val;
    if (ev < 0) ev = 0;
    if (ev > 18) ev = 18;
    return ev;
}

/* ---- 800x480 Landscape Software Canvas & Full ASCII 5x7 Font ---- */
#define LW 800
#define LH 480
#define PW 480
/* Keep 1px unobscured so Appcore keeps di-camera-app awake and shutter fires directly from Home screen. */
#define PANEL_WIDTH (PW - 1)
#define PH 800

#define LV_TOP_H   38
#define LV_BOT_H   44

static uint32_t canvas[LH][LW];
typedef struct {
    uint32_t hdr[6];
    uint32_t pix[128 * PW];
} StripPacket;
static StripPacket g_strip_pkt;
#define strip_buf (g_strip_pkt.pix)

#define C_BLACK      0xFF000000u
#define C_BAR_BG     0xFF000000u
#define C_LV_SCRIM   0x88000000u
#define C_SLATE      0xFF4C5E6Cu
#define C_SLATE_BOX  0xFF4C5E6Cu
#define C_SLATE_EDGE 0xFFA2B3C0u
#define C_TILE_BG    0xFF050608u
#define C_TILE_EDGE  0xFF7D868Fu
#define C_TILE_DIM   0xFF444A51u
#define C_TILE_ACT   0xFF20252Bu
#define C_WHITE      0xFFF4F6F8u
#define C_GRAY       0xFFD0D6DCu
#define C_DIM        0xFF767D85u
#define C_RED        0xFFE2001Au
#define C_AMBER      0xFFFFB41Eu
#define C_GREEN      0xFF45D882u
#define C_HAIRLINE   0xFF282B30u

static inline uint32_t div255(uint32_t v) {
    uint32_t t = v + 128u;
    return (t + (t >> 8)) >> 8;
}

static uint32_t isqrt32(uint32_t n) {
    uint32_t res = 0;
    uint32_t bit = 1u << 30;
    while (bit > n) bit >>= 2;
    while (bit != 0) {
        if (n >= res + bit) {
            n -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    return res;
}

static inline void blend_px(int x, int y, uint32_t col, uint8_t ga) {
    if ((uint32_t)x >= LW || (uint32_t)y >= LH || ga == 0) return;
    uint32_t fa = (col >> 24) & 0xFFu;
    uint32_t a_eff = (fa == 255u) ? (uint32_t)ga : div255(fa * (uint32_t)ga);
    if (a_eff == 0) return;
    if (a_eff >= 255u) {
        canvas[y][x] = col;
        return;
    }
    uint32_t fr = (col >> 16) & 0xFFu;
    uint32_t fg = (col >> 8) & 0xFFu;
    uint32_t fb = col & 0xFFu;
    uint32_t bg = canvas[y][x];
    uint32_t ba = (bg >> 24) & 0xFFu;
    uint32_t br = (bg >> 16) & 0xFFu;
    uint32_t bg_g = (bg >> 8) & 0xFFu;
    uint32_t bb = bg & 0xFFu;
    uint32_t inv = 255u - a_eff;
    uint32_t oa = a_eff + div255(ba * inv);
    uint32_t or_ = div255(fr * a_eff + br * inv);
    uint32_t og = div255(fg * a_eff + bg_g * inv);
    uint32_t ob = div255(fb * a_eff + bb * inv);
    if (oa > 255u) oa = 255u;
    if (or_ > oa) or_ = oa;
    if (og > oa) og = oa;
    if (ob > oa) ob = oa;
    canvas[y][x] = (oa << 24) | (or_ << 16) | (og << 8) | ob;
}

static inline uint32_t lerp_col(uint32_t c0, uint32_t c1, uint32_t a) {
    if (a == 0) return c0;
    if (a >= 255u) return c1;
    uint32_t inv = 255u - a;
    uint32_t r = div255(((c0 >> 16) & 0xFFu) * inv + ((c1 >> 16) & 0xFFu) * a);
    uint32_t g = div255(((c0 >> 8) & 0xFFu) * inv + ((c1 >> 8) & 0xFFu) * a);
    uint32_t b = div255((c0 & 0xFFu) * inv + (c1 & 0xFFu) * a);
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

static inline void put_px(int x, int y, uint32_t col) {
    if ((uint32_t)x < LW && (uint32_t)y < LH) canvas[y][x] = col;
}

static void fill_rect(int x, int y, int w, int h, uint32_t col) {
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > LW ? LW : x + w;
    int y1 = y + h > LH ? LH : y + h;
    int cnt = x1 - x0;
    if (cnt <= 0 || y0 >= y1) return;
    for (int yy = y0; yy < y1; yy++) {
        uint32_t *row = &canvas[yy][x0];
        for (int i = 0; i < cnt; i++) row[i] = col;
    }
}

static void fill_round_rect(int x, int y, int w, int h, int r, uint32_t fill, uint32_t border, int bw) {
    if (w <= 0 || h <= 0) return;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    if (r < 0) r = 0;
    int inset = r > bw ? r : bw;
    if (h > 2 * inset && w >= 2 * bw) {
        int middle = h - 2 * inset;
        if (bw > 0) fill_rect(x, y + inset, bw, middle, border);
        fill_rect(x + bw, y + inset, w - 2 * bw, middle, fill);
        if (bw > 0) fill_rect(x + w - bw, y + inset, bw, middle, border);
    }
    int r16 = r * 16;
    int ri16 = (r > bw ? (r - bw) : 0) * 16;
    int mid_x0 = r;
    int mid_x1 = w - r;
    for (int dy = 0; dy < h; dy++) {
        if (dy == inset && h > 2 * inset && w >= 2 * bw) dy = h - inset;
        if (dy == h) break;
        int py = y + dy;
        if ((uint32_t)py >= (uint32_t)LH) continue;
        int cy16 = 0;
        if (dy < r) cy16 = r16 - (dy * 16 + 8);
        else if (dy >= h - r) cy16 = (dy - (h - r)) * 16 + 8;
        int is_hborder = (bw > 0 && (dy < bw || dy >= h - bw));
        /* Fast flat span for middle [r .. w-r) without per-pixel corner checks */
        if (mid_x1 > mid_x0) {
            uint32_t span_col = is_hborder ? border : fill;
            int sx0 = x + mid_x0, sx1 = x + mid_x1;
            if (sx0 < 0) sx0 = 0;
            if (sx1 > LW) sx1 = LW;
            uint32_t *row = canvas[py];
            for (int sx = sx0; sx < sx1; sx++) row[sx] = span_col;
        }
        /* Anti-aliased left & right corner caps only: [0..r) and [w-r..w) */
        for (int side = 0; side < 2; side++) {
            int dx_start = side == 0 ? 0 : mid_x1;
            int dx_end   = side == 0 ? mid_x0 : w;
            for (int dx = dx_start; dx < dx_end; dx++) {
                int cx16 = (dx < r) ? (r16 - (dx * 16 + 8)) : ((dx - (w - r)) * 16 + 8);
                if (cx16 > 0 && cy16 > 0) {
                    int d16 = (int)isqrt32((uint32_t)(cx16 * cx16 + cy16 * cy16));
                    if (d16 >= r16 + 8) continue;
                    int outer_a = (d16 <= r16 - 8) ? 255 : ((r16 + 8 - d16) * 255) / 16;
                    uint32_t px_col = fill;
                    if (bw > 0) {
                        if (d16 >= ri16 + 8) px_col = border;
                        else if (d16 > ri16 - 8) {
                            uint32_t ba = (uint32_t)(((d16 - (ri16 - 8)) * 255) / 16);
                            px_col = lerp_col(fill, border, ba);
                        }
                    }
                    if (outer_a >= 255) put_px(x + dx, py, px_col);
                    else if (outer_a > 0) blend_px(x + dx, py, px_col, (uint8_t)outer_a);
                } else {
                    int is_b = is_hborder || (bw > 0 && (dx < bw || dx >= w - bw));
                    put_px(x + dx, py, is_b ? border : fill);
                }
            }
        }
    }
}

static void fill_circle(int cx, int cy, int r, uint32_t col) {
    if (r <= 0) return;
    int r16 = r * 16;
    int r_in2 = (r > 1) ? (r - 1) * (r - 1) : 0;
    int r_out2 = (r + 1) * (r + 1);
    int y0 = cy - r - 1; if (y0 < 0) y0 = 0;
    int y1 = cy + r + 1; if (y1 >= LH) y1 = LH - 1;
    int x0 = cx - r - 1; if (x0 < 0) x0 = 0;
    int x1 = cx + r + 1; if (x1 >= LW) x1 = LW - 1;
    for (int py = y0; py <= y1; py++) {
        int dy = py - cy;
        int dy2 = dy * dy;
        uint32_t *row = &canvas[py][0];
        for (int px = x0; px <= x1; px++) {
            int dx = px - cx;
            int d2 = dx * dx + dy2;
            if (d2 <= r_in2) {
                row[px] = col;
            } else if (d2 <= r_out2) {
                int d16 = (int)isqrt32((uint32_t)(d2 << 8));
                if (d16 < r16 + 8) {
                    if (d16 <= r16 - 8) row[px] = col;
                    else blend_px(px, py, col, (uint8_t)(((r16 + 8 - d16) * 255) >> 4));
                }
            }
        }
    }
}

static void stroke_circle(int cx, int cy, int r, int bw, uint32_t col) {
    int ro16 = r * 16 + bw * 8;
    int ri16 = r * 16 - bw * 8;
    if (ri16 < 0) ri16 = 0;
    int pad = r + bw + 2;
    for (int dy = -pad; dy <= pad; dy++) {
        for (int dx = -pad; dx <= pad; dx++) {
            int d16 = (int)isqrt32((uint32_t)((dx * 16) * (dx * 16) + (dy * 16) * (dy * 16)));
            if (d16 >= ro16 + 8 || d16 <= ri16 - 8) continue;
            int a_out = (d16 <= ro16 - 8) ? 255 : ((ro16 + 8 - d16) * 255) / 16;
            int a_in = (d16 >= ri16 + 8) ? 255 : ((d16 - (ri16 - 8)) * 255) / 16;
            int a = a_out < a_in ? a_out : a_in;
            if (a > 0) blend_px(cx + dx, cy + dy, col, (uint8_t)a);
        }
    }
}

static void draw_line_aa(int x0, int y0, int x1, int y1, int half_w16, uint32_t col) {
    int minx = (x0 < x1 ? x0 : x1) - 4;
    int maxx = (x0 > x1 ? x0 : x1) + 4;
    int miny = (y0 < y1 ? y0 : y1) - 4;
    int maxy = (y0 > y1 ? y0 : y1) + 4;
    int vx = (x1 - x0) * 16;
    int vy = (y1 - y0) * 16;
    int vlen2 = vx * vx + vy * vy;
    if (vlen2 == 0) return;
    for (int py = miny; py <= maxy; py++) {
        for (int px = minx; px <= maxx; px++) {
            int wx = (px - x0) * 16;
            int wy = (py - y0) * 16;
            int dot = wx * vx + wy * vy;
            int cx, cy;
            if (dot <= 0) { cx = 0; cy = 0; }
            else if (dot >= vlen2) { cx = vx; cy = vy; }
            else {
                int t256 = (int)udiv32((uint32_t)dot * 256u, (uint32_t)vlen2, NULL);
                cx = (vx * t256) >> 8;
                cy = (vy * t256) >> 8;
            }
            int dx = wx - cx;
            int dy = wy - cy;
            int d16 = (int)isqrt32((uint32_t)(dx * dx + dy * dy));
            if (d16 >= half_w16 + 8) continue;
            int a = (d16 <= half_w16 - 8) ? 255 : ((half_w16 + 8 - d16) * 255) / 16;
            if (a > 0) blend_px(px, py, col, (uint8_t)a);
        }
    }
}

static void draw_wifi_arcs(int cx, int cy, int r1, int r2, int r3, int bw16, uint32_t col) {
    int rs[3] = {r1, r2, r3};
    for (int k = 0; k < 3; k++) {
        int r = rs[k];
        int ro16 = r * 16 + bw16 / 2;
        int ri16 = r * 16 - bw16 / 2;
        int pad = r + 3;
        for (int dy = -pad; dy <= 0; dy++) {
            for (int dx = -pad; dx <= pad; dx++) {
                int adx = dx < 0 ? -dx : dx;
                if (adx * 10 > (-dy) * 11) continue;
                int d16 = (int)isqrt32((uint32_t)((dx * 16) * (dx * 16) + (dy * 16) * (dy * 16)));
                if (d16 >= ro16 + 8 || d16 <= ri16 - 8) continue;
                int a_out = (d16 <= ro16 - 8) ? 255 : ((ro16 + 8 - d16) * 255) / 16;
                int a_in = (d16 >= ri16 + 8) ? 255 : ((d16 - (ri16 - 8)) * 255) / 16;
                int a = a_out < a_in ? a_out : a_in;
                if (a > 0) blend_px(cx + dx, cy + dy, col, (uint8_t)a);
            }
        }
    }
    fill_circle(cx, cy - 1, 2, col);
}

#include "leica_font.h"

static inline int font_size_idx(int scale) {
    if (scale <= 1) return 0;
    if (scale >= 5) return 4;
    return scale - 1;
}

static void draw_text(int x, int y, const char *s, int scale, uint32_t col) {
    int si = font_size_idx(scale);
    int base_y = y + (int)LEICA_FONT_CAP[si];
    int cx = x;
    while (*s) {
        uint8_t u = (uint8_t)*s;
        uint32_t ci = (u >= 0x20u && u <= 0x7Eu) ? (uint32_t)(u - 0x20u) : 0u;
        const LeicaGlyph *g = &LEICA_FONT_GLYPHS[si][ci];
        int gx = cx + (int)g->off_x;
        int gy = base_y + (int)g->off_y;
        const uint8_t *alpha = &LEICA_FONT_ALPHA[g->data_off];
        for (int row = 0; row < (int)g->h; row++) {
            int py = gy + row;
            for (int col_x = 0; col_x < (int)g->w; col_x++) {
                uint8_t ga = alpha[row * (int)g->w + col_x];
                if (ga) blend_px(gx + col_x, py, col, ga);
            }
        }
        cx += (int)g->adv;
        s++;
    }
}

static int text_width(const char *s, int scale) {
    int si = font_size_idx(scale);
    int w = 0;
    while (*s) {
        uint8_t u = (uint8_t)*s;
        uint32_t ci = (u >= 0x20u && u <= 0x7Eu) ? (uint32_t)(u - 0x20u) : 0u;
        w += (int)LEICA_FONT_GLYPHS[si][ci].adv;
        s++;
    }
    return w;
}

static void draw_text_center(int cx, int y, const char *s, int scale, uint32_t col) {
    draw_text(cx - (text_width(s, scale) >> 1), y, s, scale, col);
}

static void draw_text_center_v(int cx, int cy, const char *s, int scale, uint32_t col) {
    int si = font_size_idx(scale);
    int cap = (int)LEICA_FONT_CAP[si];
    draw_text(cx - (text_width(s, scale) >> 1), cy - (cap >> 1), s, scale, col);
}

static void draw_text_right(int rx, int y, const char *s, int scale, uint32_t col) {
    draw_text(rx - text_width(s, scale), y, s, scale, col);
}

/* ---- View Modes & Pages ---- */
enum {
    VIEW_FULL = 0,
    VIEW_LIVEVIEW = 1,
    VIEW_PILL = 2
};

enum {
    PAGE_STATUS = 0,
    PAGE_SHUTTER = 2,
    PAGE_LENS = 3,
    PAGE_EV = 5,
    PAGE_FN = 6,
    PAGE_MENU = 7,
    PAGE_WIFI = 8,
    PAGE_LIST = 9,
    PAGE_FILM = 10,
    PAGE_ROLL = 11,
    PAGE_DARKROOM = 12,
    PAGE_PRINTS = 13,
    PAGE_FILM_SET = 14,
    PAGE_GPS = 15,
    PAGE_ROLL_VIEW = 16,
    PAGE_FOTOS = 17
};

enum {
    LIST_MISO = 0,
    LIST_ISORANGE = 1,
    LIST_LENS = 2
};

static int g_miso_val = 4;      /* Stored Manual ISO (1EV: 1..9, default 800) */
static int g_miso_1_3_val = 10; /* Stored Manual ISO (1/3EV: 1..25, default 800) */
static int g_list_kind = LIST_MISO;
static int g_list_scroll = 0;   /* Scroll offset in pixels */

/* Saved Manual Lens Presets (Name, Focal Length mm, Aperture f/) + SD persistence */
#define MAX_LENS_PRESETS 16
typedef struct {
    char name[20];
    char focal[8];
    char ap[8];
} LensPreset;

static LensPreset g_lens_presets[MAX_LENS_PRESETS];
static int  g_lens_preset_cnt = 0;
static int  g_lens_active_idx = 0;  /* -1 = Uncoded, 0..cnt-1 = active saved preset */
static int  g_lens_edit_idx   = -1; /* -1 = adding new preset, >=0 = editing preset */
static int  g_lens_list_return = PAGE_STATUS; /* Return target for LIST_LENS (< BACK) */
static char g_lens_name[20]   = "Summilux-M";
static char g_lens_focal[8]   = "28";
static char g_lens_ap[8]      = "1.4";
static int  g_lens_field      = 0; /* 0=Name, 1=Focal, 2=Aperture */
static int  g_lens_kb_num     = 0; /* 0=Alpha, 1=Numbers/Symbols */
static int  g_lens_kb_shift   = 0; /* 0=lower, 1=UPPER */
static int  g_lens_fresh      = 0; /* 1=next digit replaces field for fast entry */
static char g_last_exif_file[64];

static void lens_apply_active(void) {
    if (g_lens_active_idx >= 0 && g_lens_active_idx < g_lens_preset_cnt) {
        str_copy(g_lens_name, g_lens_presets[g_lens_active_idx].name, sizeof(g_lens_name));
        str_copy(g_lens_focal, g_lens_presets[g_lens_active_idx].focal, sizeof(g_lens_focal));
        str_copy(g_lens_ap, g_lens_presets[g_lens_active_idx].ap, sizeof(g_lens_ap));
    } else {
        g_lens_active_idx = -1;
        g_lens_name[0] = 0;
        g_lens_focal[0] = 0;
        g_lens_ap[0] = 0;
    }
}

static void lens_presets_defaults(void) {
    g_lens_preset_cnt = 6;
    str_copy(g_lens_presets[0].name, "Summilux-M", 20);  str_copy(g_lens_presets[0].focal, "28", 8); str_copy(g_lens_presets[0].ap, "1.4", 8);
    str_copy(g_lens_presets[1].name, "Summicron-M", 20); str_copy(g_lens_presets[1].focal, "35", 8); str_copy(g_lens_presets[1].ap, "2.0", 8);
    str_copy(g_lens_presets[2].name, "Noctilux-M", 20);  str_copy(g_lens_presets[2].focal, "50", 8); str_copy(g_lens_presets[2].ap, "1.2", 8);
    str_copy(g_lens_presets[3].name, "Elmarit-M", 20);   str_copy(g_lens_presets[3].focal, "90", 8); str_copy(g_lens_presets[3].ap, "2.8", 8);
    str_copy(g_lens_presets[4].name, "TTArtisan-M", 20); str_copy(g_lens_presets[4].focal, "35", 8); str_copy(g_lens_presets[4].ap, "1.4", 8);
    str_copy(g_lens_presets[5].name, "Jupiter-8", 20);   str_copy(g_lens_presets[5].focal, "50", 8); str_copy(g_lens_presets[5].ap, "2.0", 8);
    g_lens_active_idx = 0;
    lens_apply_active();
}

static void lens_presets_save(void) {
#ifdef HOST_PREVIEW
    return;
#else
    char buf[1024];
    buf[0] = 0;
    char num[16];
    str_cat(buf, "ACTIVE=", sizeof(buf));
    int_to_str(g_lens_active_idx, num);
    str_cat(buf, num, sizeof(buf));
    str_cat(buf, "\n", sizeof(buf));
    for (int i = 0; i < g_lens_preset_cnt; i++) {
        str_cat(buf, g_lens_presets[i].name, sizeof(buf));
        str_cat(buf, "|", sizeof(buf));
        str_cat(buf, g_lens_presets[i].focal, sizeof(buf));
        str_cat(buf, "|", sizeof(buf));
        str_cat(buf, g_lens_presets[i].ap, sizeof(buf));
        str_cat(buf, "\n", sizeof(buf));
    }
    long fd = sc3(SYS_OPEN, (long)"/mnt/mmc/M11-LENS.CFG", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        sc3(SYS_WRITE, fd, (long)buf, str_len(buf));
        sc1(SYS_CLOSE, fd);
    }
#endif
}

static void lens_presets_load(void) {
    lens_presets_defaults();
#ifdef HOST_PREVIEW
    return;
#else
    long fd = sc3(SYS_OPEN, (long)"/mnt/mmc/M11-LENS.CFG", O_RDONLY, 0);
    if (fd < 0) return;
    char buf[1024];
    long n = sc3(SYS_READ, fd, (long)buf, (long)(sizeof(buf) - 1));
    sc1(SYS_CLOSE, fd);
    if (n <= 0) return;
    buf[n] = 0;

    int parsed_cnt = 0;
    int parsed_act = 0;
    int pos = 0;
    while (pos < (int)n) {
        int line_start = pos;
        while (pos < (int)n && buf[pos] != '\n' && buf[pos] != '\r') pos++;
        int line_end = pos;
        while (pos < (int)n && (buf[pos] == '\n' || buf[pos] == '\r')) pos++;
        if (line_end <= line_start) continue;

        if (line_end - line_start >= 8 &&
            buf[line_start] == 'A' && buf[line_start + 1] == 'C' &&
            buf[line_start + 2] == 'T' && buf[line_start + 6] == '=') {
            int p = line_start + 7, neg = 0, v = 0;
            if (p < line_end && buf[p] == '-') { neg = 1; p++; }
            while (p < line_end && buf[p] >= '0' && buf[p] <= '9') {
                v = v * 10 + (buf[p] - '0');
                p++;
            }
            parsed_act = neg ? -v : v;
            continue;
        }
        if (parsed_cnt >= MAX_LENS_PRESETS) continue;
        int b1 = -1, b2 = -1;
        for (int i = line_start; i < line_end; i++) {
            if (buf[i] == '|') {
                if (b1 < 0) b1 = i;
                else { b2 = i; break; }
            }
        }
        if (b1 < 0 || b2 < 0) continue;
        LensPreset *lp = &g_lens_presets[parsed_cnt];
        int k = 0;
        for (int i = line_start; i < b1 && k < 19; i++) lp->name[k++] = buf[i];
        lp->name[k] = 0;
        k = 0;
        for (int i = b1 + 1; i < b2 && k < 7; i++) lp->focal[k++] = buf[i];
        lp->focal[k] = 0;
        k = 0;
        for (int i = b2 + 1; i < line_end && k < 7; i++) lp->ap[k++] = buf[i];
        lp->ap[k] = 0;
        parsed_cnt++;
    }
    if (parsed_cnt > 0) {
        g_lens_preset_cnt = parsed_cnt;
        /* Ensure newly added built-ins (TTArtisan 35/1.4 & Jupiter-8 50/2.0) exist even on older M11-LENS.CFG */
        int has_tt = 0, has_j8 = 0;
        for (int i = 0; i < g_lens_preset_cnt; i++) {
            const char *nm = g_lens_presets[i].name;
            if ((nm[0] == 'T' || nm[0] == 't') && (nm[1] == 'T' || nm[1] == 't')) has_tt = 1;
            if ((nm[0] == 'J' || nm[0] == 'j') && (nm[1] == 'u' || nm[1] == 'U')) has_j8 = 1;
        }
        if (!has_tt && g_lens_preset_cnt < MAX_LENS_PRESETS) {
            str_copy(g_lens_presets[g_lens_preset_cnt].name, "TTArtisan-M", 20);
            str_copy(g_lens_presets[g_lens_preset_cnt].focal, "35", 8);
            str_copy(g_lens_presets[g_lens_preset_cnt].ap, "1.4", 8);
            g_lens_preset_cnt++;
        }
        if (!has_j8 && g_lens_preset_cnt < MAX_LENS_PRESETS) {
            str_copy(g_lens_presets[g_lens_preset_cnt].name, "Jupiter-8", 20);
            str_copy(g_lens_presets[g_lens_preset_cnt].focal, "50", 8);
            str_copy(g_lens_presets[g_lens_preset_cnt].ap, "2.0", 8);
            g_lens_preset_cnt++;
        }
        if (parsed_act >= -1 && parsed_act < g_lens_preset_cnt) g_lens_active_idx = parsed_act;
        else g_lens_active_idx = 0;
        lens_apply_active();
    }
#endif
}

static void lens_begin_add(void) {
    g_lens_edit_idx = -1;
    g_lens_name[0] = 0;
    g_lens_focal[0] = 0;
    g_lens_ap[0] = 0;
    g_lens_field = 0;
    g_lens_kb_num = 0;
    g_lens_kb_shift = 1;
    g_lens_fresh = 0;
}

static void lens_begin_edit(int idx) {
    if (idx < 0 || idx >= g_lens_preset_cnt) { lens_begin_add(); return; }
    g_lens_edit_idx = idx;
    str_copy(g_lens_name, g_lens_presets[idx].name, sizeof(g_lens_name));
    str_copy(g_lens_focal, g_lens_presets[idx].focal, sizeof(g_lens_focal));
    str_copy(g_lens_ap, g_lens_presets[idx].ap, sizeof(g_lens_ap));
    g_lens_field = 0;
    g_lens_kb_num = 0;
    g_lens_kb_shift = 0;
    g_lens_fresh = 0;
}

static void lens_commit_editor(void) {
    if (!g_lens_name[0] && !g_lens_focal[0] && !g_lens_ap[0]) {
        lens_apply_active();
        return;
    }
    if (!g_lens_name[0]) str_copy(g_lens_name, "M-Lens", sizeof(g_lens_name));
    int dst_idx = g_lens_edit_idx;
    if (dst_idx < 0 || dst_idx >= g_lens_preset_cnt) {
        if (g_lens_preset_cnt < MAX_LENS_PRESETS) dst_idx = g_lens_preset_cnt++;
        else dst_idx = MAX_LENS_PRESETS - 1;
    }
    str_copy(g_lens_presets[dst_idx].name, g_lens_name, 20);
    str_copy(g_lens_presets[dst_idx].focal, g_lens_focal, 8);
    str_copy(g_lens_presets[dst_idx].ap, g_lens_ap, 8);
    g_lens_active_idx = dst_idx;
    lens_apply_active();
    lens_presets_save();
}

static void lens_delete_editing(void) {
    if (g_lens_edit_idx < 0 || g_lens_edit_idx >= g_lens_preset_cnt) return;
    for (int i = g_lens_edit_idx; i + 1 < g_lens_preset_cnt; i++) {
        g_lens_presets[i] = g_lens_presets[i + 1];
    }
    g_lens_preset_cnt--;
    if (g_lens_active_idx == g_lens_edit_idx) g_lens_active_idx = (g_lens_preset_cnt > 0) ? 0 : -1;
    else if (g_lens_active_idx > g_lens_edit_idx) g_lens_active_idx--;
    g_lens_edit_idx = -1;
    lens_apply_active();
    lens_presets_save();
}

static void sync_miso_memory(const CamState *st) {
    if (!is_auto_iso(st)) {
        if (st->iso_val >= 1 && st->iso_val < 10) g_miso_val = st->iso_val;
        if (st->iso_1_3_val >= 1 && st->iso_1_3_val < 26) g_miso_1_3_val = st->iso_1_3_val;
    }
}

static const char *miso_stored_str(const CamState *st) {
    if (st->iso_step_val == 1) {
        int i3 = (g_miso_1_3_val >= 1 && g_miso_1_3_val < 26) ? g_miso_1_3_val : 10;
        return ISO_NAMES_1_3[i3];
    }
    int i1 = (g_miso_val >= 1 && g_miso_val < 10) ? g_miso_val : 4;
    return ISO_NAMES[i1];
}

static void toggle_auto_manual_iso(CamState *st) {
    if (is_auto_iso(st)) {
        st->iso_val = (g_miso_val >= 1 && g_miso_val < 10) ? g_miso_val : 4;
        st->iso_1_3_val = (g_miso_1_3_val >= 1 && g_miso_1_3_val < 26) ? g_miso_1_3_val : 10;
    } else {
        sync_miso_memory(st);
        st->iso_val = 0;
        st->iso_1_3_val = 0;
    }
}

static int shutter_is_manual(const CamState *st);

static const char *mode_letter(const CamState *st) {
    if (st->mode_val == 2 || st->mode_val == 8) return "S";
    if (st->mode_val == 3 || st->mode_val == 9) return "M";
    return "P"; /* Aperture Priority (A) removed for manual lenses; only M / P / S */
}

static const char *bat_pct_str(int32_t bat) {
    if (bat >= 4) return "100%";
    if (bat == 3) return "75%";
    if (bat == 2) return "50%";
    if (bat == 1) return "25%";
    if (bat == 0) return "5%";
    return "--%";
}

static void draw_battery_widget(int rx, int cy, int32_t bat, int show_pct) {
    int bx = rx - 46;
    int by = cy - 11;
    if (show_pct) {
        draw_text_right(bx - 10, cy - 9, bat_pct_str(bat), 3, C_WHITE);
    }
    fill_round_rect(bx, by, 42, 22, 3, C_BLACK, C_WHITE, 2);
    fill_rect(bx + 42, cy - 5, 4, 10, C_WHITE);
    int lvl = bat < 0 ? 0 : (bat > 4 ? 4 : bat);
    int fw = (34 * lvl) / 4;
    if (fw > 0) {
        fill_rect(bx + 4, by + 4, fw, 14, lvl > 1 ? C_GREEN : C_RED);
    }
}

static void draw_gps_off_icon(int cx, int cy, uint32_t col) {
    /* Leica M11-P crossed-out GPS pin icon */
    stroke_circle(cx, cy - 3, 6, 2, col);
    draw_line_aa(cx - 5, cy + 1, cx, cy + 10, 18, col);
    draw_line_aa(cx + 5, cy + 1, cx, cy + 10, 18, col);
    fill_circle(cx, cy - 3, 2, col);
    /* Crisp diagonal slash with black cutout */
    draw_line_aa(cx + 8, cy - 11, cx - 8, cy + 11, 28, C_BLACK);
    draw_line_aa(cx + 8, cy - 10, cx - 8, cy + 10, 16, col);
}

static void draw_cr_icon(int cx, int cy, uint32_t col) {
    /* Leica M11-P Content Credentials ('cr') badge */
    stroke_circle(cx, cy, 11, 2, col);
    fill_rect(cx + 1, cy + 1, 12, 12, C_BLACK);
    fill_rect(cx, cy + 10, 12, 2, col);
    fill_rect(cx + 10, cy, 2, 12, col);
    draw_text_center_v(cx, cy, "cr", 1, col);
}

static int gps_link_state(void);
static void draw_gps_on_icon(int cx, int cy, uint32_t col);

static void draw_status_top_bar(const CamState *st) {
    fill_rect(0, 0, LW, 58, C_BLACK);
    /* Left: compact white [SD] badge + generous spacing + storage readout (flush to x=31) */
    fill_round_rect(31, 19, 25, 22, 3, C_WHITE, C_WHITE, 0);
    draw_text_center_v(43, 30, "SD", 1, C_BLACK);
    const char *stxt = st->storage_str[0] ? st->storage_str : "SD READY";
    draw_text(84, 21, stxt, 3, C_WHITE);

    /* Right: Wi-Fi (MultiNX) + GPS pin pair, CR badge, Battery % + green battery flush to x=769 */
    draw_wifi_arcs(468, 39, 6, 12, 18, 34, st->wifi_on > 0 ? C_WHITE : C_DIM);
    if (st->wifi_on <= 0) draw_line_aa(479, 20, 457, 40, 16, C_DIM);
    int gstate = gps_link_state();
    if (gstate == 2) draw_gps_on_icon(514, 30, C_WHITE);
    else if (gstate == 3) draw_gps_off_icon(514, 30, C_AMBER);
    else draw_gps_off_icon(514, 30, gstate == 1 ? C_GRAY : C_DIM);
    draw_cr_icon(598, 30, C_WHITE);
    draw_battery_widget(769, 30, st->bat_level, 1);
}

static void draw_top_header(const CamState *st, const char *title, int show_back) {
    fill_rect(0, 0, LW, 48, C_BAR_BG);
    fill_rect(0, 47, LW, 1, C_HAIRLINE);

    if (show_back) {
        fill_round_rect(12, 6, 118, 36, 8, C_TILE_BG, C_TILE_EDGE, 1);
        draw_text_center_v(71, 24, "< BACK", 2, C_WHITE);
        draw_text(146, 17, title, 2, C_WHITE);
    } else {
        draw_text(24, 16, title, 3, C_WHITE);
    }
    draw_battery_widget(776, 24, st->bat_level, 1);
}

enum {
    QUICK_NONE = 0,
    QUICK_DRIVE = 1,
    QUICK_METER = 2,
    QUICK_WB = 3,
    QUICK_QUALITY = 4,
    QUICK_FN = 5
};

static int g_quick_mode = QUICK_NONE;
static int g_quick_scroll = 0;

static int quick_item_count(void) {
    if (g_quick_mode == QUICK_METER) return 3;
    if (g_quick_mode == QUICK_DRIVE) return 5;
    if (g_quick_mode == QUICK_WB) return 8;
    if (g_quick_mode == QUICK_QUALITY) return 7;
    if (g_quick_mode == QUICK_FN) return 5;
    return 0;
}

static int quick_slot_w(void) {
    if (g_quick_mode == QUICK_METER) return 216;
    if (g_quick_mode == QUICK_WB || g_quick_mode == QUICK_QUALITY) return 148;
    return 129;
}

static int quick_max_scroll(void) {
    int total = quick_item_count() * quick_slot_w();
    int view = 648; /* x = 76 .. 724 */
    return (total > view) ? (total - view) : 0;
}

static int quick_active_idx(const CamState *st) {
    if (g_quick_mode == QUICK_METER) {
        int mi = (st->meter_val >= 0 && st->meter_val < 3) ? st->meter_val : 0;
        return (mi == 1) ? 0 : (mi == 2 ? 1 : 2);
    }
    if (g_quick_mode == QUICK_DRIVE) return (st->drive_val >= 0 && st->drive_val < 5) ? st->drive_val : 0;
    if (g_quick_mode == QUICK_WB) return (st->wb_val >= 0 && st->wb_val < 8) ? st->wb_val : 0;
    if (g_quick_mode == QUICK_QUALITY) return (st->quality_val >= 0 && st->quality_val < 7) ? st->quality_val : 3;
    return -1;
}

static void quick_center_active(const CamState *st) {
    int max_s = quick_max_scroll();
    if (max_s <= 0) { g_quick_scroll = 0; return; }
    int act = quick_active_idx(st);
    int sw = quick_slot_w();
    int s = (act >= 0 ? act : 0) * sw + sw / 2 - 324;
    if (s < 0) s = 0;
    if (s > max_s) s = max_s;
    g_quick_scroll = s;
}

/* Returns action: 0=no-op, 1=updated pref (keep open), 2=closed picker, 3=playback, 4=shot, 5=updated pref & closed */
static int quick_apply_item(CamState *st, int item, int allow_close, uint32_t *out_off, int32_t *out_val) {
    int count = quick_item_count();
    if (item < 0 || item >= count) return 0;
    if (out_off) *out_off = 0;
    if (out_val) *out_val = 0;

    if (g_quick_mode == QUICK_METER) {
        int mi_map[3] = {1, 2, 0};
        int nv = mi_map[item];
        if (nv == st->meter_val) {
            if (allow_close) { g_quick_mode = QUICK_NONE; return 2; }
            return 0;
        }
        st->meter_val = nv;
        if (out_off) *out_off = 0x214;
        if (out_val) *out_val = nv;
        if (allow_close) { g_quick_mode = QUICK_NONE; return 5; }
        return 1;
    }
    if (g_quick_mode == QUICK_DRIVE) {
        if (item == st->drive_val) {
            if (allow_close) { g_quick_mode = QUICK_NONE; return 2; }
            return 0;
        }
        st->drive_val = item;
        if (out_off) *out_off = 0x1cc;
        if (out_val) *out_val = item;
        if (allow_close) { g_quick_mode = QUICK_NONE; return 5; }
        return 1;
    }
    if (g_quick_mode == QUICK_WB) {
        if (item == st->wb_val) {
            if (allow_close) { g_quick_mode = QUICK_NONE; return 2; }
            return 0;
        }
        st->wb_val = item;
        if (out_off) *out_off = 0x74;
        if (out_val) *out_val = item;
        if (allow_close) { g_quick_mode = QUICK_NONE; return 5; }
        return 1;
    }
    if (g_quick_mode == QUICK_QUALITY) {
        if (item == st->quality_val) {
            if (allow_close) { g_quick_mode = QUICK_NONE; return 2; }
            return 0;
        }
        st->quality_val = item;
        if (out_off) *out_off = 0x5c;
        if (out_val) *out_val = item;
        if (allow_close) { g_quick_mode = QUICK_NONE; return 5; }
        return 1;
    }
    if (g_quick_mode == QUICK_FN) {
        if (item == 0) {
            st->peaking_val = (st->peaking_val + 1) % 4;
            st->peaking_lvl = st->peaking_val ? 2 : 0;
            if (out_off) *out_off = 0x1b8;
            if (out_val) *out_val = st->peaking_val;
            return 1;
        }
        if (item == 1) {
            st->grid_val = (st->grid_val + 1) % 4;
            if (out_off) *out_off = 0x274;
            if (out_val) *out_val = st->grid_val;
            return 1;
        }
        if (item == 2) {
            st->nolens_val = st->nolens_val ? 0 : 1;
            if (out_off) *out_off = 0x30c;
            if (out_val) *out_val = st->nolens_val;
            return 1;
        }
        if (item == 3) { g_quick_mode = QUICK_NONE; return 3; }
        if (item == 4) return 4;
    }
    return 0;
}

static void draw_triangle_left(int cx, int cy, int sz, uint32_t col) {
    for (int dx = 0; dx <= sz; dx++) {
        int h = dx;
        fill_rect(cx - sz / 2 + dx, cy - h, 1, h * 2 + 1, col);
    }
}

static void draw_triangle_right(int cx, int cy, int sz, uint32_t col) {
    for (int dx = 0; dx <= sz; dx++) {
        int h = sz - dx;
        fill_rect(cx - sz / 2 + dx, cy - h, 1, h * 2 + 1, col);
    }
}

static void draw_drive_icon(int cx, int cy, int di, uint32_t col) {
    uint32_t dim = (col == C_WHITE) ? C_GRAY : col;
    uint32_t dim2 = (col == C_WHITE) ? C_DIM : col;
    if (di == 0) {
        fill_round_rect(cx - 19, cy - 13, 38, 26, 3, C_TILE_BG, col, 2);
    } else if (di == 1) {
        fill_round_rect(cx - 13, cy - 16, 32, 22, 3, C_TILE_BG, dim, 2);
        fill_round_rect(cx - 21, cy - 8, 32, 22, 3, C_TILE_BG, col, 2);
    } else if (di == 2) {
        fill_round_rect(cx - 10, cy - 18, 30, 20, 3, C_TILE_BG, dim2, 2);
        fill_round_rect(cx - 15, cy - 12, 30, 20, 3, C_TILE_BG, dim, 2);
        fill_round_rect(cx - 20, cy - 6, 30, 20, 3, C_TILE_BG, col, 2);
    } else {
        stroke_circle(cx - 11, cy + 2, 12, 2, col);
        fill_rect(cx - 14, cy - 14, 6, 2, col);
        draw_line_aa(cx - 11, cy + 2, cx - 5, cy - 5, 16, col);
        draw_text(cx + 6, cy - 7, di == 3 ? "2s" : "10", 2, col);
    }
}

static void draw_meter_icon(int cx, int cy, int mi, uint32_t col) {
    /* Authentic Leica M11-P metering icons (44x28 rounded frame) */
    fill_round_rect(cx - 22, cy - 14, 44, 28, 6, C_TILE_BG, col, 2);
    if (mi == 0) {
        /* Multi-field: inner parentheses brackets + solid center dot */
        stroke_circle(cx, cy, 9, 2, col);
        fill_rect(cx - 5, cy - 11, 11, 5, C_TILE_BG);
        fill_rect(cx - 5, cy + 7, 11, 5, C_TILE_BG);
        fill_circle(cx, cy, 4, col);
    } else if (mi == 1) {
        /* Center-weighted: wide inner parentheses brackets (no dot), keeping outer border intact */
        stroke_circle(cx, cy, 9, 2, col);
        fill_rect(cx - 5, cy - 11, 11, 4, C_TILE_BG);
        fill_rect(cx - 5, cy + 8, 11, 4, C_TILE_BG);
    } else {
        /* Spot: inner circle + solid center dot */
        stroke_circle(cx, cy, 6, 2, col);
        fill_circle(cx, cy, 2, col);
    }
}

static void draw_status_card_dim(const CamState *st, int dimmed) {
    uint32_t card_bg = dimmed ? 0xFF23292Fu : C_SLATE;
    uint32_t fg_val  = dimmed ? 0xFF9EAAB4u : C_WHITE;
    uint32_t fg_lbl  = dimmed ? 0xFF7B8791u : C_GRAY;
    uint32_t fg_tick = dimmed ? 0xFF7E8A94u : C_WHITE;
    uint32_t fg_sub  = dimmed ? 0xFF66727Cu : 0xFFDCE4ECu;
    uint32_t box_edg = dimmed ? 0xFF56626Cu : C_SLATE_EDGE;

    fill_round_rect(31, 62, 738, 226, 12, card_bg, card_bg, 0);

    int meter_cx = 400;
    int step_px = 15;
    int ev_idx = effective_meter_ev_idx(st);
    int ev_steps = ev_idx - 9;

    /* Authentic Leica M11-P dual-row exposure scale:
     * Upper row: center 0 is amber-yellow; Lower row: active EV offset is Leica Red! */
    for (int s = -9; s <= 9; s++) {
        int tx = meter_cx + s * step_px;
        int is_major = (s == -9 || s == -6 || s == -3 || s == 0 || s == 3 || s == 6 || s == 9);
        int is_ev = (s == ev_steps);
        int th = is_major ? 26 : 15;
        int ty = 108 - th;
        int tw = (s == 0) ? 5 : (is_major ? 4 : 3);
        uint32_t top_col = (s == 0) ? C_AMBER : fg_tick;
        fill_rect(tx - (tw >> 1), ty, tw, th, top_col);

        /* Lower indicator segment (4px gap below upper ticks) */
        int bh = is_ev ? 10 : 8;
        int bw = is_ev ? 5 : 3;
        uint32_t bot_col = is_ev ? C_RED : fg_sub;
        fill_rect(tx - (bw >> 1), 112, bw, bh, bot_col);
    }
    const char *scale_lbls[7] = {"-3", "2", "1", "0", "1", "2", "3+"};
    for (int i = 0; i < 7; i++) {
        int lx = meter_cx + (i - 3) * 3 * step_px;
        draw_text_center(lx, 128, scale_lbls[i], 2, (i == 3) ? fg_val : fg_lbl);
    }
    /* Subtle side chevron cues for inline Home EV tap (-/+ 1/3 EV), zero chunky buttons */
    if (!dimmed && st->mode_val != 3 && st->mode_val != 9) {
        draw_triangle_left(232, 102, 6, ev_idx > 0 ? fg_lbl : 0xFF3A4954u);
        draw_triangle_right(568, 102, 6, ev_idx < 18 ? fg_lbl : 0xFF3A4954u);
    }

    const char *ss_str = SHUTTER_NAMES[lookup_shutter_idx(effective_ss(st))];
    const char *iso_val_str = status_iso_value(st);
    const char *ev_str = EV_NAMES[ev_idx];
    if (ev_idx == 6) ev_str = "-1";
    else if (ev_idx == 3) ev_str = "-2";
    else if (ev_idx == 0) ev_str = "-3";
    else if (ev_idx == 12) ev_str = "+1";
    else if (ev_idx == 15) ev_str = "+2";
    else if (ev_idx == 18) ev_str = "+3";
    int auto_iso = is_auto_iso(st);

    /* 4 Leica M11-P Status Columns: MODE | S | ISO / AUTO ISO | [ EV ] */
    draw_text_center_v(122, 202, mode_letter(st), 4, fg_val);
    draw_text_center(122, 250, "MODE", 2, fg_lbl);

    draw_text_center_v(282, 202, ss_str, 4, fg_val);
    draw_text_center(282, 250, "S", 2, fg_lbl);

    draw_text_center_v(474, 202, iso_val_str, 4, fg_val);
    if (auto_iso) {
        char iso_lbl[20] = "MAX ";
        str_cat(iso_lbl, auto_iso_max_str(st), sizeof(iso_lbl));
        draw_text_center(474, 250, iso_lbl, 2, fg_lbl);
    } else {
        draw_text_center(474, 250, "ISO", 2, fg_lbl);
    }

    fill_round_rect(604, 173, 128, 58, 9, card_bg, box_edg, 2);
    int ev_scale = (str_len(ev_str) >= 4) ? 3 : 4;
    draw_text_center_v(668, 202, ev_str, ev_scale, fg_val);
    draw_text_center(668, 250, "EV", 2, fg_lbl);
}

static void draw_status_card(const CamState *st) {
    draw_status_card_dim(st, g_quick_mode != QUICK_NONE);
}

#include "leica_film.h"
#include "leica_gps.h"
#ifndef HOST_PREVIEW
#define FOTOS_UI_ONLY
#endif
#include "leica_fotos.h"

static void draw_status_tile(const CamState *st, int idx) {
    int col = idx % 6;
    int row = idx / 6;
    int tx = 31 + col * 124;
    int ty = 298 + row * 84;
    int tw = 118, th = 76;
    int cx = tx + tw / 2;
    int cy = ty + th / 2;

    int qi = (st->quality_val >= 0 && st->quality_val < 7) ? st->quality_val : 1;
    int has_raw = (qi >= 3);
    int has_jpg = (qi != 3);

    int dimmed = 0;
    if ((idx == 6 || idx == 7) && !has_raw) dimmed = 1;
    if (idx == 8 && !has_jpg) dimmed = 1;

    uint32_t edge = dimmed ? C_TILE_DIM : C_TILE_EDGE;
    uint32_t fg = dimmed ? C_DIM : C_WHITE;
    fill_round_rect(tx, ty, tw, th, 8, C_TILE_BG, edge, 1);

    if (idx == 0) {
        /* LV (LiveView) bold with crisp horizontal line */
        draw_text_center_v(cx, cy, "LV", 3, C_WHITE);
        fill_rect(cx - 34, cy - 1, 68, 2, C_WHITE);
    } else if (idx == 1) {
        int di = (st->drive_val >= 0 && st->drive_val < 5) ? st->drive_val : 0;
        draw_drive_icon(cx, cy, di, C_WHITE);
    } else if (idx == 2) {
        int mi = (st->meter_val >= 0 && st->meter_val < 3) ? st->meter_val : 0;
        draw_meter_icon(cx, cy, mi, C_WHITE);
    } else if (idx == 3) {
        /* Bold AWB + underline bar */
        int wi = (st->wb_val >= 0 && st->wb_val < 8) ? st->wb_val : 0;
        draw_text_center_v(cx, cy - 6, WB_SHORT[wi], 3, C_WHITE);
        fill_rect(cx - 22, cy + 10, 44, 3, C_WHITE);
    } else if (idx == 4) {
        /* Larger User Profile / Fn silhouette icon */
        fill_circle(cx, cy - 10, 8, C_WHITE);
        fill_round_rect(cx - 16, cy + 1, 32, 16, 8, C_WHITE, C_WHITE, 0);
        fill_rect(cx - 16, cy + 11, 32, 6, C_WHITE);
    } else if (idx == 5) {
        /* Manual Lens Profile summary: Focal + Aperture (e.g. 28mm / f/1.4) or Uncoded */
        if (g_lens_focal[0] && g_lens_ap[0]) {
            char fl[14], ap[14];
            str_copy(fl, g_lens_focal, sizeof(fl));
            str_cat(fl, "mm", sizeof(fl));
            str_copy(ap, "f/", sizeof(ap));
            str_cat(ap, g_lens_ap, sizeof(ap));
            draw_text_center_v(cx, cy - 12, fl, 2, C_WHITE);
            draw_text_center_v(cx, cy + 13, ap, 2, C_GRAY);
        } else if (g_lens_name[0]) {
            draw_text_center_v(cx, cy, g_lens_name, 2, C_WHITE);
        } else {
            draw_text_center_v(cx, cy, "Uncoded", 3, C_WHITE);
        }
    } else if (idx == 6) {
        /* Larger DNG solid white badge */
        if (has_raw) {
            fill_round_rect(cx - 27, cy - 14, 54, 28, 4, C_WHITE, C_WHITE, 0);
            draw_text_center_v(cx, cy, "DNG", 2, C_BLACK);
        } else {
            fill_round_rect(cx - 27, cy - 14, 54, 28, 4, C_TILE_BG, C_TILE_DIM, 2);
            draw_text_center_v(cx, cy, "DNG", 2, C_DIM);
        }
    } else if (idx == 7) {
        /* Larger L-DNG badge with white bottom bar */
        fill_round_rect(cx - 32, cy - 14, 64, 28, 4, C_TILE_BG, fg, 2);
        if (has_raw) fill_rect(cx - 30, cy + 9, 60, 4, C_WHITE);
        draw_text_center_v(cx, cy - 2, "L-DNG", 1, fg);
    } else if (idx == 8) {
        /* Larger L-JPG / M-JPG / S-JPG badge */
        const char *jlbl = "L-JPG";
        if (qi == 1 || qi == 5) jlbl = "M-JPG";
        else if (qi == 2 || qi == 6) jlbl = "S-JPG";
        fill_round_rect(cx - 32, cy - 14, 64, 28, 4, C_TILE_BG, fg, 2);
        if (has_jpg) fill_rect(cx - 30, cy + 9, 60, 4, C_WHITE);
        draw_text_center_v(cx, cy - (has_jpg ? 2 : 0), jlbl, 1, fg);
    } else if (idx == 9) {
        /* 35mm Film Canister & Film Simulation Shelf icon */
        draw_film_tile_icon(cx, cy);
    } else if (idx == 10) {
        /* Larger Leica FOTOS / MultiNX Wi-Fi smartphone icon */
        int px = cx - 16;
        int py = cy - 19;
        fill_round_rect(px, py, 24, 38, 4, C_TILE_BG, C_WHITE, 2);
        fill_rect(px + 8, py + 5, 8, 2, C_WHITE);
        fill_rect(cx - 2, cy + 1, 24, 22, C_TILE_BG);
        draw_wifi_arcs(cx + 8, cy + 18, 5, 10, 15, 30, st->wifi_on > 0 ? C_WHITE : C_DIM);
    } else if (idx == 11) {
        /* Larger Main Menu hamburger icon (3 crisp horizontal bars) */
        fill_round_rect(cx - 20, cy - 12, 40, 3, 1, C_WHITE, C_WHITE, 0);
        fill_round_rect(cx - 20, cy - 1, 40, 3, 1, C_WHITE, C_WHITE, 0);
        fill_round_rect(cx - 20, cy + 10, 40, 3, 1, C_WHITE, C_WHITE, 0);
    }
}

/* Authentic Leica M11-P inline horizontally-scrollable / scrub-selectable Quick Picker bar */
static void draw_quick_picker(const CamState *st) {
    fill_rect(0, 294, LW, LH - 294, C_BLACK);

    const char *title = "";
    int count = quick_item_count();
    int active_idx = quick_active_idx(st);

    if (g_quick_mode == QUICK_METER) {
        int mi = (st->meter_val >= 0 && st->meter_val < 3) ? st->meter_val : 0;
        const char *m_titles[3] = {"Multi-field", "Center-weighted", "Spot"};
        title = m_titles[mi];
    } else if (g_quick_mode == QUICK_DRIVE) {
        int di = (st->drive_val >= 0 && st->drive_val < 5) ? st->drive_val : 0;
        const char *d_titles[5] = {"Single", "Continuous", "Burst", "Self-Timer 2s", "Self-Timer 10s"};
        title = d_titles[di];
    } else if (g_quick_mode == QUICK_WB) {
        int wi = (st->wb_val >= 0 && st->wb_val < 8) ? st->wb_val : 0;
        title = WB_NAMES[wi];
    } else if (g_quick_mode == QUICK_QUALITY) {
        int qi = (st->quality_val >= 0 && st->quality_val < 7) ? st->quality_val : 3;
        const char *q_titles[7] = {
            "L-JPG (Super Fine)", "M-JPG (Fine)", "S-JPG (Normal)",
            "DNG Only", "DNG + L-JPG", "DNG + M-JPG", "DNG + S-JPG"
        };
        title = q_titles[qi];
    } else if (g_quick_mode == QUICK_FN) {
        title = "Quick Functions";
    }

    /* Centered crisp white title right above picker bar */
    draw_text_center_v(400, 326, title, 3, C_WHITE);

    /* Horizontal rounded picker container */
    fill_round_rect(31, 356, 738, 100, 10, C_TILE_BG, 0xFF3E454Du, 1);

    int slot_w = quick_slot_w();
    int max_s = quick_max_scroll();
    if (g_quick_scroll < 0) g_quick_scroll = 0;
    if (g_quick_scroll > max_s) g_quick_scroll = max_s;

    uint32_t active_red = 0xFFE62B19u;

    for (int item = 0; item < count; item++) {
        int cx = 76 + item * slot_w + slot_w / 2 - g_quick_scroll;
        if (cx < 20 || cx > 780) continue;
        int cy = 404;
        int is_act = (item == active_idx);
        uint32_t col = is_act ? active_red : C_WHITE;

        if (g_quick_mode == QUICK_METER) {
            int mi_map[3] = {1, 2, 0}; /* Center-weighted, Spot, Multi-field */
            draw_meter_icon(cx, cy, mi_map[item], col);
        } else if (g_quick_mode == QUICK_DRIVE) {
            draw_drive_icon(cx, cy, item, col);
        } else if (g_quick_mode == QUICK_WB) {
            draw_text_center_v(cx, cy - 6, WB_SHORT[item], 3, col);
            fill_rect(cx - 22, cy + 10, 44, 3, col);
        } else if (g_quick_mode == QUICK_QUALITY) {
            const char *qlbls[7] = {"L-JPG", "M-JPG", "S-JPG", "DNG", "DNG+L", "DNG+M", "DNG+S"};
            fill_round_rect(cx - 42, cy - 16, 84, 32, 5, C_TILE_BG, col, 2);
            if (is_act) fill_rect(cx - 40, cy + 11, 80, 4, col);
            draw_text_center_v(cx, cy - (is_act ? 2 : 0), qlbls[item], 2, col);
        } else if (g_quick_mode == QUICK_FN) {
            const char *fn_top[5] = {"PEAK", "GRID", "LENS", "PLAY", "SHOT"};
            int pi = (st->peaking_val >= 0 && st->peaking_val < 4) ? st->peaking_val : 0;
            int gi = (st->grid_val >= 0 && st->grid_val < 4) ? st->grid_val : 0;
            const char *fn_sub[5] = {
                PEAK_NAMES[pi], GRID_NAMES[gi], st->nolens_val ? "M-ON" : "AUTO", "VIEW", "TAKE"
            };
            int hi = (item == 0 && pi > 0) || (item == 1 && gi > 0) || (item == 2 && st->nolens_val) || (item == 4);
            uint32_t fc = (item == 4) ? active_red : (hi ? active_red : C_WHITE);
            draw_text_center_v(cx, cy - 11, fn_top[item], 2, fc);
            draw_text_center_v(cx, cy + 13, fn_sub[item], 1, hi ? C_WHITE : C_GRAY);
        }
    }

    /* Clean left & right clip masks + outer frame edges + arrow indicators */
    fill_rect(0, 354, 31, 104, C_BLACK);
    fill_rect(769, 354, 31, 104, C_BLACK);
    fill_rect(32, 358, 42, 96, C_TILE_BG);
    fill_rect(726, 358, 42, 96, C_TILE_BG);
    fill_rect(31, 356, 1, 100, 0xFF3E454Du);
    fill_rect(768, 356, 1, 100, 0xFF3E454Du);

    int has_prev = (max_s > 0) ? (g_quick_scroll > 0) : (active_idx > 0);
    int has_next = (max_s > 0) ? (g_quick_scroll < max_s) : (active_idx >= 0 && active_idx + 1 < count);
    draw_triangle_left(52, 406, 6, has_prev ? C_WHITE : 0xFF555D66u);
    draw_triangle_right(748, 406, 6, has_next ? C_WHITE : 0xFF555D66u);

    /* Subtle horizontal scroll thumb when scrollable */
    if (max_s > 0) {
        int track_x = 120, track_w = 560;
        fill_rect(track_x, 449, track_w, 3, 0xFF1F2328u);
        int total_w = count * slot_w;
        int thumb_w = (int)udiv32(648u * (uint32_t)track_w, (uint32_t)total_w, NULL);
        if (thumb_w < 60) thumb_w = 60;
        int thumb_x = track_x + (int)udiv32((uint32_t)g_quick_scroll * (uint32_t)(track_w - thumb_w), (uint32_t)max_s, NULL);
        fill_round_rect(thumb_x, 448, thumb_w, 4, 2, 0xFF7B8590u, 0xFF7B8590u, 0);
    }
}

static void render_status_screen(const CamState *st) {
    fill_rect(0, 0, LW, LH, C_BLACK);
    draw_status_top_bar(st);
    draw_status_card(st);
    if (g_quick_mode != QUICK_NONE) {
        draw_quick_picker(st);
    } else {
        for (int i = 0; i < 12; i++) draw_status_tile(st, i);
    }
}

static const int SS_PRESET_IDX[16] = {1, 7, 13, 16, 22, 28, 31, 34, 37, 40, 43, 46, 49, 52, 54, 0};

static void render_shutter_screen(const CamState *st) {
    fill_rect(0, 0, LW, LH, C_BLACK);
    draw_top_header(st, "SHUTTER SPEED", 1);

    int cur_idx = lookup_shutter_idx(effective_ss(st));
    int is_man = shutter_is_manual(st);
    draw_text(36, 68, "Current:", 2, C_GRAY);
    draw_text(132, 64, SHUTTER_NAMES[cur_idx], 3, C_WHITE);

    fill_round_rect(250, 58, 112, 40, 8, !is_man ? C_SLATE : C_TILE_BG,
                    !is_man ? C_RED : C_TILE_EDGE, !is_man ? 2 : 1);
    draw_text_center_v(306, 78, !is_man ? "AUTO: ON" : "AUTO", 2, C_WHITE);

    const char *steps[4] = {"-1 EV", "-1/3", "+1/3", "+1 EV"};
    for (int i = 0; i < 4; i++) {
        int x = 376 + i * 100;
        fill_round_rect(x, 58, 90, 40, 8, C_TILE_BG, C_TILE_EDGE, 1);
        draw_text_center_v(x + 45, 78, steps[i], 2, C_WHITE);
    }

    for (int i = 0; i < 16; i++) {
        int col = i & 3, row = i >> 2;
        int x = 36 + col * 184;
        int y = 114 + row * 86;
        int idx = SS_PRESET_IDX[i];
        int sel = (is_man && idx == cur_idx);
        fill_round_rect(x, y, 172, 74, 10, sel ? C_SLATE : C_TILE_BG, sel ? C_RED : C_TILE_EDGE, sel ? 2 : 1);
        draw_text_center_v(x + 86, y + 37, SHUTTER_NAMES[idx], 3, C_WHITE);
    }
}

/* ---- Manual Lens Profile Input Page (Lens Name, Focal Length mm, Aperture f/) ---- */
static const char KB_ROW0_A[10] = {'Q','W','E','R','T','Y','U','I','O','P'};
static const char KB_ROW0_N[10] = {'1','2','3','4','5','6','7','8','9','0'};
static const char KB_ROW1_A[9]  = {'A','S','D','F','G','H','J','K','L'};
static const char KB_ROW1_N[9]  = {'-','/','.','+','(',')',':','_','\''};
static const char KB_ROW2_A[7]  = {'Z','X','C','V','B','N','M'};
static const char KB_ROW2_N[7]  = {'M','L','S','X','F','m','f'};

static void lens_append_char(char *buf, int maxlen, char ch) {
    int n = str_len(buf);
    if (n + 1 < maxlen) {
        buf[n] = ch;
        buf[n + 1] = 0;
    }
}

static void lens_backspace(char *buf) {
    int n = str_len(buf);
    if (n > 0) buf[n - 1] = 0;
}

static void render_lens_screen(const CamState *st) {
    fill_rect(0, 0, LW, LH, C_BLACK);
    draw_top_header(st, g_lens_edit_idx >= 0 ? "EDIT LENS" : "ADD LENS", 1);

    /* Optional Delete button when editing an existing saved preset */
    if (g_lens_edit_idx >= 0) {
        fill_round_rect(368, 7, 82, 34, 8, C_TILE_BG, C_RED, 1);
        draw_text_center_v(409, 24, "DEL", 1, C_RED);
    }

    /* Uncoded / No-Lens Release toggle pill in header */
    fill_round_rect(460, 7, 160, 34, 8, st->nolens_val ? C_SLATE : C_TILE_BG,
                    st->nolens_val ? C_RED : C_TILE_EDGE, st->nolens_val ? 2 : 1);
    draw_text_center_v(540, 24, st->nolens_val ? "No-Lens: ON" : "No-Lens: OFF", 1, C_WHITE);

    /* 3 Editable Field Cards: LENS NAME | FOCAL (mm) | APERTURE */
    int fx[3] = {24, 404, 596};
    int fw[3] = {368, 180, 180};
    const char *flbls[3] = {"LENS NAME", "FOCAL (mm)", "APERTURE"};

    char disp[3][28];
    str_copy(disp[0], g_lens_name, sizeof(disp[0]));
    str_copy(disp[1], g_lens_focal, sizeof(disp[1]));
    if (g_lens_focal[0]) str_cat(disp[1], "mm", sizeof(disp[1]));
    str_copy(disp[2], g_lens_ap[0] ? "f/" : "", sizeof(disp[2]));
    str_cat(disp[2], g_lens_ap, sizeof(disp[2]));

    for (int i = 0; i < 3; i++) {
        int act = (g_lens_field == i);
        fill_round_rect(fx[i], 58, fw[i], 82, 10, act ? C_SLATE : C_TILE_BG,
                        act ? C_RED : C_TILE_EDGE, act ? 2 : 1);
        draw_text(fx[i] + 16, 68, flbls[i], 1, act ? C_WHITE : C_GRAY);
        const char *txt = disp[i][0] ? disp[i] : "--";
        int sc = (i == 0 && str_len(txt) > 13) ? 2 : 3;
        draw_text(fx[i] + 16, 98, txt, sc, disp[i][0] ? C_WHITE : C_DIM);
        if (act) {
            int cx = fx[i] + 16 + (disp[i][0] ? text_width(txt, sc) + 4 : 0);
            if (cx < fx[i] + fw[i] - 10) fill_rect(cx, 94, 3, 26, C_RED);
        }
    }

    if (g_lens_field == 0) {
        /* Full QWERTY / 123 Touch Keyboard for Lens Name */
        char s[2] = {0, 0};
        for (int i = 0; i < 10; i++) {
            int kx = 23 + i * 76;
            char ch = g_lens_kb_num ? KB_ROW0_N[i] : KB_ROW0_A[i];
            if (!g_lens_kb_num && !g_lens_kb_shift && ch >= 'A' && ch <= 'Z') ch = (char)(ch + 32);
            s[0] = ch;
            fill_round_rect(kx, 154, 70, 70, 8, C_TILE_BG, C_TILE_EDGE, 1);
            draw_text_center_v(kx + 35, 189, s, 3, C_WHITE);
        }
        for (int i = 0; i < 9; i++) {
            int kx = 61 + i * 76;
            char ch = g_lens_kb_num ? KB_ROW1_N[i] : KB_ROW1_A[i];
            if (!g_lens_kb_num && !g_lens_kb_shift && ch >= 'A' && ch <= 'Z') ch = (char)(ch + 32);
            s[0] = ch;
            fill_round_rect(kx, 230, 70, 70, 8, C_TILE_BG, C_TILE_EDGE, 1);
            draw_text_center_v(kx + 35, 265, s, 3, C_WHITE);
        }
        /* Row 2: SHIFT | 7 keys | DEL */
        fill_round_rect(23, 306, 104, 70, 8, (!g_lens_kb_num && g_lens_kb_shift) ? C_SLATE : C_TILE_BG,
                        (!g_lens_kb_num && g_lens_kb_shift) ? C_RED : C_TILE_EDGE, (!g_lens_kb_num && g_lens_kb_shift) ? 2 : 1);
        draw_text_center_v(75, 341, g_lens_kb_num ? "SYM" : (g_lens_kb_shift ? "ABC" : "abc"), 2, C_WHITE);
        for (int i = 0; i < 7; i++) {
            int kx = 135 + i * 76;
            char ch = g_lens_kb_num ? KB_ROW2_N[i] : KB_ROW2_A[i];
            if (!g_lens_kb_num && !g_lens_kb_shift && ch >= 'A' && ch <= 'Z') ch = (char)(ch + 32);
            s[0] = ch;
            fill_round_rect(kx, 306, 70, 70, 8, C_TILE_BG, C_TILE_EDGE, 1);
            draw_text_center_v(kx + 35, 341, s, 3, C_WHITE);
        }
        fill_round_rect(673, 306, 104, 70, 8, C_TILE_BG, C_TILE_EDGE, 1);
        draw_text_center_v(725, 341, "DEL", 2, C_WHITE);

        /* Row 3: 123/ABC | - | SPACE | CLR | DONE */
        fill_round_rect(23, 382, 114, 74, 8, g_lens_kb_num ? C_SLATE : C_TILE_BG,
                        g_lens_kb_num ? C_RED : C_TILE_EDGE, g_lens_kb_num ? 2 : 1);
        draw_text_center_v(80, 419, g_lens_kb_num ? "ABC" : "123", 2, C_WHITE);

        fill_round_rect(145, 382, 64, 74, 8, C_TILE_BG, C_TILE_EDGE, 1);
        draw_text_center_v(177, 419, "-", 3, C_WHITE);

        fill_round_rect(217, 382, 248, 74, 8, C_TILE_BG, C_TILE_EDGE, 1);
        draw_text_center_v(341, 419, "SPACE", 2, C_GRAY);

        fill_round_rect(473, 382, 116, 74, 8, C_TILE_BG, C_TILE_EDGE, 1);
        draw_text_center_v(531, 419, "CLR", 2, C_WHITE);

        fill_round_rect(597, 382, 180, 74, 8, C_SLATE, C_RED, 2);
        draw_text_center_v(687, 419, "DONE", 2, C_WHITE);
    } else {
        /* Large Numeric Keypad (left) + Quick Presets & DONE (right) for Focal Length / Aperture */
        const char *num_lbls[12] = {
            "1", "2", "3",
            "4", "5", "6",
            "7", "8", "9",
            g_lens_field == 2 ? "." : "CLR", "0", "DEL"
        };
        for (int i = 0; i < 12; i++) {
            int col = i % 3, row = i / 3;
            int kx = 24 + col * 150;
            int ky = 154 + row * 78;
            fill_round_rect(kx, ky, 142, 70, 10, C_TILE_BG, C_TILE_EDGE, 1);
            draw_text_center_v(kx + 71, ky + 35, num_lbls[i], (i == 9 || i == 11) ? 2 : 3, C_WHITE);
        }

        const char *focal_pre[6] = {"28mm", "35mm", "50mm", "75mm", "90mm", "CLR"};
        const char *ap_pre[6]    = {"f/1.4", "f/2.0", "f/2.8", "f/4.0", "f/5.6", "CLR"};
        const char *const *pre = (g_lens_field == 1) ? focal_pre : ap_pre;
        for (int i = 0; i < 6; i++) {
            int col = i & 1, row = i >> 1;
            int kx = 486 + col * 149;
            int ky = 154 + row * 78;
            fill_round_rect(kx, ky, 141, 70, 10, C_TILE_BG, C_TILE_EDGE, 1);
            draw_text_center_v(kx + 70, ky + 35, pre[i], 2, C_WHITE);
        }
        fill_round_rect(486, 388, 290, 70, 10, C_SLATE, C_RED, 2);
        draw_text_center_v(631, 423, "DONE", 3, C_WHITE);
    }
}

/* Shared touch handler for PAGE_LENS (used by both NX2000 arm_main and host simulator)
 * out_done: 1 = saved preset (DONE), 2 = deleted preset (DEL) */
static int handle_lens_touch(CamState *st, int lx, int ly, int *out_done, int *out_nolens_changed) {
    if (out_done) *out_done = 0;
    if (out_nolens_changed) *out_nolens_changed = 0;

    /* Header DEL button when editing an existing preset */
    if (g_lens_edit_idx >= 0 && lx >= 368 && lx < 450 && ly >= 4 && ly < 46) {
        lens_delete_editing();
        if (out_done) *out_done = 2;
        return 1;
    }

    /* Header No-Lens toggle */
    if (lx >= 460 && lx < 620 && ly >= 4 && ly < 46) {
        st->nolens_val = st->nolens_val ? 0 : 1;
        if (out_nolens_changed) *out_nolens_changed = 1;
        return 1;
    }
    /* Select one of the 3 editable fields */
    if (ly >= 54 && ly < 144) {
        if (lx >= 20 && lx < 396) { g_lens_field = 0; g_lens_fresh = 0; return 1; }
        if (lx >= 400 && lx < 588) { g_lens_field = 1; g_lens_fresh = 1; return 1; }
        if (lx >= 592 && lx < 780) { g_lens_field = 2; g_lens_fresh = 1; return 1; }
        return 0;
    }

    if (g_lens_field == 0) {
        if (ly >= 154 && ly < 224) {
            for (int i = 0; i < 10; i++) {
                int kx = 23 + i * 76;
                if (lx >= kx && lx < kx + 70) {
                    char ch = g_lens_kb_num ? KB_ROW0_N[i] : KB_ROW0_A[i];
                    if (!g_lens_kb_num && !g_lens_kb_shift && ch >= 'A' && ch <= 'Z') ch = (char)(ch + 32);
                    lens_append_char(g_lens_name, sizeof(g_lens_name), ch);
                    if (!g_lens_kb_num && g_lens_kb_shift) g_lens_kb_shift = 0;
                    return 1;
                }
            }
        } else if (ly >= 230 && ly < 300) {
            for (int i = 0; i < 9; i++) {
                int kx = 61 + i * 76;
                if (lx >= kx && lx < kx + 70) {
                    char ch = g_lens_kb_num ? KB_ROW1_N[i] : KB_ROW1_A[i];
                    if (!g_lens_kb_num && !g_lens_kb_shift && ch >= 'A' && ch <= 'Z') ch = (char)(ch + 32);
                    lens_append_char(g_lens_name, sizeof(g_lens_name), ch);
                    if (!g_lens_kb_num && g_lens_kb_shift) g_lens_kb_shift = 0;
                    return 1;
                }
            }
        } else if (ly >= 306 && ly < 376) {
            if (lx >= 23 && lx < 127) {
                if (!g_lens_kb_num) g_lens_kb_shift = !g_lens_kb_shift;
                return 1;
            }
            if (lx >= 673 && lx < 777) {
                lens_backspace(g_lens_name);
                return 1;
            }
            for (int i = 0; i < 7; i++) {
                int kx = 135 + i * 76;
                if (lx >= kx && lx < kx + 70) {
                    char ch = g_lens_kb_num ? KB_ROW2_N[i] : KB_ROW2_A[i];
                    if (!g_lens_kb_num && !g_lens_kb_shift && ch >= 'A' && ch <= 'Z') ch = (char)(ch + 32);
                    lens_append_char(g_lens_name, sizeof(g_lens_name), ch);
                    if (!g_lens_kb_num && g_lens_kb_shift) g_lens_kb_shift = 0;
                    return 1;
                }
            }
        } else if (ly >= 382 && ly < 458) {
            if (lx >= 23 && lx < 137) { g_lens_kb_num = !g_lens_kb_num; return 1; }
            if (lx >= 145 && lx < 209) { lens_append_char(g_lens_name, sizeof(g_lens_name), '-'); return 1; }
            if (lx >= 217 && lx < 465) { lens_append_char(g_lens_name, sizeof(g_lens_name), ' '); g_lens_kb_shift = 1; return 1; }
            if (lx >= 473 && lx < 589) { g_lens_name[0] = 0; g_lens_kb_shift = 1; return 1; }
            if (lx >= 597 && lx < 777) { if (out_done) *out_done = 1; return 1; }
        }
        return 0;
    }

    /* Numeric keypad + presets for Focal Length (1) & Aperture (2) */
    char *dst = (g_lens_field == 1) ? g_lens_focal : g_lens_ap;
    int maxl = (g_lens_field == 1) ? 5 : 6; /* up to 4 digits (e.g. 1200) or 5 chars (e.g. 0.95) */
    for (int i = 0; i < 12; i++) {
        int col = i % 3, row = i / 3;
        int kx = 24 + col * 150, ky = 154 + row * 78;
        if (lx >= kx && lx < kx + 142 && ly >= ky && ly < ky + 70) {
            if (i == 11) {
                g_lens_fresh = 0;
                lens_backspace(dst);
                return 1;
            }
            if (i == 9) {
                if (g_lens_field == 1) {
                    dst[0] = 0;
                    g_lens_fresh = 0;
                    return 1;
                }
                if (g_lens_fresh) { str_copy(dst, "0.", maxl); g_lens_fresh = 0; return 1; }
                int has_dot = 0;
                for (int k = 0; dst[k]; k++) if (dst[k] == '.') has_dot = 1;
                if (!has_dot) {
                    if (!dst[0]) str_copy(dst, "0.", maxl);
                    else lens_append_char(dst, maxl, '.');
                }
                return 1;
            }
            char d = (i == 10) ? '0' : (char)('1' + i);
            if (g_lens_fresh) { dst[0] = 0; g_lens_fresh = 0; }
            lens_append_char(dst, maxl, d);
            return 1;
        }
    }

    const char *focal_vals[5] = {"28", "35", "50", "75", "90"};
    const char *ap_vals[5]    = {"1.4", "2.0", "2.8", "4.0", "5.6"};
    for (int i = 0; i < 6; i++) {
        int col = i & 1, row = i >> 1;
        int kx = 486 + col * 149, ky = 154 + row * 78;
        if (lx >= kx && lx < kx + 141 && ly >= ky && ly < ky + 70) {
            if (i == 5) {
                dst[0] = 0;
                g_lens_fresh = 0;
            } else {
                str_copy(dst, (g_lens_field == 1) ? focal_vals[i] : ap_vals[i], maxl);
                g_lens_fresh = 1;
            }
            return 1;
        }
    }
    if (lx >= 486 && lx < 776 && ly >= 388 && ly < 458) {
        if (out_done) *out_done = 1;
        return 1;
    }
    return 0;
}

static void set_miso_idx(CamState *st, int zero_based_idx) {
    int third = (st->iso_step_val == 1);
    int max = third ? 24 : 8;
    if (zero_based_idx < 0) zero_based_idx = 0;
    if (zero_based_idx > max) zero_based_idx = max;
    int idx = zero_based_idx + 1; /* 1..9 or 1..25 (no AUTO) */
    g_miso_val = third ? (idx - 1) / 3 + 1 : idx;
    g_miso_1_3_val = !third ? (idx - 1) * 3 + 1 : idx;
    st->iso_val = g_miso_val;
    st->iso_1_3_val = g_miso_1_3_val;
}

static void set_iso_range_idx(CamState *st, int idx) {
    int third = (st->iso_step_val == 1);
    if (third) {
        if (idx < 0) idx = 0;
        if (idx > 14) idx = 14;
        st->iso_auto_max3 = idx;
        int i1 = (idx <= 2) ? 0 : (idx - 1) / 3;
        if (i1 > 4) i1 = 4;
        st->iso_auto_max = i1;
    } else {
        if (idx < 0) idx = 0;
        if (idx > 4) idx = 4;
        st->iso_auto_max = idx;
        st->iso_auto_max3 = idx * 3 + 2;
    }
}

static int list_item_count(const CamState *st) {
    if (g_list_kind == LIST_LENS) return g_lens_preset_cnt + 1; /* Uncoded + saved presets (+ ADD is in right card) */
    int third = (st->iso_step_val == 1);
    if (g_list_kind == LIST_MISO) return third ? 25 : 9;
    return third ? 15 : 5;
}

static int list_current_idx(const CamState *st) {
    if (g_list_kind == LIST_LENS) {
        if (g_lens_active_idx < 0 || g_lens_active_idx >= g_lens_preset_cnt) return 0;
        return g_lens_active_idx + 1;
    }
    int third = (st->iso_step_val == 1);
    if (g_list_kind == LIST_MISO) {
        int v = third ? g_miso_1_3_val : g_miso_val;
        int max = third ? 25 : 9;
        if (v < 1) v = 1;
        if (v > max) v = max;
        return v - 1;
    }
    int v = third ? st->iso_auto_max3 : st->iso_auto_max;
    int max = third ? 14 : 4;
    if (v < 0) v = 0;
    if (v > max) v = max;
    return v;
}

static int list_max_scroll(const CamState *st) {
    if (g_list_kind == LIST_LENS) {
        int total_h = list_item_count(st) * 44;
        int view_h = 308;
        return (total_h > view_h) ? (total_h - view_h) : 0;
    }
    int total_h = list_item_count(st) * 76;
    int view_h = 380;
    return (total_h > view_h) ? (total_h - view_h) : 0;
}

static void list_center_on_current(const CamState *st) {
    int cur = list_current_idx(st);
    int s = (g_list_kind == LIST_LENS) ? (cur * 44 - 132) : (cur * 76 - 152);
    int max_s = list_max_scroll(st);
    if (s < 0) s = 0;
    if (s > max_s) s = max_s;
    g_list_scroll = s;
}

/* Cold Leica M11-P 2-column Split Lens Selection Screen (matching Film Lab Settings style) */
static void render_lens_list_screen(const CamState *st) {
    fill_rect(0, 0, LW, LH, C_BLACK);

    int count = list_item_count(st);
    int cur = list_current_idx(st);
    int max_s = list_max_scroll(st);
    if (g_list_scroll < 0) g_list_scroll = 0;
    if (g_list_scroll > max_s) g_list_scroll = max_s;

    /* 1. Left Scrollable Lens List (y=108..416, 44px/row = 7 rows visible without scrolling) */
    for (int i = 0; i < count; i++) {
        int ry = 108 + i * 44 - g_list_scroll;
        if (ry + 44 <= 104 || ry >= 420) continue;
        int cy = ry + 22;
        int is_sel = (i == cur);

        if (is_sel) {
            fill_round_rect(28, ry + 1, 426, 42, 6, 0xFF10151Cu, 0xFF222A34u, 1);
            fill_rect(28, ry + 7, 3, 30, C_WHITE);
        } else if (i + 1 < count && i + 1 != cur) {
            fill_rect(34, ry + 43, 414, 1, 0xFF171B21u);
        }

        if (i == 0) {
            draw_text(44, cy - 7, "Uncoded", 2, is_sel ? C_WHITE : 0xFFB0B8C2u);
            draw_text_right(438, cy - 7, "No EXIF", 2, is_sel ? C_GRAY : C_DIM);
        } else {
            const LensPreset *lp = &g_lens_presets[i - 1];
            const char *nm = lp->name[0] ? lp->name : "M-Lens";
            char spec[20];
            spec[0] = 0;
            if (lp->focal[0]) { str_cat(spec, lp->focal, sizeof(spec)); str_cat(spec, "mm", sizeof(spec)); }
            if (lp->ap[0])    { str_cat(spec, " f/", sizeof(spec)); str_cat(spec, lp->ap, sizeof(spec)); }
            draw_text(44, cy - 7, nm, 2, is_sel ? C_WHITE : 0xFFB0B8C2u);
            draw_text_right(438, cy - 7, spec, 2, is_sel ? C_WHITE : 0xFF9EA7B2u);
        }
    }

    /* Clean top & bottom clip bands so scrolled rows never bleed into header/footer */
    fill_rect(0, 0, LW, 106, C_BLACK);
    fill_rect(0, 418, LW, LH - 418, C_BLACK);

    /* 2. Top Header + Left Section Heading */
    draw_top_header(st, "MANUAL LENS", 1);
    if (g_lens_active_idx >= 0) {
        fill_round_rect(478, 8, 76, 32, 8, C_TILE_BG, C_TILE_EDGE, 1);
        draw_text_center_v(516, 24, "EDIT", 1, C_GRAY);
    }
    fill_round_rect(562, 8, 76, 32, 8, C_TILE_BG, C_TILE_EDGE, 1);
    draw_text_center_v(600, 24, "NEW", 1, C_GRAY);

    draw_text(31, 56, "Lens profiles", 3, C_WHITE);
    draw_text(31, 86, "Manual M-mount presets & EXIF", 1, C_DIM);

    /* Subtle scrollbar thumb next to list only when >7 presets exist */
    if (max_s > 0) {
        int ty = 112, th = 300;
        fill_rect(462, ty, 3, th, 0xFF1A1F26u);
        int bh = (int)udiv32(308u * (uint32_t)th, (uint32_t)(count * 44), NULL);
        if (bh < 32) bh = 32;
        int by = ty + (int)udiv32((uint32_t)g_list_scroll * (uint32_t)(th - bh), (uint32_t)max_s, NULL);
        fill_round_rect(461, by, 5, bh, 2, 0xFF64707Du, 0xFF64707Du, 0);
    }

    /* 3. Right Live Preview Card (pure museum-minimal #0C0F14 card matching Film Lab Settings, zero buttons underneath) */
    const int PX = 476, PY = 108, PW_C = 293, PH_C = 308;
    const int PCX = PX + (PW_C >> 1); /* 622 */
    fill_round_rect(PX, PY, PW_C, PH_C, 12, 0xFF0C0F14u, 0xFF232A33u, 1);

    if (g_lens_active_idx >= 0) {
        draw_lens_cartoon_sprite(PCX, 188, film_lens_sprite_idx());
        const char *ltitle = g_lens_name[0] ? g_lens_name : "Manual M-Lens";
        char lspec[28];
        lspec[0] = 0;
        if (g_lens_focal[0]) { str_cat(lspec, g_lens_focal, sizeof(lspec)); str_cat(lspec, "mm", sizeof(lspec)); }
        if (g_lens_ap[0])    { str_cat(lspec, "  f/", sizeof(lspec)); str_cat(lspec, g_lens_ap, sizeof(lspec)); }

        /* Compute 35mm equivalent focal length (APS-C 1.5x) for subtle EXIF subline */
        int f_int = 0;
        for (int k = 0; g_lens_focal[k] >= '0' && g_lens_focal[k] <= '9'; k++) {
            f_int = f_int * 10 + (g_lens_focal[k] - '0');
        }
        char eqstr[36], nb[12];
        if (f_int > 0) {
            int f35 = (f_int * 15 + 5) / 10;
            str_copy(eqstr, "35mm eq: ", sizeof(eqstr));
            int_to_str(f35, nb); str_cat(eqstr, nb, sizeof(eqstr));
            str_cat(eqstr, "mm  -  Auto EXIF", sizeof(eqstr));
        } else {
            str_copy(eqstr, "Auto EXIF lens stamp", sizeof(eqstr));
        }

        draw_text_center(PCX, 278, ltitle, 2, C_WHITE);
        draw_text_center(PCX, 308, lspec[0] ? lspec : "Custom Profile", 2, C_GRAY);
        draw_text_center(PCX, 342, eqstr, 1, C_DIM);
        draw_text_center(PCX, 390, "MANUAL LENS", 1, 0xFF5A636Eu);
    } else {
        /* Uncoded minimalist mount ring illustration */
        fill_circle(PCX, 188, 52, 0xFF12161Cu);
        stroke_circle(PCX, 188, 52, 2, 0xFF343D48u);
        stroke_circle(PCX, 188, 36, 1, 0xFF485360u);
        fill_circle(PCX, 188, 18, 0xFF0A0D12u);
        draw_line_aa(PCX - 30, 158, PCX + 30, 218, 18, 0xFF566270u);

        draw_text_center(PCX, 278, "Uncoded Lens", 2, C_WHITE);
        draw_text_center(PCX, 310, "No EXIF lens metadata", 1, C_GRAY);
        draw_text_center(PCX, 332, "Native camera EXIF kept", 1, C_DIM);
        draw_text_center(PCX, 390, "MANUAL LENS", 1, 0xFF5A636Eu);
    }

    /* 4. Bottom Footer Hint Bar */
    fill_rect(28, 424, 741, 1, 0xFF1D2229u);
    draw_text(31, 434, "Stamps lens model, focal length and aperture into every JPEG EXIF.", 1, 0xFF9AA3AEu);
    draw_text(31, 456, "TAP LENS  Select", 1, 0xFF545E68u);
    draw_text_right(769, 456, "< BACK  Return", 1, 0xFF545E68u);
}

/* Authentic Leica M11-P vertical scrollable centered option list (ISO, ISO Range) */
static void render_list_screen(const CamState *st) {
    if (g_list_kind == LIST_LENS) {
        render_lens_list_screen(st);
        return;
    }
    fill_rect(0, 0, LW, LH, C_BLACK);

    int count = list_item_count(st);
    int cur = list_current_idx(st);
    int third = (st->iso_step_val == 1);
    int max_s = list_max_scroll(st);
    if (g_list_scroll < 0) g_list_scroll = 0;
    if (g_list_scroll > max_s) g_list_scroll = max_s;

    /* Draw scrollable rows inside y = 76 .. 456 */
    for (int i = 0; i < count; i++) {
        int ry = 76 + i * 76 - g_list_scroll;
        if (ry + 76 <= 72 || ry >= 464) continue;

        if (g_list_kind == LIST_LENS && i == count - 1) {
            /* Bottom row: prominent Leica-styled '+ Add Lens' button */
            if (ry + 10 >= 72 && ry + 62 <= 464) {
                fill_round_rect(256, ry + 12, 288, 52, 10, C_TILE_BG, C_RED, 2);
                draw_text_center_v(400, ry + 38, "+ Add Lens", 3, C_WHITE);
            }
            continue;
        }

        char lbl[44];
        lbl[0] = 0;
        if (g_list_kind == LIST_LENS) {
            if (i == 0) {
                str_copy(lbl, "Uncoded", sizeof(lbl));
            } else {
                const LensPreset *lp = &g_lens_presets[i - 1];
                str_copy(lbl, lp->name[0] ? lp->name : "M-Lens", sizeof(lbl));
                if (lp->focal[0]) {
                    str_cat(lbl, "  ", sizeof(lbl));
                    str_cat(lbl, lp->focal, sizeof(lbl));
                    str_cat(lbl, "mm", sizeof(lbl));
                }
                if (lp->ap[0]) {
                    str_cat(lbl, " f/", sizeof(lbl));
                    str_cat(lbl, lp->ap, sizeof(lbl));
                }
            }
        } else {
            str_copy(lbl, "ISO ", sizeof(lbl));
            if (g_list_kind == LIST_MISO) {
                str_cat(lbl, third ? ISO_NAMES_1_3[i + 1] : ISO_NAMES[i + 1], sizeof(lbl));
            } else {
                str_cat(lbl, third ? AUTO_ISO_MAX_1_3[i] : AUTO_ISO_MAX_1[i], sizeof(lbl));
            }
        }

        int sel = (i == cur);
        /* Uniform scale 3 across all lens rows so every lens has identical typography */
        int sc = (g_list_kind == LIST_LENS) ? 3 : ((str_len(lbl) > 22) ? 2 : 3);
        if (ry + 24 >= 72 && ry + 48 <= 464) {
            draw_text_center_v(400, ry + 36, lbl, sc, sel ? 0xFFFFFFFFu : 0xFFD0D7DEu);
        }
        int line_y = ry + 72;
        if (line_y >= 74 && line_y <= 462) {
            if (sel) {
                fill_rect(64, line_y - 1, 672, 3, 0xFFE62B19u);
            } else {
                fill_rect(64, line_y, 672, 1, 0xFF2B2F36u);
            }
        }
    }

    /* Clean top & bottom mask bands so scrolled rows clip cleanly */
    fill_rect(0, 0, LW, 72, C_BLACK);
    fill_rect(0, 464, LW, LH - 464, C_BLACK);

    /* Minimal Leica M11-P header: < BACK + bold left title + optional EDIT + battery */
    fill_round_rect(24, 18, 92, 34, 8, C_TILE_BG, 0xFF42484Fu, 1);
    draw_text_center_v(70, 35, "< BACK", 1, C_WHITE);
    const char *hdr = (g_list_kind == LIST_LENS) ? "Lens Profiles" :
                      (g_list_kind == LIST_MISO ? "M-ISO" : "ISO Range");
    draw_text(136, 23, hdr, 3, C_WHITE);
    if (g_list_kind == LIST_LENS && g_lens_active_idx >= 0) {
        fill_round_rect(488, 18, 92, 34, 8, C_TILE_BG, C_TILE_EDGE, 1);
        draw_text_center_v(534, 35, "EDIT", 1, C_WHITE);
    }
    draw_battery_widget(769, 34, st->bat_level, 1);

    /* Subtle right-edge scrollbar thumb when scrollable */
    if (max_s > 0) {
        int track_y = 84, track_h = 368;
        fill_rect(760, track_y, 3, track_h, 0xFF1F2328u);
        int thumb_h = (int)udiv32(380u * (uint32_t)track_h, (uint32_t)(count * 76), NULL);
        if (thumb_h < 34) thumb_h = 34;
        int thumb_y = track_y + (int)udiv32((uint32_t)g_list_scroll * (uint32_t)(track_h - thumb_h), (uint32_t)max_s, NULL);
        fill_round_rect(759, thumb_y, 5, thumb_h, 2, 0xFF6B747Du, 0xFF6B747Du, 0);
    }
}

static void draw_ev_content(const CamState *st) {
    fill_rect(0, 49, LW, 355, C_BLACK);
    int is_manual = (st->mode_val == 3 || st->mode_val == 9);
    int ev_idx = st->ev_val;
    if (ev_idx < 0) ev_idx = 0;
    if (ev_idx > 18) ev_idx = 18;

    draw_text_center(400, 112, EV_NAMES[ev_idx], 5, ev_idx != 9 ? C_RED : C_WHITE);
    draw_text_center(400, 174,
        is_manual ? "EXPOSURE COMPENSATION LOCKED (M)"
                  : "EXPOSURE COMPENSATION",
        2, is_manual ? C_AMBER : C_GRAY);

    int track_x0 = 76;
    fill_rect(track_x0, 304, 648, 3, C_TILE_EDGE);
    for (int i = 0; i <= 18; i++) {
        int tx = track_x0 + i * 36;
        int maj = (i % 3 == 0);
        fill_rect(tx - 1, maj ? 282 : 292, 2, maj ? 22 : 12, i == 9 ? C_WHITE : C_DIM);
        if (maj) draw_text_center(tx, 254, EV_NAMES[i], 2, i == ev_idx ? C_RED : C_GRAY);
    }
    /* Minimalist side chevron cues for tapping left/right edge (-/+ 1/3 EV), zero button boxes */
    draw_triangle_left(34, 305, 8, (ev_idx > 0 && !is_manual) ? C_GRAY : 0xFF282E36u);
    draw_triangle_right(766, 305, 8, (ev_idx < 18 && !is_manual) ? C_GRAY : 0xFF282E36u);

    int kx = track_x0 + ev_idx * 36;
    fill_circle(kx, 305, 16, C_WHITE);
    fill_circle(kx, 305, 11, C_BLACK);
    fill_circle(kx, 305, 6, ev_idx != 9 ? C_RED : C_WHITE);
}

static void render_ev_screen(const CamState *st) {
    fill_rect(0, 0, LW, LH, C_BLACK);
    draw_top_header(st, "EXPOSURE COMPENSATION", 1);
    draw_ev_content(st);
    fill_rect(28, 424, 741, 1, 0xFF1D2229u);
    draw_text_center(400, 444, "SLIDE SCALE  Adjust        TAP SIDES  -/+ 1/3 EV", 1, 0xFF545E68u);
}

static void draw_fn_tile(const CamState *st, int i) {
    int mi = (st->meter_val >= 0 && st->meter_val < 3) ? st->meter_val : 0;
    int wi = (st->wb_val >= 0 && st->wb_val < 8) ? st->wb_val : 0;
    int qi = (st->quality_val >= 0 && st->quality_val < 7) ? st->quality_val : 1;
    int pi = (st->peaking_val >= 0 && st->peaking_val < 4) ? st->peaking_val : 0;
    int gi = (st->grid_val >= 0 && st->grid_val < 4) ? st->grid_val : 0;

    const char *titles[6] = {"METERING", "WHITE BAL", "QUALITY", "PEAKING", "GRID LINE", "M-LENS REL"};
    const char *vals[6] = {
        METER_NAMES[mi], WB_NAMES[wi], QUALITY_NAMES[qi],
        PEAK_NAMES[pi], GRID_NAMES[gi], st->nolens_val ? "ON" : "OFF"
    };

    int col = i % 3, row = i / 3;
    int x = 36 + col * 246;
    int y = 78 + row * 150;
    int hi = (i == 5 && st->nolens_val);
    fill_round_rect(x, y, 232, 134, 10, hi ? C_SLATE : C_TILE_BG, hi ? C_RED : C_TILE_EDGE, hi ? 2 : 1);
    draw_text_center(x + 116, y + 32, titles[i], 2, C_GRAY);
    draw_text_center(x + 116, y + 74, vals[i], 3, C_WHITE);
}

static int ev_unconfirmed;

static void render_fn_screen(const CamState *st) {
    fill_rect(0, 0, LW, LH, C_BLACK);
    draw_top_header(st, "USER PROFILE & FN", 1);
    int ei = st->ev_val >= 0 && st->ev_val <= 18 ? st->ev_val : 9;
    draw_text(38, 56, "EV", 1, C_GRAY);
    draw_text(74, 54, (st->mode_val == 3 || st->mode_val == 9) ? "LOCKED" : EV_NAMES[ei],
              2, ei == 9 ? C_WHITE : C_RED);
    if (ev_unconfirmed) draw_text(180, 56, "EV NOT CONFIRMED", 1, C_AMBER);
    for (int i = 0; i < 6; i++) draw_fn_tile(st, i);

    fill_round_rect(36, 396, 174, 58, 10, C_TILE_BG, C_TILE_EDGE, 1);
    draw_text_center_v(123, 425, "PLAYBACK", 2, C_WHITE);
    fill_round_rect(220, 396, 174, 58, 10, C_TILE_BG, C_RED, 2);
    draw_text_center_v(307, 425, "SHOT", 2, C_WHITE);
    fill_round_rect(404, 396, 174, 58, 10, C_TILE_BG, C_TILE_EDGE, 1);
    draw_text_center_v(491, 425, "SAMSUNG MENU", 1, C_WHITE);
    fill_round_rect(588, 396, 176, 58, 10, C_TILE_BG, C_TILE_EDGE, 1);
    draw_text_center_v(676, 425, "SAMSUNG FN", 1, C_WHITE);
}

/* Partial-update helper: redraw ONLY bottom ESP32 uptime telemetry banner on PAGE_WIFI */
static void draw_wifi_uptime_banner(void) {
    fill_rect(36, 388, 728, 68, C_BLACK);
    uint32_t up_s  = gps_live_esp_uptime_sec();
    uint32_t slp_s = gps_live_esp_sleep_sec();
    uint32_t act_s = (up_s >= slp_s) ? (up_s - slp_s) : 0u;
    int has_up = (g_esp_up_valid || up_s > 0u);
    char s_up[24], s_act[24], s_slp[24];
    if (has_up) {
        gps_fmt_hms(up_s, s_up, sizeof(s_up));
        gps_fmt_hms(act_s, s_act, sizeof(s_act));
        gps_fmt_hms(slp_s, s_slp, sizeof(s_slp));
    }
    if (g_gps.sleeping) {
        fill_round_rect(36, 388, 728, 68, 10, 0xFF14181Fu, C_AMBER, 2);
        fill_circle(64, has_up ? 409 : 422, 6, C_AMBER);
        draw_text_center_v(412, has_up ? 409 : 422, "ESP32 SLEEPING  -  TURN 8421 SHUTTER DIAL TO WAKE", 2, C_WHITE);
        if (has_up) {
            char uline[80];
            str_copy(uline, "UPTIME ", sizeof(uline));
            str_cat(uline, s_up, sizeof(uline));
            str_cat(uline, "   (ACTIVE ", sizeof(uline));
            str_cat(uline, s_act, sizeof(uline));
            str_cat(uline, "  /  SLEEP ", sizeof(uline));
            str_cat(uline, s_slp, sizeof(uline));
            str_cat(uline, ")", sizeof(uline));
            draw_text_center_v(400, 437, uline, 1, C_AMBER);
        }
    } else if (has_up) {
        fill_round_rect(36, 388, 728, 68, 10, 0xFF0C0F14u, 0xFF28323Eu, 1);
        fill_circle(60, 422, 4, g_gps.link ? C_GREEN : C_GRAY);
        draw_text_center_v(130, 422, "ESP32 UPTIME", 1, C_DIM);
        draw_text(196, 412, s_up, 2, C_WHITE);
        char detail[64];
        str_copy(detail, "ACTIVE ", sizeof(detail));
        str_cat(detail, s_act, sizeof(detail));
        str_cat(detail, "   |   SLEEP ", sizeof(detail));
        str_cat(detail, s_slp, sizeof(detail));
        draw_text_right(742, 416, detail, 1, C_GRAY);
    } else {
        fill_round_rect(36, 388, 728, 68, 10, 0xFF0C0F14u, 0xFF232A33u, 1);
        draw_text_center_v(400, 422, "ESP32 UPTIME  --:--:--   (WAITING FOR SYNC)", 1, C_GRAY);
    }
}

static void render_wifi_screen(const CamState *st) {
    fill_rect(0, 0, LW, LH, C_BLACK);
    draw_top_header(st, "LEICA FOTOS / MULTINX", 1);

    int ready = (st->wifi_on > 0);
    int failed = (st->wifi_on < 0);
    uint32_t st_col = ready ? C_GREEN : (failed ? C_RED : C_AMBER);
    const char *st_badge = ready ? "READY" : (failed ? "FAILED" : "STARTING");

    /* 1. MultiNX Hotspot + Live ESP32 Telemetry Card (x=36..764, y=64..264) */
    fill_round_rect(36, 64, 728, 200, 12, C_SLATE, C_SLATE, 0);
    draw_wifi_arcs(108, 152, 11, 20, 29, 42, ready ? C_WHITE : C_DIM);
    if (!ready) draw_line_aa(126, 118, 90, 154, 20, C_RED);

    draw_text(176, 86, "MultiNX Wi-Fi Hotspot", 3, C_WHITE);
    draw_text(176, 126, "SSID:  NX2000-ESP32     PASS: NxEsp32-783264", 2, C_GRAY);
    draw_text(176, 158, "IP:    192.168.0.1      (Telnet :23 / HTTP :80)", 2, C_GRAY);

    char esp_line[64], nb[12];
    uint32_t esp_col = C_DIM;
    if (g_gps.sleeping) {
        str_copy(esp_line, "ESP32: SLEEPING  -  Turn 8421 dial to wake", sizeof(esp_line));
        esp_col = C_AMBER;
    } else if (g_gps.link || g_gps.rx_cnt > 0) {
        if (g_gps.fix) {
            str_copy(esp_line, "ESP32: CONNECTED  -  GPS ", sizeof(esp_line));
            int_to_str(g_gps.gps_used, nb); str_cat(esp_line, nb, sizeof(esp_line));
            str_cat(esp_line, "  /  BDS ", sizeof(esp_line));
            int_to_str(g_gps.bd_used, nb); str_cat(esp_line, nb, sizeof(esp_line));
            esp_col = C_GREEN;
        } else {
            str_copy(esp_line, "ESP32: SEARCHING  -  GPS ", sizeof(esp_line));
            int_to_str(g_gps.gps_vis, nb); str_cat(esp_line, nb, sizeof(esp_line));
            str_cat(esp_line, "  /  BDS ", sizeof(esp_line));
            int_to_str(g_gps.bd_vis, nb); str_cat(esp_line, nb, sizeof(esp_line));
            esp_col = C_WHITE;
        }
    } else if (ready) {
        str_copy(esp_line, "ESP32: WAITING FOR DIAL / GPS LINK...", sizeof(esp_line));
        esp_col = C_GRAY;
    } else {
        str_copy(esp_line, failed ? "STATUS: Startup failed (see M11-WIFI.TXT)" :
                                    "STATUS: Starting NX2000-ESP32 hotspot...", sizeof(esp_line));
        esp_col = st_col;
    }
    fill_rect(176, 198, 552, 1, 0xFF3E4C58u);
    draw_text(176, 214, esp_line, 2, esp_col);

    fill_round_rect(606, 82, 130, 36, 8, C_TILE_BG, st_col, 2);
    draw_text_center_v(671, 100, st_badge, 2, st_col);

    /* 2. Action Strip: [ LEICA FOTOS ] | [ GPS MAP ] | [ SLEEP ESP32 ] (x=36..764, y=280..372, 3x234 + 2x13) */
    fill_round_rect(36, 280, 234, 92, 10, C_TILE_BG, ready ? C_RED : C_TILE_EDGE, ready ? 2 : 1);
    fill_circle(80, 312, 9, C_RED);
    draw_text_center_v(80, 312, "L", 1, C_WHITE);
    draw_text(98, 304, "LEICA FOTOS", 2, C_WHITE);
    draw_text_center(153, 340, "Send Photos  -  QR", 1, C_GRAY);

    char gps_sub[32];
    if (g_gps.fix && !g_gps.sleeping) {
        char la[16], lo[16];
        gps_fmt_coord(g_gps.lat_e5, 'N', 'S', la, sizeof(la));
        gps_fmt_coord(g_gps.lon_e5, 'E', 'W', lo, sizeof(lo));
        str_copy(gps_sub, la, sizeof(gps_sub));
        str_cat(gps_sub, " ", sizeof(gps_sub));
        str_cat(gps_sub, lo, sizeof(gps_sub));
    } else if (g_gps.sleeping) {
        str_copy(gps_sub, "GPS standby", sizeof(gps_sub));
    } else if (g_gps.link || g_gps.rx_cnt > 0) {
        int_to_str(g_gps.vis_sats, nb);
        str_copy(gps_sub, nb, sizeof(gps_sub));
        str_cat(gps_sub, " visible sats", sizeof(gps_sub));
    } else {
        str_copy(gps_sub, "Offline Map & Sats", sizeof(gps_sub));
    }
    int gps_live_fix = (g_gps.fix && !g_gps.sleeping);
    fill_round_rect(283, 280, 234, 92, 10, C_TILE_BG, gps_live_fix ? C_GREEN : C_TILE_EDGE, 1);
    draw_text_center(400, 304, "GPS MAP", 2, C_WHITE);
    draw_text_center(400, 340, gps_sub, 1, gps_live_fix ? C_GREEN : C_GRAY);

    uint32_t sl_edge = g_gps.sleeping ? C_AMBER : C_TILE_EDGE;
    fill_round_rect(530, 280, 234, 92, 10, g_gps.sleeping ? 0xFF14181Fu : C_TILE_BG, sl_edge, g_gps.sleeping ? 2 : 1);
    draw_text_center(647, 304, g_gps.sleeping ? "ESP32 SLEEPING" : "SLEEP ESP32", 2,
                     g_gps.sleeping ? C_AMBER : C_WHITE);
    draw_text_center(647, 340,
                     g_gps.sleeping ? "Turn dial to wake" : "Low-power standby",
                     1, g_gps.sleeping ? C_WHITE : C_GRAY);

    /* 3. Bottom ESP32 Uptime & Sleep Telemetry Banner (x=36..764, y=388..456) */
    draw_wifi_uptime_banner();
}

static void draw_menu_row(const CamState *st, int menu_page, int r, int sel) {
    int mi = (st->meter_val >= 0 && st->meter_val < 3) ? st->meter_val : 0;
    int wi = (st->wb_val >= 0 && st->wb_val < 8) ? st->wb_val : 0;
    int qi = (st->quality_val >= 0 && st->quality_val < 7) ? st->quality_val : 1;
    int di = (st->drive_val >= 0 && st->drive_val < 5) ? st->drive_val : 0;
    int pi = (st->peaking_val >= 0 && st->peaking_val < 4) ? st->peaking_val : 0;
    int gi = (st->grid_val >= 0 && st->grid_val < 4) ? st->grid_val : 0;
    int ei = (st->ev_val >= 0 && st->ev_val <= 18) ? st->ev_val : 9;
    int si = (st->effect_val >= 0 && st->effect_val < 9) ? st->effect_val : 0;
    int vi = (st->qview_val >= 0 && st->qview_val < 4) ? st->qview_val : 0;
    int psi = (st->dis_pwrsave || st->powersave_val <= 0) ? 0 :
              ((st->powersave_val < 6) ? st->powersave_val : 5);
    int ai = (st->sound_val >= 0 && st->sound_val < 4) ? st->sound_val : 2;

    char miso_str[20] = "ISO ";
    str_cat(miso_str, miso_stored_str(st), sizeof(miso_str));
    char isorng_str[20] = "ISO ";
    str_cat(isorng_str, auto_iso_max_str(st), sizeof(isorng_str));

    const char *labels0[6] = {
        "Drive Mode", "Exposure Metering",
        "M-ISO", "ISO Range (Max Auto)",
        "Exposure Compensation", "White Balance"
    };
    const char *vals0[6] = {
        DRIVE_NAMES[di], METER_NAMES[mi],
        miso_str, isorng_str,
        EV_NAMES[ei], WB_NAMES[wi]
    };

    const char *labels1[6] = {
        "File Quality", "Picture Style", "Color Space",
        "Focus Peaking", "Grid Lines", "No-Lens Release (M-Mount)"
    };
    const char *vals1[6] = {
        QUALITY_NAMES[qi], STYLE_NAMES[si], st->cspace_val ? "AdobeRGB" : "sRGB",
        PEAK_NAMES[pi], GRID_NAMES[gi], st->nolens_val ? "On" : "Off"
    };

    const char *labels2[6] = {
        "AF Assist Lamp", "Quick Review (Q-View)", "Auto Power Off",
        "Shutter / Beep Volume", "Samsung Native Menu", "Power Off Camera"
    };
    const char *vals2[6] = {
        st->aflamp_val ? "On" : "Off", QVIEW_NAMES[vi], PWRSAVE_NAMES[psi],
        SOUND_NAMES[ai], "Open", "Off"
    };

    const char *lbl = (menu_page == 0) ? labels0[r] : (menu_page == 1 ? labels1[r] : labels2[r]);
    const char *val = (menu_page == 0) ? vals0[r]   : (menu_page == 1 ? vals1[r]   : vals2[r]);
    int y = 58 + r * 68;
    fill_rect(32, y, 736, 65, sel ? 0xFF101317u : C_BLACK);
    draw_text(44, y + 23, lbl, 2, C_WHITE);
    draw_text_right(734, y + 23, val, 2, (menu_page == 1 && r == 5 && st->nolens_val) ? C_AMBER : C_WHITE);
    draw_text(746, y + 23, ">", 2, sel ? C_RED : C_GRAY);
    fill_rect(32, y + 63, 736, sel ? 2 : 1, sel ? C_RED : C_HAIRLINE);
}

static void render_menu_screen(const CamState *st, int menu_page, int active_row) {
    fill_rect(0, 0, LW, LH, C_BLACK);
    draw_top_header(st, "MAIN MENU", 1);

    for (int p = 0; p < 3; p++) {
        int x = 486 + p * 44;
        int act = (menu_page == p);
        if (act) fill_circle(x + 14, 24, 13, C_WHITE);
        const char *pn = (p == 0) ? "1" : (p == 1 ? "2" : "3");
        draw_text_center_v(x + 14, 24, pn, 2, act ? C_BLACK : C_GRAY);
    }

    for (int r = 0; r < 6; r++) draw_menu_row(st, menu_page, r, r == active_row);
}

static void render_page(int page, int menu_page, const CamState *st, int active_row) {
    if (page == PAGE_SHUTTER) render_shutter_screen(st);
    else if (page == PAGE_LENS) render_lens_screen(st);
    else if (page == PAGE_EV) render_ev_screen(st);
    else if (page == PAGE_FN) render_fn_screen(st);
    else if (page == PAGE_MENU) render_menu_screen(st, menu_page, active_row);
    else if (page == PAGE_WIFI) render_wifi_screen(st);
    else if (page == PAGE_LIST) render_list_screen(st);
    else if (page == PAGE_FILM) render_film_screen(st);
    else if (page == PAGE_ROLL) render_roll_screen(st);
    else if (page == PAGE_DARKROOM) render_darkroom_screen(st);
    else if (page == PAGE_PRINTS) render_prints_screen(st);
    else if (page == PAGE_ROLL_VIEW) render_roll_view_screen(st);
    else if (page == PAGE_FILM_SET) render_film_settings_screen(st);
    else if (page == PAGE_GPS) render_gps_screen(st);
    else if (page == PAGE_FOTOS) render_fotos_screen(st);
    else render_status_screen(st);

    if (page != PAGE_WIFI && page != PAGE_GPS && page != PAGE_FOTOS && g_esp_sleep_toast) {
        draw_esp_sleep_toast();
    }
}

/* ---- Authentic Leica M11-P Full-Width Top Bar (800x38) + Bottom Bar (800x44), Zero Left Rail ---- */
enum { PARAM_EV, PARAM_ISO, PARAM_SHUTTER, PARAM_FNO, PARAM_MODE_S, PARAM_MODE_P, PARAM_MODE_M };

static void draw_lv_meter_icon(int cx, int cy, int mi, uint32_t col) {
    fill_round_rect(cx - 15, cy - 9, 30, 18, 4, C_LV_SCRIM, col, 2);
    if (mi == 0) {
        stroke_circle(cx, cy, 5, 2, col);
        fill_rect(cx - 3, cy - 7, 7, 3, C_LV_SCRIM);
        fill_rect(cx - 3, cy + 5, 7, 3, C_LV_SCRIM);
        fill_circle(cx, cy, 2, col);
    } else if (mi == 1) {
        stroke_circle(cx, cy, 5, 2, col);
        fill_rect(cx - 3, cy - 7, 7, 3, C_LV_SCRIM);
        fill_rect(cx - 3, cy + 5, 7, 3, C_LV_SCRIM);
    } else {
        stroke_circle(cx, cy, 4, 2, col);
        fill_circle(cx, cy, 2, col);
    }
}

static void draw_lv_drive_icon(int cx, int cy, int di, uint32_t col) {
    if (di == 0) {
        fill_round_rect(cx - 12, cy - 8, 24, 16, 2, C_LV_SCRIM, col, 2);
    } else if (di == 1 || di == 2) {
        fill_round_rect(cx - 8, cy - 10, 20, 14, 2, C_LV_SCRIM, C_GRAY, 2);
        fill_round_rect(cx - 13, cy - 5, 20, 14, 2, C_LV_SCRIM, col, 2);
    } else {
        stroke_circle(cx - 5, cy + 1, 7, 2, col);
        fill_rect(cx - 7, cy - 8, 4, 2, col);
        draw_line_aa(cx - 5, cy + 1, cx - 1, cy - 3, 14, col);
        draw_text(cx + 5, cy - 5, di == 3 ? "2" : "10", 1, col);
    }
}

static void render_liveview_bars(const CamState *st) {
    /* 1. Full-width 38px Translucent Top Bar (x=0..799, y=0..37) matching Leica M11-P LiveView */
    fill_rect(0, 0, LW, LV_TOP_H, C_LV_SCRIM);

    int wi = (st->wb_val >= 0 && st->wb_val < 8) ? st->wb_val : 0;
    draw_text_center_v(44, 15, WB_SHORT[wi], 2, C_WHITE);
    fill_rect(24, 25, 40, 2, C_WHITE);

    int qi = (st->quality_val >= 0 && st->quality_val < 7) ? st->quality_val : 3;
    const char *qlbl = (qi >= 3) ? "L-DNG" : (qi == 0 ? "L-JPG" : (qi == 1 ? "M-JPG" : "S-JPG"));
    fill_round_rect(126, 8, 52, 22, 3, C_LV_SCRIM, C_WHITE, 2);
    fill_rect(128, 25, 48, 4, C_WHITE);
    draw_text_center_v(152, 17, qlbl, 1, C_WHITE);

    int mi = (st->meter_val >= 0 && st->meter_val < 3) ? st->meter_val : 0;
    draw_lv_meter_icon(214, 19, mi, C_WHITE);

    int di = (st->drive_val >= 0 && st->drive_val < 5) ? st->drive_val : 0;
    draw_lv_drive_icon(266, 19, di, C_WHITE);

    if (st->wifi_on > 0) {
        draw_wifi_arcs(318, 25, 4, 8, 12, 24, C_WHITE);
    }
    if (st->peaking_val > 0) {
        fill_round_rect(348, 10, 48, 18, 3, C_LV_SCRIM, C_RED, 1);
        draw_text_center_v(372, 19, "PEAK", 1, C_WHITE);
    }

    /* Right cluster: Manual Lens Profile readout (e.g. '1.4 / 28mm' matching Leica M11-P photo) + battery */
    char lens_lbl[24];
    lens_lbl[0] = 0;
    if (g_lens_ap[0] && g_lens_focal[0]) {
        str_copy(lens_lbl, g_lens_ap, sizeof(lens_lbl));
        str_cat(lens_lbl, " / ", sizeof(lens_lbl));
        str_cat(lens_lbl, g_lens_focal, sizeof(lens_lbl));
        str_cat(lens_lbl, "mm", sizeof(lens_lbl));
    } else if (g_lens_focal[0]) {
        str_copy(lens_lbl, g_lens_focal, sizeof(lens_lbl));
        str_cat(lens_lbl, "mm", sizeof(lens_lbl));
    } else if (g_lens_ap[0]) {
        str_copy(lens_lbl, "f/", sizeof(lens_lbl));
        str_cat(lens_lbl, g_lens_ap, sizeof(lens_lbl));
    } else {
        str_copy(lens_lbl, "Uncoded", sizeof(lens_lbl));
    }
    draw_text_right(716, 10, lens_lbl, 3, C_WHITE);
    int bx = 732, by_t = 9;
    fill_round_rect(bx, by_t, 38, 20, 3, C_LV_SCRIM, C_WHITE, 2);
    fill_rect(bx + 38, by_t + 5, 4, 10, C_WHITE);
    int lvl = st->bat_level < 0 ? 4 : (st->bat_level > 4 ? 4 : st->bat_level);
    int bw = (30 * lvl) / 4;
    if (bw > 0) fill_rect(bx + 4, by_t + 4, bw, 12, lvl > 1 ? C_WHITE : C_RED);

    /* 2. Full-width 44px Translucent Bottom Bar (x=0..799, y=436..479) matching Leica M11-P LiveView.
     * In M mode, center slot x=323..476 is unmapped so Samsung's 60fps native Leica EV meter shines through! */
    int by = LH - LV_BOT_H;
    int is_m_mode = (st->mode_val == 3 || st->mode_val == 9);
    if (is_m_mode) {
        fill_rect(0, by, 323, LV_BOT_H, C_LV_SCRIM);
        fill_rect(323, by, 154, LV_BOT_H, 0x00000000u);
        fill_rect(477, by, 323, LV_BOT_H, C_LV_SCRIM);
    } else {
        fill_rect(0, by, LW, LV_BOT_H, C_LV_SCRIM);
    }

    /* Mode letter (P / S / M) */
    draw_text_center_v(44, by + 22, mode_letter(st), 3, C_WHITE);

    /* Stacked ISO/MAX + AUTO or Manual ISO value (tap to toggle Auto/Manual in-place) */
    const char *iso_val_s = status_iso_value(st);
    if (is_auto_iso(st)) {
        draw_text_right(148, by + 7, "ISO", 1, C_GRAY);
        draw_text_right(148, by + 22, auto_iso_max_str(st), 1, C_DIM);
    } else {
        draw_text_right(148, by + 16, "ISO", 2, C_GRAY);
    }
    draw_text(156, by + 13, iso_val_s, 3, C_WHITE);

    /* Centered EV Scale: P/S draws draggable EVC scale in wid_bot_m (x=323..476);
     * M mode leaves x=323..476 open for Samsung's seamless 60fps hardware Leica EV meter! */
    if (!is_m_mode) {
        int ev_idx = effective_meter_ev_idx(st);
        int ev_steps = ev_idx - 9;
        int mcx = 400;
        int step_px = 7;
        for (int s = -9; s <= 9; s++) {
            int tx = mcx + s * step_px;
            int maj = (s == -9 || s == -6 || s == -3 || s == 0 || s == 3 || s == 6 || s == 9);
            int is_ev = (s == ev_steps);
            int th = (s == 0) ? 13 : (maj ? 10 : 6);
            int tw = (s == 0) ? 3 : 2;
            uint32_t top_col = (s == 0) ? C_AMBER : 0xFFD0D6DCu;
            fill_rect(tx - (tw >> 1), by + 16 - th, tw, th, top_col);

            int bh = is_ev ? 7 : 5;
            int bwt = is_ev ? 3 : 2;
            uint32_t bot_col = is_ev ? C_RED : 0xFFA8B0B8u;
            fill_rect(tx - (bwt >> 1), by + 18, bwt, bh, bot_col);
        }
        const char *lv_ev_lbls[7] = {"-3", "-2", "-1", "0", "+1", "+2", "+3"};
        for (int i = 0; i < 7; i++) {
            int lx = mcx + (i - 3) * 3 * step_px;
            draw_text_center(lx, by + 29, lv_ev_lbls[i], 1, (i == 3) ? C_WHITE : C_GRAY);
        }
    }

    /* Shutter speed (e.g. 1/1000s) - tap to open PAGE_SHUTTER */
    const char *ss_raw = SHUTTER_NAMES[lookup_shutter_idx(effective_ss(st))];
    char ss_disp[16];
    str_copy(ss_disp, ss_raw, sizeof(ss_disp));
    int sslen = str_len(ss_disp);
    if (sslen > 0 && ss_disp[sslen - 1] != 's' && ss_disp[0] != 'B') {
        str_cat(ss_disp, "s", sizeof(ss_disp));
    }
    draw_text_center_v(606, by + 22, ss_disp, 3, C_WHITE);
    if (shutter_is_manual(st)) {
        fill_rect(570, by + 37, 72, 2, C_RED);
    }

    /* Remaining shots (right-aligned, e.g. 711) */
    char rem_s[16];
    if (st->remain_shots == 0) {
        str_copy(rem_s, "--", sizeof(rem_s));
    } else if (st->remain_shots >= 10000u) {
        int_to_str((int)udiv32(st->remain_shots, 1000u, NULL), rem_s);
        str_cat(rem_s, "k", sizeof(rem_s));
    } else {
        int_to_str((int)st->remain_shots, rem_s);
    }
    draw_text_right(776, by + 13, rem_s, 3, C_WHITE);
}

/* ---- X11 Wire Protocol Client ---- */
typedef struct {
    int fd;
    uint32_t root;
    uint32_t visual;
    uint8_t depth;
    uint8_t min_kc;
    uint8_t max_kc;
    uint8_t kc_pb;
    uint8_t kc_home[16];
    uint8_t kc_home_cnt;
    uint8_t kc_rec[8];
    uint8_t kc_rec_cnt;
    uint32_t wid;
    uint32_t wid_top;
    uint32_t wid_bot;
    uint32_t wid_bot_m;
    uint32_t wid_bot_r;
    int bot_m_mapped;
    uint32_t pix;
    uint32_t gc;
    uint8_t shm_major;
    uint32_t shmseg;
    uint32_t *shm_ptr;
} X11Conn;

static void x11_add_home_kc(X11Conn *x, uint8_t kc) {
    if (kc < x->min_kc || kc > x->max_kc) return;
    /* Never grab Playback(171->179), S1(125), S2(126), Power(116), REC(212->220), or Jog(177..179) as HOME */
    if (kc == x->kc_pb || kc == (uint8_t)(NX_PLAYBACK + X11_EVDEV_OFFSET) ||
        kc == (uint8_t)(125u + X11_EVDEV_OFFSET) || kc == (uint8_t)(126u + X11_EVDEV_OFFSET) ||
        kc == (uint8_t)(116u + X11_EVDEV_OFFSET) || kc == (uint8_t)(NX_REC + X11_EVDEV_OFFSET) ||
        kc == (uint8_t)(177u + X11_EVDEV_OFFSET) || kc == (uint8_t)(178u + X11_EVDEV_OFFSET) ||
        kc == (uint8_t)(179u + X11_EVDEV_OFFSET)) return;
    for (int i = 0; i < x->kc_home_cnt; i++) {
        if (x->kc_home[i] == kc) return;
    }
    if (x->kc_home_cnt < 16) x->kc_home[x->kc_home_cnt++] = kc;
}

static int x11_is_home_kc(const X11Conn *x, uint8_t kc) {
    for (int i = 0; i < x->kc_home_cnt; i++) {
        if (x->kc_home[i] == kc) return 1;
    }
    return 0;
}

static int x11_is_home_evcode(const X11Conn *x, uint16_t code) {
    if (code == NX_HOME || code == 102u || code == 139u || code == 172u) return 1;
    for (int i = 0; i < x->kc_home_cnt; i++) {
        if (x->kc_home[i] >= X11_EVDEV_OFFSET && code == (uint16_t)(x->kc_home[i] - X11_EVDEV_OFFSET))
            return 1;
    }
    return 0;
}

static void x11_add_rec_kc(X11Conn *x, uint8_t kc) {
    if (kc < x->min_kc || kc > x->max_kc) return;
    /* Never collide with Playback, HOME, S1, S2, Power, or Jog */
    if (kc == x->kc_pb || kc == (uint8_t)(NX_PLAYBACK + X11_EVDEV_OFFSET) ||
        kc == (uint8_t)(NX_HOME + X11_EVDEV_OFFSET) || x11_is_home_kc(x, kc) ||
        kc == (uint8_t)(125u + X11_EVDEV_OFFSET) || kc == (uint8_t)(126u + X11_EVDEV_OFFSET) ||
        kc == (uint8_t)(116u + X11_EVDEV_OFFSET) ||
        kc == (uint8_t)(177u + X11_EVDEV_OFFSET) || kc == (uint8_t)(178u + X11_EVDEV_OFFSET) ||
        kc == (uint8_t)(179u + X11_EVDEV_OFFSET)) return;
    for (int i = 0; i < x->kc_rec_cnt; i++) {
        if (x->kc_rec[i] == kc) return;
    }
    if (x->kc_rec_cnt < 8) x->kc_rec[x->kc_rec_cnt++] = kc;
}

static int x11_is_rec_kc(const X11Conn *x, uint8_t kc) {
    for (int i = 0; i < x->kc_rec_cnt; i++) {
        if (x->kc_rec[i] == kc) return 1;
    }
    return 0;
}

static int x11_is_rec_evcode(const X11Conn *x, uint16_t code) {
    if (code == NX_REC) return 1;
    for (int i = 0; i < x->kc_rec_cnt; i++) {
        if (x->kc_rec[i] >= X11_EVDEV_OFFSET && code == (uint16_t)(x->kc_rec[i] - X11_EVDEV_OFFSET))
            return 1;
    }
    return 0;
}

static void x11_grab_kc_one(X11Conn *x, uint8_t kc, int grab) {
    if (grab) {
        uint8_t req[16];
        memset(req, 0, sizeof(req));
        req[0] = 33u; /* GrabKey */
        req[1] = 0u;  /* owner-events = False */
        req[2] = 4u;  /* length = 4 words */
        *(uint32_t *)(req + 4) = x->root;
        *(uint16_t *)(req + 8) = 0x8000u; /* AnyModifier */
        req[10] = kc;
        req[11] = 1u; /* pointer-mode = Asynchronous */
        req[12] = 1u; /* keyboard-mode = Asynchronous */
        write_all(x->fd, req, sizeof(req));
    } else {
        uint8_t req[12];
        memset(req, 0, sizeof(req));
        req[0] = 34u; /* UngrabKey */
        req[1] = kc;
        req[2] = 3u;  /* length = 3 words */
        *(uint32_t *)(req + 4) = x->root;
        *(uint16_t *)(req + 8) = 0x8000u; /* AnyModifier */
        write_all(x->fd, req, sizeof(req));
    }
}

static int g_ev1_fd = -1;
static int g_ev1_grabbed = 0;

/* Kernel-level EVIOCGRAB (0x40044590) ONLY on d4keys-polled (event1: PLAY/REC/HOME).
 * Never touches event0 (S1/S2 shutter, POWER, JOG) or event2 (touchscreen). */
static void ev1_set_grab(int grab) {
    if (g_ev1_fd < 0) { g_ev1_grabbed = 0; return; }
    if (grab) {
        if (sc3(SYS_IOCTL, (long)g_ev1_fd, (long)0x40044590u, 1) == 0) g_ev1_grabbed = 1;
    } else {
        sc3(SYS_IOCTL, (long)g_ev1_fd, (long)0x40044590u, 0);
        g_ev1_grabbed = 0;
    }
}

static void x11_grab_home_keys(X11Conn *x, int grab) {
    if (grab) {
        ev1_set_grab(1);
        if (g_ev1_grabbed) return; /* Kernel owns event1 cleanly; no X11 GrabKey needed! */
        if (x->kc_pb) x11_grab_kc_one(x, x->kc_pb, 1);
        for (int i = 0; i < x->kc_home_cnt; i++) x11_grab_kc_one(x, x->kc_home[i], 1);
        for (int i = 0; i < x->kc_rec_cnt; i++) x11_grab_kc_one(x, x->kc_rec[i], 1);
    } else {
        ev1_set_grab(0);
        if (x->kc_pb) x11_grab_kc_one(x, x->kc_pb, 0);
        for (int i = 0; i < x->kc_home_cnt; i++) x11_grab_kc_one(x, x->kc_home[i], 0);
        for (int i = 0; i < x->kc_rec_cnt; i++) x11_grab_kc_one(x, x->kc_rec[i], 0);
    }
}

static int x11_create_win(X11Conn *x, uint32_t wid, int px, int py, int pw, int ph, uint32_t bg_px) {
    uint32_t cw[11];
    cw[0] = (1u) | ((uint32_t)x->depth << 8) | (11u << 16);
    cw[1] = wid;
    cw[2] = x->root;
    cw[3] = ((uint32_t)(uint16_t)(int16_t)px) | ((uint32_t)(uint16_t)(int16_t)py << 16);
    cw[4] = (uint32_t)pw | ((uint32_t)ph << 16);
    cw[5] = (0u) | (1u << 16);
    cw[6] = x->visual;
    cw[7] = (1u << 1) | (1u << 9) | (1u << 11);
    cw[8] = bg_px;
    cw[9] = 1u;
    cw[10] = (1u << 2) | (1u << 15); /* ButtonPress, Exposure */
    cw[10] |= 1u << 3; /* ButtonRelease */
    if (wid == x->wid || wid == x->wid_bot || wid == x->wid_bot_m || wid == x->wid_bot_r)
        cw[10] |= 1u << 13; /* Button1Motion */
    if (wid == x->wid)
        cw[10] |= 1u << 16; /* VisibilityChangeMask: instant raise if di-camera-app surfaces during shot */
    return write_all(x->fd, cw, sizeof(cw));
}

static void x11_map(X11Conn *x, uint32_t wid) {
    uint32_t mw[2] = {8u | (2u << 16), wid};
    write_all(x->fd, mw, sizeof(mw));
}

static void x11_unmap(X11Conn *x, uint32_t wid) {
    uint32_t uw[2] = {10u | (2u << 16), wid};
    write_all(x->fd, uw, sizeof(uw));
}

static void x11_raise(X11Conn *x, uint32_t wid) {
    uint32_t cfg[4] = {12u | (4u << 16), wid, 0x40u, 0u};
    write_all(x->fd, cfg, sizeof(cfg));
}

static void x11_set_geom(X11Conn *x, uint32_t wid, int px, int py, int pw, int ph) {
    uint32_t cfg8[8] = {
        12u | (8u << 16), wid, 0x4Fu,
        (uint32_t)px, (uint32_t)py, (uint32_t)pw, (uint32_t)ph, 0u
    };
    write_all(x->fd, cfg8, sizeof(cfg8));
}

static void socket_timeout(long fd, long option, const void *timeout) {
#ifndef HOST_PREVIEW
    register long r7 __asm__("r7") = 294; /* setsockopt */
    register long r0 __asm__("r0") = fd;
    register long r1 __asm__("r1") = 1;
    register long r2 __asm__("r2") = option;
    register long r3 __asm__("r3") = (long)timeout;
    register long r4 __asm__("r4") = 8;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r1),"r"(r2),"r"(r3),"r"(r4),"r"(r7) : "memory");
#else
    (void)fd; (void)option; (void)timeout;
#endif
}

static int x11_open(uint8_t setup[4096]) {
    struct { uint16_t sun_family; char sun_path[108]; } addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    const char *p = "/tmp/.X11-unix/X0";
    for (int i = 0; p[i]; i++) addr.sun_path[i] = p[i];

    long fd = sc3(SYS_SOCKET, AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct { long sec, usec; } timeout = {2,0};
    /* ARM setsockopt uses five arguments. */
    socket_timeout(fd, 20, &timeout);
    socket_timeout(fd, 21, &timeout);
    if (sc3(SYS_CONNECT, fd, (long)&addr, 2 + str_len(p) + 1) < 0) {
        sc1(SYS_CLOSE, fd);
        return -1;
    }

    uint8_t req[12];
    memset(req, 0, sizeof(req));
    req[0] = 'l';
    req[2] = 11;
    if (write_all((int)fd, req, 12) < 0) { sc1(SYS_CLOSE, fd); return -1; }

    uint8_t hdr[8];
    if (read_all((int)fd, hdr, 8) < 0 || hdr[0] != 1) { sc1(SYS_CLOSE, fd); return -1; }
    uint16_t extra_words = *(uint16_t *)(hdr + 6);
    uint32_t extra_bytes = (uint32_t)extra_words * 4u;
    if (extra_bytes > 4096u || read_all((int)fd, setup, extra_bytes) < 0) {
        sc1(SYS_CLOSE, fd);
        return -1;
    }

    return (int)fd;
}

static int x11_connect(X11Conn *x) {
    uint8_t setup[4096];
    int fd = x11_open(setup);
    if (fd < 0) return -1;
    uint32_t id_base = *(uint32_t *)(setup + 4);
    uint16_t vlen = *(uint16_t *)(setup + 16);
    uint8_t nfmt = setup[21];
    uint32_t scr_off = 32u + ((vlen + 3u) & ~3u) + (uint32_t)nfmt * 8u;

    x->fd = (int)fd;
    x->root = *(uint32_t *)(setup + scr_off + 0);
    x->visual = *(uint32_t *)(setup + scr_off + 32);
    x->depth = setup[scr_off + 38];
    x->min_kc = setup[26];
    x->max_kc = setup[27];
    x->kc_pb = 0;
    x->kc_home_cnt = 0;
    x->kc_rec_cnt = 0;
    x->wid = id_base | 1u;
    x->gc = id_base | 2u;
    x->wid_top = id_base | 3u;
    x->wid_bot = id_base | 4u;
    x->pix = id_base | 5u;
    x->wid_bot_m = id_base | 6u;
    x->wid_bot_r = id_base | 7u;
    x->bot_m_mapped = 0;
    x->shm_major = 0;
    x->shmseg = id_base | 8u;
    x->shm_ptr = NULL;

    /* Query X11 keymap for the playback, physical HOME, and physical REC keys. */
    if (x->max_kc >= x->min_kc) {
        uint8_t cnt = (uint8_t)(x->max_kc - x->min_kc + 1u);
        uint8_t gkm[8] = {101u, 0u, 2u, 0u, x->min_kc, cnt, 0u, 0u};
        uint8_t kc_f3 = 0;
        uint8_t home_cands[8];
        int home_cand_cnt = 0;
        uint8_t rec_cands[8];
        int rec_cand_cnt = 0;
        if (write_all(x->fd, gkm, sizeof(gkm)) == 0) {
            uint8_t rep[32];
            if (read_all(x->fd, rep, 32) == 0 && rep[0] == 1) {
                uint8_t kpk = rep[1];
                uint32_t words = *(uint32_t *)(rep + 4);
                uint32_t cap = (uint32_t)(sizeof(strip_buf) / 4u);
                uint32_t rd = (words <= cap) ? words : cap;
                if (rd > 0 && read_all(x->fd, strip_buf, rd * 4u) == 0) {
                    uint32_t rem = words - rd;
                    while (rem > 0) {
                        uint32_t chunk = (rem > cap) ? cap : rem;
                        if (read_all(x->fd, strip_buf, chunk * 4u) < 0) break;
                        rem -= chunk;
                    }
                    for (uint32_t i = 0; i < (uint32_t)cnt; i++) {
                        for (uint32_t c = 0; c < (uint32_t)kpk; c++) {
                            uint32_t idx = i * (uint32_t)kpk + c;
                            if (idx >= rd) break;
                            uint32_t ks = strip_buf[idx];
                            if (ks == 0x1008FF81u && x->kc_pb == 0)
                                x->kc_pb = (uint8_t)(x->min_kc + i); /* XF86Tools = 179 = PLAYBACK (evdev 171 / 0xAB) */
                            else if (ks == 0xFFC0u && kc_f3 == 0)
                                kc_f3 = (uint8_t)(x->min_kc + i);
                            else if ((ks == 0xFF50u || ks == 0xFF67u || ks == 0x1008FF18u ||
                                      ks == 0x1008FF65u || ks == 0x1008FF1Au || ks == 0x1008FF26u) && home_cand_cnt < 8)
                                home_cands[home_cand_cnt++] = (uint8_t)(x->min_kc + i);
                            else if ((ks == 0x1008FF8Fu || ks == 0x1008FF1Cu || ks == 0x1008FF87u) && rec_cand_cnt < 8)
                                rec_cands[rec_cand_cnt++] = (uint8_t)(x->min_kc + i); /* XF86WebCam = 220 = REC (evdev 212 / 0xD4) */
                        }
                    }
                }
            }
        }
        if (x->kc_pb == 0) x->kc_pb = (uint8_t)(NX_PLAYBACK + X11_EVDEV_OFFSET);
        x11_add_home_kc(x, (uint8_t)(NX_HOME + X11_EVDEV_OFFSET)); /* Verified NX2000 physical HOME = evdev 217 (0xD9) -> X11 225 */
        for (int h = 0; h < home_cand_cnt; h++) x11_add_home_kc(x, home_cands[h]);
        x11_add_home_kc(x, (uint8_t)(102u + X11_EVDEV_OFFSET)); /* KEY_HOME */
        x11_add_home_kc(x, (uint8_t)(172u + X11_EVDEV_OFFSET)); /* KEY_HOMEPAGE */
        x11_add_rec_kc(x, (uint8_t)(NX_REC + X11_EVDEV_OFFSET)); /* Verified NX2000 physical REC = evdev 212 (0xD4) -> X11 220 */
        for (int r = 0; r < rec_cand_cnt; r++) x11_add_rec_kc(x, rec_cands[r]);
        log_hex("[m11] kc_pb=", x->kc_pb);
        log_hex("[m11] kc_home_cnt=", x->kc_home_cnt);
        log_hex("[m11] kc_rec_cnt=", x->kc_rec_cnt);
    }

    if (x11_create_win(x, x->wid, 0, 0, PANEL_WIDTH, PH, 0xFF070809u) < 0) return -1;
    if (x11_create_win(x, x->wid_top, LH - LV_TOP_H, 0, LV_TOP_H, LW, 0x00000000u) < 0) return -1;
    if (x11_create_win(x, x->wid_bot, 0, 0, LV_BOT_H, 323, 0x00000000u) < 0) return -1;
    if (x11_create_win(x, x->wid_bot_m, 0, 323, LV_BOT_H, 154, 0x00000000u) < 0) return -1;
    if (x11_create_win(x, x->wid_bot_r, 0, 477, LV_BOT_H, 323, 0x00000000u) < 0) return -1;

    /* CreatePixmap (opcode 53) for atomic flicker-free full-screen CopyArea */
    uint32_t cp[4] = {
        53u | ((uint32_t)x->depth << 8) | (4u << 16),
        x->pix, x->root,
        (uint32_t)PW | ((uint32_t)PH << 16)
    };
    if (write_all(x->fd, cp, sizeof(cp)) < 0) return -1;

    /* CreateGC (opcode 55) with graphics-exposures = False (bit 16) */
    uint32_t cg[5] = {55u | (5u << 16), x->gc, x->wid, (1u << 16), 0u};
    if (write_all(x->fd, cg, sizeof(cg)) < 0) return -1;

#if 0
    /* Disabled MIT-SHM on NX2000: attaching an IPC_RMID SysV SHM segment into DRIMe4 Xorg interferes
     * with NX2000 snapshot-hibernation shutdown & resume. The 128-row single-syscall XPutImage path
     * below + 8x8 L1-blocked rotate + MotionNotify coalescing delivers smooth UI with zero SHM risk. */
    {
        uint8_t qe[16] = { 98u, 0u, 4u, 0u, 7u, 0u, 0u, 0u, 'M','I','T','-','S','H','M', 0u };
        uint8_t rep[32];
        if (write_all(x->fd, qe, sizeof(qe)) == 0 && read_all(x->fd, rep, 32) == 0 &&
            rep[0] == 1u && rep[8] == 1u && rep[9] >= 128u) {
            uint8_t maj = rep[9];
            long shmid = sc3(SYS_SHMGET, 0, (long)(PW * PH * 4u), 0x200 | 0666);
            if (shmid >= 0) {
                long addr = sc3(SYS_SHMAT, shmid, 0, 0);
                if (addr != -1L && (uint32_t)addr < 0xFFFFF000u) {
                    uint32_t att[4] = {
                        (uint32_t)maj | (1u << 8) | (4u << 16),
                        x->shmseg,
                        (uint32_t)shmid,
                        1u /* read_only = True */
                    };
                    uint32_t gif = 43u | (1u << 16); /* GetInputFocus sync barrier */
                    int shm_ok = 0;
                    if (write_all(x->fd, att, sizeof(att)) == 0 && write_all(x->fd, &gif, sizeof(gif)) == 0) {
                        int err = 0;
                        for (int k = 0; k < 8; k++) {
                            if (read_all(x->fd, rep, 32) < 0) { err = 1; break; }
                            if (rep[0] == 0u) err = 1;
                            else if (rep[0] == 1u) { shm_ok = !err; break; }
                        }
                    }
                    sc3(SYS_SHMCTL, shmid, 0, 0); /* IPC_RMID: auto-free on exit */
                    if (shm_ok) {
                        x->shm_major = maj;
                        x->shm_ptr = (uint32_t *)addr;
                        log_msg("[m11] MIT-SHM zero-copy active\n");
                    } else {
                        sc1(SYS_SHMDT, addr);
                        log_msg("[m11] MIT-SHM rejected; using fast XPutImage\n");
                    }
                } else {
                    sc3(SYS_SHMCTL, shmid, 0, 0);
                }
            }
        }
    }
#endif

    x11_map(x, x->wid);
    return 0;
}

/* Partial rotated dirty-rectangle blit from canvas[ly..ly+lh-1][lx..lx+lw-1] into wid at local (dst_px, dst_py) */
static void x11_present_region(X11Conn *x, uint32_t position, uint32_t size) {
    uint32_t req[] = {62u | (7u << 16), x->pix, x->wid, x->gc, position, position, size};
    write_all(x->fd, req, sizeof(req));
}

/* 8x8 L1-cache-blocked 90-degree CCW rotate from landscape canvas[] to portrait buffer */
static void rotate_canvas_block(int lx_start, int ly_bot, int rows, int pw, uint32_t *dst_base, int dst_stride) {
    for (int dy0 = 0; dy0 < rows; dy0 += 8) {
        int dy_end = dy0 + 8;
        if (dy_end > rows) dy_end = rows;
        for (int dx0 = 0; dx0 < pw; dx0 += 8) {
            int dx_end = dx0 + 8;
            if (dx_end > pw) dx_end = pw;
            for (int dx = dx0; dx < dx_end; dx++) {
                const uint32_t *src = &canvas[ly_bot - dx][lx_start + dy0];
                uint32_t *dst = dst_base + dy0 * dst_stride + dx;
                int n = dy_end - dy0;
                for (int k = 0; k < n; k++) {
                    dst[k * dst_stride] = src[k];
                }
            }
        }
    }
}

static void x11_blit_canvas_region(X11Conn *x, uint32_t wid, int lx, int ly, int lw, int lh, int dst_px_off, int dst_py_off) {
    if (lx < 0) { lw += lx; lx = 0; }
    if (ly < 0) { lh += ly; ly = 0; }
    if (lx + lw > LW) lw = LW - lx;
    if (ly + lh > LH) lh = LH - ly;
    if (lw <= 0 || lh <= 0) return;

    int shm_x = LH - (ly + lh);
    int shm_y = lx;
    int px0 = shm_x - dst_px_off;
    int py0 = shm_y - dst_py_off;
    int pw = lh;
    int ph = lw;
    uint32_t dst_draw = (wid == x->wid) ? x->pix : wid;

    if (x->shm_ptr) {
        /* Zero-copy MIT-SHM: cache-blocked rotate straight into shared buffer + 40-byte ShmPutImage */
        rotate_canvas_block(lx, ly + lh - 1, ph, pw, x->shm_ptr + shm_y * PW + shm_x, PW);
        uint32_t req[10];
        req[0] = (uint32_t)x->shm_major | (3u << 8) | (10u << 16);
        req[1] = dst_draw;
        req[2] = x->gc;
        req[3] = (uint32_t)PW | ((uint32_t)PH << 16);
        req[4] = (uint32_t)shm_x | ((uint32_t)shm_y << 16);
        req[5] = (uint32_t)pw | ((uint32_t)ph << 16);
        req[6] = ((uint32_t)(uint16_t)(int16_t)px0) | ((uint32_t)(uint16_t)(int16_t)py0 << 16);
        req[7] = (uint32_t)x->depth | (2u << 8);
        req[8] = x->shmseg;
        req[9] = 0u;
        write_all(x->fd, req, sizeof(req));
    } else {
        /* Optimized fallback: 128-row single-syscall XPutImage + 8x8 cache-blocked rotate */
        uint32_t max_rows = udiv32(sizeof(strip_buf) / 4u, (uint32_t)pw, NULL);
        if (max_rows < 1u) max_rows = 1u;
        for (int sy = 0; sy < ph; sy += (int)max_rows) {
            int rows = (int)max_rows;
            if (sy + rows > ph) rows = ph - sy;
            rotate_canvas_block(lx + sy, ly + lh - 1, rows, pw, strip_buf, pw);
            uint32_t data_words = (uint32_t)(pw * rows);
            g_strip_pkt.hdr[0] = 72u | (2u << 8) | ((6u + data_words) << 16);
            g_strip_pkt.hdr[1] = dst_draw;
            g_strip_pkt.hdr[2] = x->gc;
            g_strip_pkt.hdr[3] = (uint32_t)pw | ((uint32_t)rows << 16);
            g_strip_pkt.hdr[4] = ((uint32_t)(uint16_t)(int16_t)px0) | ((uint32_t)(uint16_t)(int16_t)(py0 + sy) << 16);
            g_strip_pkt.hdr[5] = (uint32_t)x->depth << 8;
            write_all(x->fd, &g_strip_pkt, (6u + data_words) * 4u);
        }
    }
    if (wid == x->wid) {
        x11_present_region(x, (uint32_t)px0 | ((uint32_t)py0 << 16),
                           (uint32_t)pw | ((uint32_t)ph << 16));
    }
}

static void x11_update_ev(X11Conn *x, const CamState *st, int mode_changed) {
    draw_ev_content(st);
    if (mode_changed) {
        x11_blit_canvas_region(x, x->wid, 0, 49, LW, 355, 0, 0);
    } else {
        x11_blit_canvas_region(x, x->wid, 300, 102, 200, 62, 0, 0);
        x11_blit_canvas_region(x, x->wid, 16, 248, 768, 86, 0, 0);
    }
}

static void x11_blit_full(X11Conn *x) {
    /* Stream strips into offscreen Pixmap first, then single CopyArea to window -> zero rolling wipe */
    x11_blit_canvas_region(x, x->pix, 0, 0, LW, LH, 0, 0);
    x11_present_region(x, 0, PW | (PH << 16));
}

static void x11_copy_lv_top(X11Conn *x) {
    uint32_t ca[7] = {
        62u | (7u << 16),
        x->pix, x->wid_top, x->gc,
        (uint32_t)(LH - LV_TOP_H), 0u,
        (uint32_t)LV_TOP_H | ((uint32_t)LW << 16)
    };
    write_all(x->fd, ca, sizeof(ca));
}

static void x11_unmap_lv_bot(X11Conn *x) {
    x11_unmap(x, x->wid_bot);
    x11_unmap(x, x->wid_bot_m);
    x11_unmap(x, x->wid_bot_r);
    x->bot_m_mapped = 0;
}

static void x11_map_lv_bot(X11Conn *x, int is_m_mode) {
    x11_map(x, x->wid_bot);
    x11_map(x, x->wid_bot_r);
    x11_raise(x, x->wid_bot);
    x11_raise(x, x->wid_bot_r);
    if (is_m_mode) {
        x11_unmap(x, x->wid_bot_m);
        x->bot_m_mapped = 0;
    } else {
        x11_map(x, x->wid_bot_m);
        x11_raise(x, x->wid_bot_m);
        x->bot_m_mapped = 1;
    }
}

static void x11_copy_lv_bot(X11Conn *x) {
    uint32_t ca_l[7] = {
        62u | (7u << 16), x->pix, x->wid_bot, x->gc,
        0u, 0u, (uint32_t)LV_BOT_H | (323u << 16)
    };
    write_all(x->fd, ca_l, sizeof(ca_l));
    uint32_t ca_r[7] = {
        62u | (7u << 16), x->pix, x->wid_bot_r, x->gc,
        (477u << 16), 0u, (uint32_t)LV_BOT_H | (323u << 16)
    };
    write_all(x->fd, ca_r, sizeof(ca_r));
    if (x->bot_m_mapped) {
        uint32_t ca_m[7] = {
            62u | (7u << 16), x->pix, x->wid_bot_m, x->gc,
            (323u << 16), 0u, (uint32_t)LV_BOT_H | (154u << 16)
        };
        write_all(x->fd, ca_m, sizeof(ca_m));
    }
}

static void x11_stage_lv_top(X11Conn *x) {
    x11_blit_canvas_region(x, x->pix, 0, 0, LW, LV_TOP_H, 0, 0);
}

static void x11_stage_lv_bottom(X11Conn *x) {
    x11_blit_canvas_region(x, x->pix, 0, LH - LV_BOT_H, LW, LV_BOT_H, 0, 0);
}

static void x11_stage_lv_bars(X11Conn *x) {
    x11_stage_lv_top(x);
    x11_stage_lv_bottom(x);
}

static void x11_blit_lv_bars(X11Conn *x) {
    x11_stage_lv_bars(x);
    x11_copy_lv_top(x);
    x11_copy_lv_bot(x);
}

static void x11_blit_pill(X11Conn *x) {
    const int pw = 36, ph = 64;
    for (int py = 0; py < ph; py++) {
        for (int px = 0; px < pw; px++) {
            int lx = py;
            int ly = (pw - 1) - px;
            uint32_t col = C_BAR_BG;
            if (lx == 0 || lx == ph - 1 || ly == 0 || ly == pw - 1) col = C_RED;
            else {
                int dx = lx - 18, dy = ly - 18;
                if (dx * dx + dy * dy <= 7 * 7) col = C_RED;
            }
            strip_buf[py * pw + px] = col;
        }
    }
    const LeicaGlyph *gm = &LEICA_FONT_GLYPHS[1]['M' - 0x20];
    const uint8_t *alpha = &LEICA_FONT_ALPHA[gm->data_off];
    int gx0 = 34 + (int)gm->off_x;
    int gy0 = 11 + (int)LEICA_FONT_CAP[1] + (int)gm->off_y;
    for (int r = 0; r < (int)gm->h; r++) {
        for (int c = 0; c < (int)gm->w; c++) {
            uint8_t ga = alpha[r * (int)gm->w + c];
            if (!ga) continue;
            int lx = gx0 + c;
            int ly = gy0 + r;
            int px = (pw - 1) - ly;
            int py = lx;
            if (px >= 0 && px < pw && py >= 0 && py < ph) {
                uint32_t bg = strip_buf[py * pw + px];
                uint32_t inv = 255u - (uint32_t)ga;
                uint32_t or_ = div255(0xF4u * ga + ((bg >> 16) & 0xFFu) * inv);
                uint32_t og = div255(0xF4u * ga + ((bg >> 8) & 0xFFu) * inv);
                uint32_t ob = div255(0xF2u * ga + (bg & 0xFFu) * inv);
                strip_buf[py * pw + px] = 0xFF000000u | (or_ << 16) | (og << 8) | ob;
            }
        }
    }
    uint32_t hdr[6];
    uint32_t data_words = (uint32_t)(pw * ph);
    hdr[0] = 72u | (2u << 8) | ((6u + data_words) << 16);
    hdr[1] = x->wid;
    hdr[2] = x->gc;
    hdr[3] = (uint32_t)pw | ((uint32_t)ph << 16);
    hdr[4] = 0u;
    hdr[5] = (uint32_t)x->depth << 8;
    write_all(x->fd, hdr, sizeof(hdr));
    write_all(x->fd, strip_buf, data_words * 4u);
}

static int hit_box(int lx, int ly, int x, int y, int w, int h) {
    return lx >= x && lx < x + w && ly >= y && ly < y + h;
}

static int shutter_is_manual(const CamState *st) {
    return st->mode_val == 2 || st->mode_val == 3 || st->mode_val == 8 || st->mode_val == 9;
}

static int ev_index(int value) {
    return value < 0 ? 0 : (value > 18 ? 18 : value);
}

static void preview_ev(CamState *st, int target) {
    st->ev_val = ev_index(target);
}

static int g_hw_reload_pending = 0;
static int g_sys_qview = 0;   /* Persisted Samsung APPPREF_Q_VIEW (0x294): default 0=Off */
static int g_sys_pwrsave = -1;/* Persisted Samsung APPPREF_POWER_SAVE (0x2ac): -1=keep stock, 0=Off, 1..5 */

static void syscfg_save(void) {
#ifndef HOST_PREVIEW
    char buf[64], nb[12];
    str_copy(buf, "qview=", sizeof(buf));
    int_to_str(g_sys_qview, nb); str_cat(buf, nb, sizeof(buf));
    str_cat(buf, "\npwrsave=", sizeof(buf));
    int_to_str(g_sys_pwrsave, nb); str_cat(buf, nb, sizeof(buf));
    str_cat(buf, "\n", sizeof(buf));
    long fd = sc3(SYS_OPEN, (long)"/mnt/mmc/M11-SYSCFG.TXT", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        write_all((int)fd, buf, (uint32_t)str_len(buf));
        sc1(SYS_CLOSE, fd);
    }
#endif
}

static void syscfg_load_and_inject(CamState *st, MenuWrites *mw, uint32_t now) {
#ifndef HOST_PREVIEW
    long fd = sc3(SYS_OPEN, (long)"/mnt/mmc/M11-SYSCFG.TXT", O_RDONLY, 0);
    if (fd >= 0) {
        char buf[128];
        long n = sc3(SYS_READ, fd, (long)buf, (long)(sizeof(buf) - 1));
        sc1(SYS_CLOSE, fd);
        if (n > 0) {
            buf[n] = 0;
            for (int i = 0; i < (int)n; i++) {
                if (i == 0 || buf[i - 1] == '\n') {
                    if (buf[i]=='q' && buf[i+1]=='v' && buf[i+2]=='i' && buf[i+3]=='e' && buf[i+4]=='w' && buf[i+5]=='=') {
                        int v = (int)gps_parse_int(buf + i + 6);
                        if (v >= 0 && v < 4) g_sys_qview = v;
                    } else if (buf[i]=='p' && buf[i+1]=='w' && buf[i+2]=='r' && buf[i+3]=='s' && buf[i+4]=='a' && buf[i+5]=='v' && buf[i+6]=='e' && buf[i+7]=='=') {
                        int v = (int)gps_parse_int(buf + i + 8);
                        if (v >= -1 && v < 6) g_sys_pwrsave = v;
                    }
                }
            }
        }
    }
    /* Inject Quick Review (0x294 APPPREF_Q_VIEW) directly into Samsung prefman */
    if (g_sys_qview >= 0 && g_sys_qview < 4 && st->qview_val != g_sys_qview) {
        st->qview_val = g_sys_qview;
        queue_menu_write(mw, 0x294, g_sys_qview, now);
        g_hw_reload_pending = 1;
    }
    /* Inject Auto Power Off (0x2a8 + 0x2ac + 0x304 + 0x300) directly into Samsung prefman if configured */
    if (g_sys_pwrsave >= 0 && g_sys_pwrsave < 6) {
        int dis = (g_sys_pwrsave == 0) ? 1 : 0;
        if (st->powersave_val != g_sys_pwrsave || st->dis_pwrsave != dis) {
            st->powersave_val = g_sys_pwrsave;
            st->dis_pwrsave = dis;
            if (g_sys_pwrsave > 0) queue_menu_write(mw, 0x2a8, g_sys_pwrsave, now); /* APPPREF_DISPLAY_SAVE */
            queue_menu_write(mw, 0x2ac, g_sys_pwrsave, now);
            queue_menu_write(mw, 0x304, dis, now);
            queue_menu_write(mw, 0x300, dis, now);
            g_hw_reload_pending = 1;
        }
    }
#else
    (void)st; (void)mw; (void)now;
#endif
}

static void film_sync_qview_hw(CamState *st, MenuWrites *mw, uint32_t now) {
#ifdef HOST_PREVIEW
    (void)st; (void)mw; (void)now;
#else
    int want_blind = (g_film_active_idx > 0 && g_film_blind_mode);
    if (want_blind) {
        if (st->qview_val > 0 && st->qview_val < 4 && st->qview_val != g_film_saved_qv) {
            g_film_saved_qv = st->qview_val;
            film_cfg_save();
        }
        if (st->qview_val != 0) {
            st->qview_val = 0;
            if (mw) queue_menu_write(mw, 0x294, 0, now);
            g_hw_reload_pending = 1;
        }
    } else if (g_film_saved_qv > 0 && g_film_saved_qv < 4) {
        /* Restore previously saved Q-View when exiting blind mode */
        if (st->qview_val != g_film_saved_qv) {
            st->qview_val = g_film_saved_qv;
            if (mw) queue_menu_write(mw, 0x294, g_film_saved_qv, now);
            g_hw_reload_pending = 1;
        }
        g_film_saved_qv = -1;
        film_cfg_save();
    } else if (g_sys_qview > 0 && g_sys_qview < 4 && st->qview_val != g_sys_qview) {
        /* Keep user's configured Quick Review (e.g. 1 sec) active on Film Simulation pages */
        st->qview_val = g_sys_qview;
        if (mw) queue_menu_write(mw, 0x294, g_sys_qview, now);
        g_hw_reload_pending = 1;
    }
#endif
}

static void trigger_lv_hw_sync_async(int xfd, int32_t mode_val) {
    long pid = sc0(SYS_FORK);
    if (pid == 0) {
        sc1(SYS_CLOSE, xfd);
        long gp = sc0(SYS_FORK);
        if (gp == 0) {
            /* Wait briefly for Appcore to resume di-camera-app after unmapping 480x800 Home window */
            msleep(160);
            reload_di_camera_mode(mode_val);
            sc1(SYS_EXIT, 0);
        }
        sc1(SYS_EXIT, 0);
    } else if (pid > 0) {
        while (sc4(SYS_WAIT4, pid, 0, 0, 0) == -4) {}
    }
}

static void write_parameter_values(unsigned fields, const CamState *target, int skip_mode_reload) {
    int mode_applied = 0;

    if (fields & (1u << PARAM_ISO)) {
        write_prefman_only(0x64, target->iso_val);
        write_prefman_only(0x6c, target->iso_1_3_val);
    }
    if (fields & (1u << PARAM_MODE_P)) {
        write_prefman_only(0x480, 0);
        if (!skip_mode_reload) {
            char *m_p[] = {"/usr/bin/st", "key", "mode", "p", NULL};
            run_cmd(m_p[0], m_p, NULL, 0);
            mode_applied = 1;
        }
    } else if (fields & (1u << PARAM_MODE_M)) {
        write_prefman_only(0x480, 3);
        if (!skip_mode_reload) {
            char *m_m[] = {"/usr/bin/st", "key", "mode", "m", NULL};
            run_cmd(m_m[0], m_m, NULL, 0);
            mode_applied = 1;
        }
    }
    if (fields & (1u << PARAM_SHUTTER)) {
        if (target->ss_val == -96 && !skip_mode_reload) {
            /* BULB (-96) must be written after S transition and then applied in M mode */
            char *m_s[] = {"/usr/bin/st", "key", "mode", "s", NULL};
            char *m_m[] = {"/usr/bin/st", "key", "mode", "m", NULL};
            run_cmd(m_s[0], m_s, NULL, 0);
            msleep(220);
            write_prefman_only(0x10, target->ss_val);
            run_cmd(m_m[0], m_m, NULL, 0);
            mode_applied = 1;
        } else {
            write_prefman_only(0x10, target->ss_val);
            if (!skip_mode_reload) {
                if (fields & (1u << PARAM_MODE_S)) {
                    write_prefman_only(0x480, 2);
                    char *m_s[] = {"/usr/bin/st", "key", "mode", "s", NULL};
                    run_cmd(m_s[0], m_s, NULL, 0);
                } else {
                    /* Force di-camera-app to reload 0x10 into hardware shutter immediately */
                    reload_di_camera_mode(target->mode_val);
                }
                mode_applied = 1;
            } else if (fields & (1u << PARAM_MODE_S)) {
                write_prefman_only(0x480, 2);
            }
        }
    } else if (fields & (1u << PARAM_MODE_S)) {
        write_prefman_only(0x480, 2);
        if (!skip_mode_reload) {
            char *m_s[] = {"/usr/bin/st", "key", "mode", "s", NULL};
            run_cmd(m_s[0], m_s, NULL, 0);
            mode_applied = 1;
        }
    }
    if ((fields & (1u << PARAM_ISO)) && !mode_applied && !skip_mode_reload) {
        /* Force di-camera-app to reload 0x64/0x6c ISO changes into DRIMe4 immediately */
        reload_di_camera_mode(target->mode_val);
    }
    if (fields & (1u << PARAM_FNO)) write_prefman_only(0x08, target->fno_val);
}

/* NX2000 v1.18 VARIABLE_EVC (0x103): signed EV tenths above the
 * native 1/16-stop APEX value. The capture service consumes this word. */
static int apply_native_ev(const CamState *target) {
    static const int tenths[] = {-30,-26,-23,-20,-16,-13,-10,-6,-3,0,3,6,10,13,16,20,23,26,30};
    static const int apex[] = {-48,-43,-37,-32,-27,-21,-16,-11,-5,0,5,11,16,21,27,32,37,43,48};
    int idx = target->ev_val;
    if (idx < 0 || idx > 18 || target->mode_val == 3 || target->mode_val == 9) return 0;
    uint32_t packed = ((uint32_t)tenths[idx] << 16) | (uint16_t)apex[idx];
    char word[11] = "0x00000000";
    const char digits[] = "0123456789abcdef";
    for (int i = 0; i < 8; i++) word[9-i] = digits[(packed >> (4*i)) & 15];
    char *set[] = {"/usr/bin/st","cap","capdtm","setvar","259",word,"4",NULL};
    /* On 1.18 st dispatches cap via shell_sndmsg. Exit 1 is queued;
     * capture-console output belongs to the receiving camera process. */
    if (run_cmd_status(set[0], set, NULL, 0, 1) < 0) return 0;
    write_prefman_only(0x18, idx);
    CamState saved = *target;
    saved.ev_val = -1;
    read_cam_state(&saved, 0, 0);
    return saved.ev_val == idx;
}

static long commit_parameters_async(unsigned fields, const CamState *target, int skip_mode_reload) {
    long pid = sc0(SYS_FORK);
    if (pid == 0) {
        if (active_xfd >= 0) sc1(SYS_CLOSE, active_xfd);
        /* Apply one batch of queued touch adjustments. */
        write_parameter_values(fields, target, skip_mode_reload);
        int ok = !(fields & (1u << PARAM_EV)) || apply_native_ev(target);
        sc1(SYS_EXIT, ok ? 0 : 1);
    }
    return pid;
}

static void stop_ev_input(long *worker, unsigned *pending, int *active) {
    *pending &= ~(1u << PARAM_EV);
    if (*worker > 0 && *active) {
        sc2(37, *worker, 15); /* ARM kill(pid, SIGTERM) */
        while (sc4(SYS_WAIT4, *worker, 0, 0, 0) == -4) {}
        *worker = 0;
        *active = 0;
    }
}

static int cam_state_changed(const CamState *a, const CamState *b) {
    return a->ss_val != b->ss_val || a->ss_other_val != b->ss_other_val ||
           a->fno_val != b->fno_val || a->fno_other_val != b->fno_other_val ||
           a->iso_val != b->iso_val || a->iso_1_3_val != b->iso_1_3_val ||
           a->iso_step_val != b->iso_step_val || a->iso_auto_max != b->iso_auto_max ||
           a->iso_auto_max3 != b->iso_auto_max3 || a->ev_val != b->ev_val ||
           a->mode_val != b->mode_val || a->quality_val != b->quality_val ||
           a->wb_val != b->wb_val || a->meter_val != b->meter_val ||
           a->drive_val != b->drive_val || a->peaking_val != b->peaking_val ||
           a->grid_val != b->grid_val || a->nolens_val != b->nolens_val ||
           a->cspace_val != b->cspace_val || a->effect_val != b->effect_val ||
           a->aflamp_val != b->aflamp_val || a->qview_val != b->qview_val ||
           a->powersave_val != b->powersave_val || a->dis_pwrsave != b->dis_pwrsave ||
           a->sound_val != b->sound_val || a->bat_level != b->bat_level ||
           a->wifi_on != b->wifi_on || a->remain_shots != b->remain_shots ||
           !str_equal(a->storage_str, b->storage_str);
}

static void enter_full_page(X11Conn *x, int *view_mode, int page, int menu_page, const CamState *st, int active_row) {
    render_page(page, menu_page, st, active_row);
    x11_blit_canvas_region(x, x->pix, 0, 0, LW, LH, 0, 0);
    if (*view_mode == VIEW_LIVEVIEW) {
        x11_unmap(x, x->wid_top);
        x11_unmap_lv_bot(x);
        x11_map(x, x->wid);
        x11_set_geom(x, x->wid, 0, 0, PANEL_WIDTH, PH);
    } else if (*view_mode == VIEW_PILL) {
        x11_map(x, x->wid);
        x11_set_geom(x, x->wid, 0, 0, PANEL_WIDTH, PH);
        x11_grab_home_keys(x, 1);
    }
    *view_mode = VIEW_FULL;
    x11_raise(x, x->wid);
    x11_present_region(x, 0, PW | (PH << 16));
}

static void enter_liveview(X11Conn *x, int *view_mode, CamState *st) {
    /* Keep opaque VIEW_FULL window mapped while staging & mapping bars, then swap atomically with zero flicker */
    int was_pill = (*view_mode == VIEW_PILL);
    int was_full = (*view_mode == VIEW_FULL);
    *view_mode = VIEW_LIVEVIEW;
    render_liveview_bars(st);
    x11_stage_lv_bars(x);
    x11_map(x, x->wid_top);
    x11_raise(x, x->wid_top);
    x11_map_lv_bot(x, st->mode_val == 3 || st->mode_val == 9);
    x11_copy_lv_top(x);
    x11_copy_lv_bot(x);
    x11_unmap(x, x->wid);
    if (was_pill) x11_grab_home_keys(x, 1);
    /* If settings changed while Home screen paused di-camera-app, reload once now that LiveView is waking */
    if (was_full && g_hw_reload_pending) {
        g_hw_reload_pending = 0;
        trigger_lv_hw_sync_async(x->fd, st->mode_val);
    }
}

static int native_origin;
static const char *native_key_name;
static void enter_pill_for_native(X11Conn *x, int *view_mode, const char *key_name) {
    int was_full = (*view_mode == VIEW_FULL);
    native_origin = *view_mode;
    native_key_name = key_name ? key_name : "pb";
    int clean_pb = str_equal(native_key_name, "pb");
    x11_grab_home_keys(x, 0);
    if (*view_mode == VIEW_LIVEVIEW) {
        x11_unmap(x, x->wid_top);
        x11_unmap_lv_bot(x);
    }
    *view_mode = VIEW_PILL;
    if (clean_pb) {
        /* Clean Playback: completely hide [M] pill overlay; physical PLAY or S1 toggles right back! */
        x11_unmap(x, x->wid);
    } else {
        x11_map(x, x->wid);
        x11_set_geom(x, x->wid, 438, 10, 36, 64);
        x11_blit_pill(x);
        x11_raise(x, x->wid);
    }
    if (key_name) {
        /* When waking di-camera-app from VIEW_FULL pause, wait 300ms so Appcore resumes di-camera-app
         * before sending 'pb'/'menu' — ensures 1 single PLAY press opens Playback immediately! */
        if (was_full) msleep(300);
        if (g_ev1_fd >= 0) {
            struct { uint32_t sec; uint32_t usec; uint16_t type; uint16_t code; int32_t value; } drop;
            while (sc3(SYS_READ, g_ev1_fd, (long)&drop, 16) == 16) {}
        }
        send_st_key("click", key_name, NULL);
        msleep(60);
        if (g_ev1_fd >= 0) {
            struct { uint32_t sec; uint32_t usec; uint16_t type; uint16_t code; int32_t value; } drop;
            while (sc3(SYS_READ, g_ev1_fd, (long)&drop, 16) == 16) {}
        }
    }
}

/* Keep shutter injection and focus settling off the X event loop. */
static long start_touch_shot(int xfd) {
    long pid = sc0(SYS_FORK);
    if (pid == 0) {
        sc1(SYS_CLOSE, xfd);
        send_st_key("push", "s1", NULL);
        msleep(40);
        send_st_key("click", "s2", NULL);
        send_st_key("release", "s1", NULL);
        sc1(SYS_EXIT, 0);
    }
    return pid;
}

/* Trigger NX2000 native [MF+] Magnify Focus button (WIDGET_ITEM_LIVEVIEW_TOUCH_AF_BTN:
 * landscape (-3..75, 247..325) center (36, 286). Verified from MultiNX Input.pde:166 that
 * `st key touch click X Y` takes PORTRAIT 480x800 coords (479 - ly, lx) => (193, 36)! */
static long start_mf_assist(int xfd, int delay_ms) {
    long pid = sc0(SYS_FORK);
    if (pid == 0) {
        sc1(SYS_CLOSE, xfd);
        if (delay_ms > 0) msleep((uint32_t)delay_ms);
        char *argv[] = {"/usr/bin/st", "key", "touch", "click", "193", "36", NULL};
        run_cmd(argv[0], argv, NULL, 0);
        sc1(SYS_EXIT, 0);
    }
    return pid;
}

static long start_state_read(int xfd, const CamState *baseline, int do_bat, int do_df, int *result_fd) {
    int pipefd[2];
    if (sc1(SYS_PIPE, (long)pipefd) < 0) return -1;
    long pid = sc0(SYS_FORK);
    if (pid == 0) {
        sc1(SYS_CLOSE, xfd);
        sc1(SYS_CLOSE, pipefd[0]);
        close_inherited_hw_fds();
        sc3(SYS_SETPRIORITY, 0, 0, 10); /* Always yield CPU to di-camera-app shutter/AE */
        CamState snapshot = *baseline;
        read_cam_state(&snapshot, do_bat, do_df);
        write_all(pipefd[1], &snapshot, sizeof(snapshot));
        sc1(SYS_EXIT, 0);
    }
    sc1(SYS_CLOSE, pipefd[1]);
    if (pid > 0) *result_fd = pipefd[0];
    else sc1(SYS_CLOSE, pipefd[0]);
    return pid;
}

/* ---- Pure-C Auto EXIF Writer (JPG zero-offset-shift APP1 patch + SRW in-place TIFF patch) ---- */
static uint32_t parse_decimal_scaled(const char *s, uint32_t scale) {
    uint32_t whole = 0, frac = 0, fdiv = 1;
    int seen_dot = 0, seen_digit = 0;
    while (*s) {
        char c = *s++;
        if (c >= '0' && c <= '9') {
            seen_digit = 1;
            if (!seen_dot) {
                if (whole < 100000u) whole = whole * 10u + (uint32_t)(c - '0');
            } else if (fdiv < 1000u) {
                frac = frac * 10u + (uint32_t)(c - '0');
                fdiv *= 10u;
            }
        } else if (c == '.' && !seen_dot) {
            seen_dot = 1;
        }
    }
    if (!seen_digit) return 0;
    return whole * scale + udiv32(frac * scale + (fdiv >> 1), fdiv, NULL);
}

static void exif_build_lens_model(char *out, int maxlen) {
    out[0] = 0;
    if (g_lens_name[0]) str_copy(out, g_lens_name, maxlen);
    if (g_lens_focal[0]) {
        if (out[0]) str_cat(out, " ", maxlen);
        str_cat(out, g_lens_focal, maxlen);
        str_cat(out, "mm", maxlen);
    }
    if (g_lens_ap[0]) {
        if (out[0]) str_cat(out, " ", maxlen);
        str_cat(out, "f/", maxlen);
        str_cat(out, g_lens_ap, maxlen);
    }
}

static uint16_t exif_r16(const uint8_t *p, int le) {
    return le ? (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8))
              : (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}
static uint32_t exif_r32(const uint8_t *p, int le) {
    return le ? ((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24))
              : (((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3]);
}
static void exif_w16(uint8_t *p, uint16_t v, int le) {
    if (le) { p[0] = (uint8_t)(v & 0xFFu); p[1] = (uint8_t)((v >> 8) & 0xFFu); }
    else    { p[0] = (uint8_t)((v >> 8) & 0xFFu); p[1] = (uint8_t)(v & 0xFFu); }
}
static void exif_w32(uint8_t *p, uint32_t v, int le) {
    if (le) {
        p[0] = (uint8_t)(v & 0xFFu); p[1] = (uint8_t)((v >> 8) & 0xFFu);
        p[2] = (uint8_t)((v >> 16) & 0xFFu); p[3] = (uint8_t)((v >> 24) & 0xFFu);
    } else {
        p[0] = (uint8_t)((v >> 24) & 0xFFu); p[1] = (uint8_t)((v >> 16) & 0xFFu);
        p[2] = (uint8_t)((v >> 8) & 0xFFu); p[3] = (uint8_t)(v & 0xFFu);
    }
}

/* Safe zero-offset-shift JPEG EXIF patcher on an in-memory JPEG header buffer (returns new buf_len or -1).
 * Keeps all existing MakerNote / IFD1 thumbnail offsets intact by appending any new ExifIFD at end of TIFF. */
static int exif_patch_app1_buf(uint8_t *buf, int buf_len, int buf_cap,
                               uint32_t focal_x10, uint32_t focal35, uint32_t fnum_x100,
                               const char *lens_model) {
    if (buf_len < 32 || buf[0] != 0xFFu || buf[1] != 0xD8u) return -1;
    int pos = 2;
    int app1_pos = -1, app1_len = 0;
    while (pos + 4 <= buf_len && buf[pos] == 0xFFu) {
        uint8_t marker = buf[pos + 1];
        if (marker == 0xDAu || marker == 0xD9u) break;
        int seg_len = ((int)buf[pos + 2] << 8) | (int)buf[pos + 3];
        if (seg_len < 2 || pos + 2 + seg_len > buf_len) break;
        if (marker == 0xE1u && seg_len >= 16 &&
            buf[pos + 4] == 'E' && buf[pos + 5] == 'x' && buf[pos + 6] == 'i' &&
            buf[pos + 7] == 'f' && buf[pos + 8] == 0 && buf[pos + 9] == 0) {
            app1_pos = pos;
            app1_len = seg_len;
            break;
        }
        pos += 2 + seg_len;
    }
    if (app1_pos < 0) return -1;

    int tiff_base = app1_pos + 10;
    int tiff_len = app1_len - 8;
    if (tiff_len < 16 || tiff_base + tiff_len > buf_len) return -1;

    int le = (buf[tiff_base] == 'I' && buf[tiff_base + 1] == 'I') ? 1 :
             ((buf[tiff_base] == 'M' && buf[tiff_base + 1] == 'M') ? 0 : -1);
    if (le < 0 || exif_r16(buf + tiff_base + 2, le) != 42u) return -1;

    uint32_t ifd0_off = exif_r32(buf + tiff_base + 4, le);
    if (ifd0_off + 2u > (uint32_t)tiff_len) return -1;
    uint16_t ifd0_cnt = exif_r16(buf + tiff_base + ifd0_off, le);
    if (ifd0_off + 2u + (uint32_t)ifd0_cnt * 12u > (uint32_t)tiff_len) return -1;

    int exif_ptr_off = -1;
    uint32_t exif_ifd_off = 0;
    for (int i = 0; i < (int)ifd0_cnt; i++) {
        int eoff = (int)ifd0_off + 2 + i * 12;
        if (exif_r16(buf + tiff_base + eoff, le) == 0x8769u) {
            exif_ptr_off = eoff + 8;
            exif_ifd_off = exif_r32(buf + tiff_base + eoff + 8, le);
            break;
        }
    }
    if (exif_ptr_off < 0 || exif_ifd_off + 2u > (uint32_t)tiff_len) return -1;
    uint16_t ecnt = exif_r16(buf + tiff_base + exif_ifd_off, le);
    if (exif_ifd_off + 2u + (uint32_t)ecnt * 12u + 4u > (uint32_t)tiff_len) return -1;

    int lm_len = (lens_model && lens_model[0]) ? (str_len(lens_model) + 1) : 0;
    if (lm_len > 60) lm_len = 60;
    int have_fnum = (fnum_x100 == 0), have_focal = (focal_x10 == 0),
        have_f35 = (focal35 == 0), have_lm = (lm_len == 0);

    /* Pass 1: update existing tags strictly in-place where they fit */
    for (int i = 0; i < (int)ecnt; i++) {
        int eoff = (int)exif_ifd_off + 2 + i * 12;
        uint16_t tag = exif_r16(buf + tiff_base + eoff, le);
        uint16_t typ = exif_r16(buf + tiff_base + eoff + 2, le);
        uint32_t cnt = exif_r32(buf + tiff_base + eoff + 4, le);
        uint32_t val = exif_r32(buf + tiff_base + eoff + 8, le);
        if (tag == 0x829Du && fnum_x100 > 0 && typ == 5u && cnt == 1u && val + 8u <= (uint32_t)tiff_len) {
            exif_w32(buf + tiff_base + val, fnum_x100, le);
            exif_w32(buf + tiff_base + val + 4, 100u, le);
            have_fnum = 1;
        } else if (tag == 0x920Au && focal_x10 > 0 && typ == 5u && cnt == 1u && val + 8u <= (uint32_t)tiff_len) {
            exif_w32(buf + tiff_base + val, focal_x10, le);
            exif_w32(buf + tiff_base + val + 4, 10u, le);
            have_focal = 1;
        } else if (tag == 0xA405u && focal35 > 0 && typ == 3u && cnt == 1u) {
            buf[tiff_base + eoff + 8] = 0; buf[tiff_base + eoff + 9] = 0;
            buf[tiff_base + eoff + 10] = 0; buf[tiff_base + eoff + 11] = 0;
            exif_w16(buf + tiff_base + eoff + 8, (uint16_t)focal35, le);
            have_f35 = 1;
        } else if (tag == 0xA434u && lm_len > 0 && typ == 2u && (int)cnt >= lm_len) {
            if (cnt <= 4u) {
                memset(buf + tiff_base + eoff + 8, 0, 4);
                memcpy(buf + tiff_base + eoff + 8, lens_model, (uint32_t)lm_len);
                have_lm = 1;
            } else if (val + cnt <= (uint32_t)tiff_len) {
                memset(buf + tiff_base + val, 0, cnt);
                memcpy(buf + tiff_base + val, lens_model, (uint32_t)lm_len);
                have_lm = 1;
            }
        }
    }
    if (have_fnum && have_focal && have_f35 && have_lm) return buf_len;

    /* Pass 1b / Pass 2: build relocated ExifIFD with any missing tags (e.g. LensModel 0xA434).
     * First search for a large reserved zero-padding cave inside APP1 (NX2000 has a 22KB zero block!)
     * so we can write ALL tags strictly IN-PLACE in ~1ms with ZERO file-size change and ZERO 10MB copy! */
    int extra_entries = (!have_fnum ? 1 : 0) + (!have_focal ? 1 : 0) + (!have_f35 ? 1 : 0) + (!have_lm ? 1 : 0);
    int new_ecnt = (int)ecnt + extra_entries;
    if (new_ecnt > 128) return buf_len;

    int new_ifd_bytes = 2 + new_ecnt * 12 + 4;
    int payload_bytes = (!have_fnum ? 8 : 0) + (!have_focal ? 8 : 0) + (!have_lm ? ((lm_len + 1) & ~1) : 0);
    int need_bytes = new_ifd_bytes + payload_bytes;

    int best_zs = 0, best_zl = 0, cur_zs = 0, cur_zl = 0;
    for (int o = 0; o < tiff_len; o++) {
        if (buf[tiff_base + o] == 0u) {
            if (cur_zl == 0) cur_zs = o;
            cur_zl++;
        } else {
            if (cur_zl > best_zl) { best_zs = cur_zs; best_zl = cur_zl; }
            cur_zl = 0;
        }
    }
    if (cur_zl > best_zl) { best_zs = cur_zs; best_zl = cur_zl; }

    int inplace_cave = (best_zl >= need_bytes + 512);
    int add_bytes = 0;
    int new_ifd_off = 0;
    int new_app1_len = app1_len;
    if (inplace_cave) {
        new_ifd_off = (best_zs + best_zl - need_bytes - 256) & ~3;
        if (new_ifd_off < best_zs + 128) new_ifd_off = (best_zs + 128 + 3) & ~3;
    } else {
#ifndef HOST_PREVIEW
        /* On real NX2000 hardware, NEVER grow the JPEG or copy 10MB; Pass 1 already updated FNumber/Focal/F35 in-place! */
        return buf_len;
#else
        int pad = (tiff_len & 1);
        new_ifd_off = tiff_len + pad;
        add_bytes = pad + need_bytes;
        new_app1_len = app1_len + add_bytes;
        if (new_app1_len > 65530 || buf_len + add_bytes > buf_cap) return buf_len;

        /* Shift ONLY post-APP1 JPEG bytes forward by add_bytes */
        int app1_end = app1_pos + 2 + app1_len;
        int tail_len = buf_len - app1_end;
        for (int i = tail_len - 1; i >= 0; i--) {
            buf[app1_end + add_bytes + i] = buf[app1_end + i];
        }
        memset(buf + app1_end, 0, (uint32_t)add_bytes);
#endif
    }
    int payload_off = new_ifd_off + new_ifd_bytes;

    /* Build sorted array of 12-byte ExifIFD entries */
    uint8_t entries[128 * 12];
    int n_ent = 0;
    for (int i = 0; i < (int)ecnt; i++) {
        int eoff = (int)exif_ifd_off + 2 + i * 12;
        uint16_t tag = exif_r16(buf + tiff_base + eoff, le);
        if ((tag == 0x829Du && !have_fnum) || (tag == 0x920Au && !have_focal) ||
            (tag == 0xA405u && !have_f35) || (tag == 0xA434u && !have_lm)) {
            continue; /* Will re-insert updated entry below */
        }
        memcpy(entries + n_ent * 12, buf + tiff_base + eoff, 12);
        n_ent++;
    }

    int cur_pay = payload_off;
    uint8_t new_ents[4 * 12];
    int n_new = 0;
    if (!have_fnum) {
        uint8_t *e = new_ents + n_new * 12; n_new++;
        exif_w16(e + 0, 0x829Du, le); exif_w16(e + 2, 5u, le); exif_w32(e + 4, 1u, le); exif_w32(e + 8, (uint32_t)cur_pay, le);
        exif_w32(buf + tiff_base + cur_pay, fnum_x100, le); exif_w32(buf + tiff_base + cur_pay + 4, 100u, le);
        cur_pay += 8;
    }
    if (!have_focal) {
        uint8_t *e = new_ents + n_new * 12; n_new++;
        exif_w16(e + 0, 0x920Au, le); exif_w16(e + 2, 5u, le); exif_w32(e + 4, 1u, le); exif_w32(e + 8, (uint32_t)cur_pay, le);
        exif_w32(buf + tiff_base + cur_pay, focal_x10, le); exif_w32(buf + tiff_base + cur_pay + 4, 10u, le);
        cur_pay += 8;
    }
    if (!have_f35) {
        uint8_t *e = new_ents + n_new * 12; n_new++;
        exif_w16(e + 0, 0xA405u, le); exif_w16(e + 2, 3u, le); exif_w32(e + 4, 1u, le); exif_w32(e + 8, 0u, le);
        exif_w16(e + 8, (uint16_t)focal35, le);
    }
    if (!have_lm) {
        uint8_t *e = new_ents + n_new * 12; n_new++;
        exif_w16(e + 0, 0xA434u, le); exif_w16(e + 2, 2u, le); exif_w32(e + 4, (uint32_t)lm_len, le);
        if (lm_len <= 4) {
            exif_w32(e + 8, 0u, le);
            memcpy(e + 8, lens_model, (uint32_t)lm_len);
        } else {
            exif_w32(e + 8, (uint32_t)cur_pay, le);
            memcpy(buf + tiff_base + cur_pay, lens_model, (uint32_t)lm_len);
            cur_pay += ((lm_len + 1) & ~1);
        }
    }

    /* Insert new entries in ascending TIFF tag order */
    for (int k = 0; k < n_new; k++) {
        uint16_t nt = exif_r16(new_ents + k * 12, le);
        int ins = n_ent;
        for (int i = 0; i < n_ent; i++) {
            if (exif_r16(entries + i * 12, le) > nt) { ins = i; break; }
        }
        for (int i = n_ent; i > ins; i--) memcpy(entries + i * 12, entries + (i - 1) * 12, 12);
        memcpy(entries + ins * 12, new_ents + k * 12, 12);
        n_ent++;
    }

    exif_w16(buf + tiff_base + new_ifd_off, (uint16_t)n_ent, le);
    memcpy(buf + tiff_base + new_ifd_off + 2, entries, (uint32_t)(n_ent * 12));
    exif_w32(buf + tiff_base + new_ifd_off + 2 + n_ent * 12, 0u, le);
    exif_w32(buf + tiff_base + exif_ptr_off, (uint32_t)new_ifd_off, le);
    if (!inplace_cave) {
        buf[app1_pos + 2] = (uint8_t)((new_app1_len >> 8) & 0xFFu);
        buf[app1_pos + 3] = (uint8_t)(new_app1_len & 0xFFu);
    }
    return buf_len + add_bytes;
}

/* Convert signed degrees * 100000 to EXIF DMS rationals (deg/1, min/1, sec_x100/100) without FPU */
static void exif_e5_to_dms(int32_t e5, uint32_t *deg, uint32_t *min, uint32_t *sec_x100) {
    uint32_t a = (uint32_t)(e5 < 0 ? -e5 : e5);
    uint32_t rem_d = 0, rem_m = 0;
    *deg = udiv32(a, 100000u, &rem_d);
    uint32_t min_e5 = rem_d * 60u;
    *min = udiv32(min_e5, 100000u, &rem_m);
    *sec_x100 = udiv32(rem_m * 60u + 500u, 1000u, NULL);
    if (*sec_x100 >= 6000u) { *sec_x100 -= 6000u; (*min)++; }
    if (*min >= 60u) { *min -= 60u; (*deg)++; }
}

static int exif_parse_2d(const char *p) {
    if (p[0] < '0' || p[0] > '9' || p[1] < '0' || p[1] > '9') return -1;
    return (p[0] - '0') * 10 + (p[1] - '0');
}

/* Overwrite IFD0 DateTime (0x0132) + ExifIFD DateTimeOriginal (0x9003) / DateTimeDigitized (0x9004) in-place */
static int exif_patch_datetime_tiff(uint8_t *tiff, int tiff_len, const char *local_dt) {
    if (!local_dt || str_len(local_dt) < 19 || tiff_len < 16) return 0;
    int le = (tiff[0] == 'I' && tiff[1] == 'I') ? 1 : ((tiff[0] == 'M' && tiff[1] == 'M') ? 0 : -1);
    if (le < 0 || exif_r16(tiff + 2, le) != 42u) return 0;
    uint32_t ifd0_off = exif_r32(tiff + 4, le);
    if (ifd0_off + 2u > (uint32_t)tiff_len) return 0;
    uint16_t ifd0_cnt = exif_r16(tiff + ifd0_off, le);
    if (ifd0_off + 2u + (uint32_t)ifd0_cnt * 12u > (uint32_t)tiff_len) return 0;

    int dirty = 0;
    uint32_t exif_ifd_off = 0u;
    for (int i = 0; i < (int)ifd0_cnt; i++) {
        int eoff = (int)ifd0_off + 2 + i * 12;
        uint16_t tag = exif_r16(tiff + eoff, le);
        uint16_t typ = exif_r16(tiff + eoff + 2, le);
        uint32_t cnt = exif_r32(tiff + eoff + 4, le);
        uint32_t val = exif_r32(tiff + eoff + 8, le);
        if (tag == 0x0132u && typ == 2u && cnt >= 20u && val + 20u <= (uint32_t)tiff_len) {
            memcpy(tiff + val, local_dt, 20);
            dirty = 1;
        } else if (tag == 0x8769u) {
            exif_ifd_off = val;
        }
    }
    if (exif_ifd_off && exif_ifd_off + 2u <= (uint32_t)tiff_len) {
        uint16_t ecnt = exif_r16(tiff + exif_ifd_off, le);
        if (exif_ifd_off + 2u + (uint32_t)ecnt * 12u <= (uint32_t)tiff_len) {
            for (int i = 0; i < (int)ecnt; i++) {
                int eoff = (int)exif_ifd_off + 2 + i * 12;
                uint16_t tag = exif_r16(tiff + eoff, le);
                uint16_t typ = exif_r16(tiff + eoff + 2, le);
                uint32_t cnt = exif_r32(tiff + eoff + 4, le);
                uint32_t val = exif_r32(tiff + eoff + 8, le);
                if ((tag == 0x9003u || tag == 0x9004u) && typ == 2u && cnt >= 20u && val + 20u <= (uint32_t)tiff_len) {
                    memcpy(tiff + val, local_dt, 20);
                    dirty = 1;
                }
            }
        }
    }
    return dirty;
}

/* Strictly in-place zero-offset-shift EXIF 2.3 GPSInfo IFD (0x8825) + Satellite DateTime writer inside APP1's 21KB zero cave.
 * Preserves ALL existing TIFF offsets, MakerNote, ExifIFD, and IFD1 thumbnail; returns 1 if patched, 0 otherwise. */
static int exif_patch_gps_app1_buf(uint8_t *buf, int buf_len, const GpsState *gps,
                                   uint32_t utc_epoch, const char *local_dt) {
    int want_gps = (gps && gps->fix && (gps->lat_e5 != 0 || gps->lon_e5 != 0));
    int want_dt  = (local_dt && local_dt[0] >= '2');
    if (!want_gps && !want_dt) return 0;
    if (buf_len < 32 || buf[0] != 0xFFu || buf[1] != 0xD8u) return 0;

    int pos = 2, app1_pos = -1, app1_len = 0;
    while (pos + 4 <= buf_len && buf[pos] == 0xFFu) {
        uint8_t marker = buf[pos + 1];
        if (marker == 0xDAu || marker == 0xD9u) break;
        int seg_len = ((int)buf[pos + 2] << 8) | (int)buf[pos + 3];
        if (seg_len < 2 || pos + 2 + seg_len > buf_len) break;
        if (marker == 0xE1u && seg_len >= 16 &&
            buf[pos + 4] == 'E' && buf[pos + 5] == 'x' && buf[pos + 6] == 'i' &&
            buf[pos + 7] == 'f' && buf[pos + 8] == 0 && buf[pos + 9] == 0) {
            app1_pos = pos;
            app1_len = seg_len;
            break;
        }
        pos += 2 + seg_len;
    }
    if (app1_pos < 0) return 0;

    int tiff_base = app1_pos + 10;
    int tiff_len = app1_len - 8;
    if (tiff_len < 16 || tiff_base + tiff_len > buf_len) return 0;

    int dirty = 0;
    if (want_dt) {
        if (exif_patch_datetime_tiff(buf + tiff_base, tiff_len, local_dt)) dirty = 1;
    }
    if (!want_gps) return dirty;

    int le = (buf[tiff_base] == 'I' && buf[tiff_base + 1] == 'I') ? 1 :
             ((buf[tiff_base] == 'M' && buf[tiff_base + 1] == 'M') ? 0 : -1);
    if (le < 0 || exif_r16(buf + tiff_base + 2, le) != 42u) return dirty;

    uint32_t ifd0_off = exif_r32(buf + tiff_base + 4, le);
    if (ifd0_off + 2u > (uint32_t)tiff_len) return dirty;
    uint16_t ifd0_cnt = exif_r16(buf + tiff_base + ifd0_off, le);
    if (ifd0_cnt > 60u || ifd0_off + 2u + (uint32_t)ifd0_cnt * 12u + 4u > (uint32_t)tiff_len) return dirty;
    uint32_t next_ifd_off = exif_r32(buf + tiff_base + ifd0_off + 2u + (uint32_t)ifd0_cnt * 12u, le);

    int gps_ptr_off = -1;
    for (int i = 0; i < (int)ifd0_cnt; i++) {
        int eoff = (int)ifd0_off + 2 + i * 12;
        if (exif_r16(buf + tiff_base + eoff, le) == 0x8825u) {
            gps_ptr_off = eoff + 8;
            break;
        }
    }

    /* Prefer live monotonic-compensated UTC epoch so GPS timestamp ticks accurately even during 4-min standby */
    int hh = -1, mm = -1, ss = -1;
    char gdate[12];
    int have_time = 0, have_date = 0;
    if (utc_epoch >= 1704067200u) {
        int uy = 2026, umo = 1, ud = 1;
        gps_epoch_to_ymdhms(utc_epoch, &uy, &umo, &ud, &hh, &mm, &ss);
        have_time = 1;
        uint32_t ylo = 0u;
        uint32_t yhi = udiv32((uint32_t)uy, 100u, &ylo);
        gps_fmt_2d(gdate + 0, (int)yhi);
        gps_fmt_2d(gdate + 2, (int)ylo);
        gdate[4] = ':'; gps_fmt_2d(gdate + 5, umo);
        gdate[7] = ':'; gps_fmt_2d(gdate + 8, ud);
        gdate[10] = 0;
        have_date = 1;
    } else {
        if (str_len(gps->utc_time) >= 8 && gps->utc_time[2] == ':' && gps->utc_time[5] == ':') {
            hh = exif_parse_2d(gps->utc_time + 0);
            mm = exif_parse_2d(gps->utc_time + 3);
            ss = exif_parse_2d(gps->utc_time + 6);
            have_time = (hh >= 0 && hh <= 23 && mm >= 0 && mm <= 59 && ss >= 0 && ss <= 59);
        }
        if (str_len(gps->utc_date) >= 10 &&
            gps->utc_date[0] >= '1' && gps->utc_date[0] <= '2' &&
            (gps->utc_date[4] == '-' || gps->utc_date[4] == ':')) {
            for (int k = 0; k < 10; k++) gdate[k] = (gps->utc_date[k] == '-') ? ':' : gps->utc_date[k];
            gdate[10] = 0;
            have_date = 1;
        }
    }

    int gps_cnt = 8 + (have_time ? 1 : 0) + (have_date ? 1 : 0);
    int gps_ifd_bytes = (2 + gps_cnt * 12 + 4 + 3) & ~3;
    int gps_pay_bytes = 24 + 24 + 8 + (have_time ? 24 : 0) + 8 + (have_date ? 12 : 0);
    int new_ifd0_bytes = (gps_ptr_off < 0) ? ((2 + ((int)ifd0_cnt + 1) * 12 + 4 + 3) & ~3) : 0;
    int need_bytes = gps_ifd_bytes + gps_pay_bytes + new_ifd0_bytes;

    /* Locate largest contiguous zero cave inside APP1 TIFF (Samsung NX2000 reserves ~21KB) */
    int best_zs = 0, best_zl = 0, cur_zs = 0, cur_zl = 0;
    for (int o = 0; o < tiff_len; o++) {
        if (buf[tiff_base + o] == 0u) {
            if (cur_zl == 0) cur_zs = o;
            cur_zl++;
        } else {
            if (cur_zl > best_zl) { best_zs = cur_zs; best_zl = cur_zl; }
            cur_zl = 0;
        }
    }
    if (cur_zl > best_zl) { best_zs = cur_zs; best_zl = cur_zl; }
    if (best_zl < need_bytes + 512) return 0;

    int gps_ifd_off = (best_zs + best_zl - need_bytes - 256) & ~3;
    if (gps_ifd_off < best_zs + 128) gps_ifd_off = (best_zs + 128 + 3) & ~3;
    int pay_off = gps_ifd_off + gps_ifd_bytes;
    int new_ifd0_off = pay_off + gps_pay_bytes;

    uint32_t lat_d = 0, lat_m = 0, lat_s100 = 0;
    uint32_t lon_d = 0, lon_m = 0, lon_s100 = 0;
    exif_e5_to_dms(gps->lat_e5, &lat_d, &lat_m, &lat_s100);
    exif_e5_to_dms(gps->lon_e5, &lon_d, &lon_m, &lon_s100);
    uint32_t alt_abs = (uint32_t)(gps->alt_m < 0 ? -gps->alt_m : gps->alt_m);

    uint8_t *gp = buf + tiff_base + gps_ifd_off;
    exif_w16(gp, (uint16_t)gps_cnt, le);
    uint8_t *ge = gp + 2;
    int cur_pay = pay_off;

    /* 0x0000 GPSVersionID = 2.3.0.0 */
    exif_w16(ge + 0, 0x0000u, le); exif_w16(ge + 2, 1u, le); exif_w32(ge + 4, 4u, le);
    ge[8] = 2u; ge[9] = 3u; ge[10] = 0u; ge[11] = 0u; ge += 12;

    /* 0x0001 GPSLatitudeRef = "N\0" or "S\0" */
    exif_w16(ge + 0, 0x0001u, le); exif_w16(ge + 2, 2u, le); exif_w32(ge + 4, 2u, le);
    ge[8] = (uint8_t)(gps->lat_e5 >= 0 ? 'N' : 'S'); ge[9] = 0u; ge[10] = 0u; ge[11] = 0u; ge += 12;

    /* 0x0002 GPSLatitude = 3 RATIONALs */
    exif_w16(ge + 0, 0x0002u, le); exif_w16(ge + 2, 5u, le); exif_w32(ge + 4, 3u, le); exif_w32(ge + 8, (uint32_t)cur_pay, le); ge += 12;
    exif_w32(buf + tiff_base + cur_pay +  0, lat_d, le);    exif_w32(buf + tiff_base + cur_pay +  4, 1u, le);
    exif_w32(buf + tiff_base + cur_pay +  8, lat_m, le);    exif_w32(buf + tiff_base + cur_pay + 12, 1u, le);
    exif_w32(buf + tiff_base + cur_pay + 16, lat_s100, le); exif_w32(buf + tiff_base + cur_pay + 20, 100u, le);
    cur_pay += 24;

    /* 0x0003 GPSLongitudeRef = "E\0" or "W\0" */
    exif_w16(ge + 0, 0x0003u, le); exif_w16(ge + 2, 2u, le); exif_w32(ge + 4, 2u, le);
    ge[8] = (uint8_t)(gps->lon_e5 >= 0 ? 'E' : 'W'); ge[9] = 0u; ge[10] = 0u; ge[11] = 0u; ge += 12;

    /* 0x0004 GPSLongitude = 3 RATIONALs */
    exif_w16(ge + 0, 0x0004u, le); exif_w16(ge + 2, 5u, le); exif_w32(ge + 4, 3u, le); exif_w32(ge + 8, (uint32_t)cur_pay, le); ge += 12;
    exif_w32(buf + tiff_base + cur_pay +  0, lon_d, le);    exif_w32(buf + tiff_base + cur_pay +  4, 1u, le);
    exif_w32(buf + tiff_base + cur_pay +  8, lon_m, le);    exif_w32(buf + tiff_base + cur_pay + 12, 1u, le);
    exif_w32(buf + tiff_base + cur_pay + 16, lon_s100, le); exif_w32(buf + tiff_base + cur_pay + 20, 100u, le);
    cur_pay += 24;

    /* 0x0005 GPSAltitudeRef = 0 (above sea level) or 1 (below) */
    exif_w16(ge + 0, 0x0005u, le); exif_w16(ge + 2, 1u, le); exif_w32(ge + 4, 1u, le);
    ge[8] = (uint8_t)(gps->alt_m < 0 ? 1u : 0u); ge[9] = 0u; ge[10] = 0u; ge[11] = 0u; ge += 12;

    /* 0x0006 GPSAltitude = 1 RATIONAL */
    exif_w16(ge + 0, 0x0006u, le); exif_w16(ge + 2, 5u, le); exif_w32(ge + 4, 1u, le); exif_w32(ge + 8, (uint32_t)cur_pay, le); ge += 12;
    exif_w32(buf + tiff_base + cur_pay + 0, alt_abs, le); exif_w32(buf + tiff_base + cur_pay + 4, 1u, le);
    cur_pay += 8;

    /* 0x0007 GPSTimeStamp = 3 RATIONALs (UTC HH, MM, SS) */
    if (have_time) {
        exif_w16(ge + 0, 0x0007u, le); exif_w16(ge + 2, 5u, le); exif_w32(ge + 4, 3u, le); exif_w32(ge + 8, (uint32_t)cur_pay, le); ge += 12;
        exif_w32(buf + tiff_base + cur_pay +  0, (uint32_t)hh, le); exif_w32(buf + tiff_base + cur_pay +  4, 1u, le);
        exif_w32(buf + tiff_base + cur_pay +  8, (uint32_t)mm, le); exif_w32(buf + tiff_base + cur_pay + 12, 1u, le);
        exif_w32(buf + tiff_base + cur_pay + 16, (uint32_t)ss, le); exif_w32(buf + tiff_base + cur_pay + 20, 1u, le);
        cur_pay += 24;
    }

    /* 0x0012 GPSMapDatum = "WGS-84\0" */
    exif_w16(ge + 0, 0x0012u, le); exif_w16(ge + 2, 2u, le); exif_w32(ge + 4, 7u, le); exif_w32(ge + 8, (uint32_t)cur_pay, le); ge += 12;
    memcpy(buf + tiff_base + cur_pay, "WGS-84\0", 7);
    cur_pay += 8;

    /* 0x001D GPSDateStamp = "YYYY:MM:DD\0" */
    if (have_date) {
        exif_w16(ge + 0, 0x001Du, le); exif_w16(ge + 2, 2u, le); exif_w32(ge + 4, 11u, le); exif_w32(ge + 8, (uint32_t)cur_pay, le); ge += 12;
        memcpy(buf + tiff_base + cur_pay, gdate, 11);
        cur_pay += 12;
    }
    exif_w32(ge, 0u, le); /* End of GPSInfo IFD */

    /* Link 0x8825 from IFD0 (either update existing pointer or relocate IFD0 into cave preserving IFD1 thumbnail) */
    if (gps_ptr_off >= 0) {
        exif_w32(buf + tiff_base + gps_ptr_off, (uint32_t)gps_ifd_off, le);
    } else {
        uint8_t ifd0_ents[64 * 12];
        int n0 = (int)ifd0_cnt;
        memcpy(ifd0_ents, buf + tiff_base + ifd0_off + 2u, (uint32_t)(n0 * 12));
        uint8_t gps_ent[12];
        exif_w16(gps_ent + 0, 0x8825u, le);
        exif_w16(gps_ent + 2, 4u, le);
        exif_w32(gps_ent + 4, 1u, le);
        exif_w32(gps_ent + 8, (uint32_t)gps_ifd_off, le);
        int ins = n0;
        for (int i = 0; i < n0; i++) {
            if (exif_r16(ifd0_ents + i * 12, le) > 0x8825u) { ins = i; break; }
        }
        for (int i = n0; i > ins; i--) memcpy(ifd0_ents + i * 12, ifd0_ents + (i - 1) * 12, 12);
        memcpy(ifd0_ents + ins * 12, gps_ent, 12);
        n0++;

        uint8_t *dst0 = buf + tiff_base + new_ifd0_off;
        exif_w16(dst0, (uint16_t)n0, le);
        memcpy(dst0 + 2, ifd0_ents, (uint32_t)(n0 * 12));
        exif_w32(dst0 + 2 + n0 * 12, next_ifd_off, le);
        exif_w32(buf + tiff_base + 4, (uint32_t)new_ifd0_off, le);
    }
    return 1;
}

#ifndef HOST_PREVIEW
static uint8_t g_exif_io[73728];

/* Strictly 1ms in-place JPEG EXIF patcher: overwrites ONLY the first 64KB APP1 header,
 * NEVER creates .tmp, NEVER copies the 3-10MB JPEG body, NEVER renames! */
static int exif_patch_jpeg_file(const char *path, uint32_t focal_x10, uint32_t focal35,
                                uint32_t fnum_x100, const char *lens_model, const GpsState *gps,
                                uint32_t utc_epoch, uint32_t local_epoch, const char *local_dt) {
    long fd = sc3(SYS_OPEN, (long)path, O_RDWR, 0);
    if (fd < 0) return -1;
    long head_n = sc3(SYS_READ, fd, (long)g_exif_io, 65536);
    if (head_n < 32) { sc1(SYS_CLOSE, fd); return -1; }

    int dirty = 0;
    if (focal_x10 || focal35 || fnum_x100 || (lens_model && lens_model[0])) {
        int new_head = exif_patch_app1_buf(g_exif_io, (int)head_n, (int)sizeof(g_exif_io),
                                           focal_x10, focal35, fnum_x100, lens_model);
        if (new_head == (int)head_n) dirty = 1;
    }
    if (exif_patch_gps_app1_buf(g_exif_io, (int)head_n, gps, utc_epoch, local_dt)) dirty = 1;
    int ok = (dirty &&
              sc3(SYS_LSEEK, fd, 0, 0) == 0 &&
              write_all((int)fd, g_exif_io, (uint32_t)head_n) == 0);
    sc1(SYS_CLOSE, fd);
    if (ok && local_epoch >= 1704067200u) {
        int32_t tv[4] = { (int32_t)local_epoch, 0, (int32_t)local_epoch, 0 };
        sc2(SYS_UTIMES, (long)path, (long)tv);
    }
    return ok ? 0 : -1;
}

/* Strictly in-place EXIF patcher for Samsung SRW (TIFF) RAW files — never alters file size or offsets */
static int exif_patch_srw_file(const char *path, uint32_t focal_x10, uint32_t focal35,
                               uint32_t fnum_x100, const char *lens_model,
                               uint32_t local_epoch, const char *local_dt) {
    long fd = sc3(SYS_OPEN, (long)path, O_RDWR, 0);
    if (fd < 0) return -1;
    long n = sc3(SYS_READ, fd, (long)g_exif_io, 65536);
    if (n < 32) { sc1(SYS_CLOSE, fd); return -1; }
    int le = (g_exif_io[0] == 'I' && g_exif_io[1] == 'I') ? 1 :
             ((g_exif_io[0] == 'M' && g_exif_io[1] == 'M') ? 0 : -1);
    if (le < 0 || exif_r16(g_exif_io + 2, le) != 42u) { sc1(SYS_CLOSE, fd); return -1; }

    int dirty = 0;
    if (local_dt && local_dt[0] >= '2') {
        if (exif_patch_datetime_tiff(g_exif_io, (int)n, local_dt)) dirty = 1;
    }

    uint32_t ifd0_off = exif_r32(g_exif_io + 4, le);
    if (ifd0_off + 2u > (uint32_t)n) { sc1(SYS_CLOSE, fd); return -1; }
    uint16_t ifd0_cnt = exif_r16(g_exif_io + ifd0_off, le);
    if (ifd0_off + 2u + (uint32_t)ifd0_cnt * 12u > (uint32_t)n) { sc1(SYS_CLOSE, fd); return -1; }

    uint32_t exif_ifd_off = 0;
    for (int i = 0; i < (int)ifd0_cnt; i++) {
        int eoff = (int)ifd0_off + 2 + i * 12;
        if (exif_r16(g_exif_io + eoff, le) == 0x8769u) {
            exif_ifd_off = exif_r32(g_exif_io + eoff + 8, le);
            break;
        }
    }
    if (exif_ifd_off && exif_ifd_off + 2u <= (uint32_t)n) {
        uint16_t ecnt = exif_r16(g_exif_io + exif_ifd_off, le);
        if (exif_ifd_off + 2u + (uint32_t)ecnt * 12u <= (uint32_t)n) {
            int lm_len = (lens_model && lens_model[0]) ? (str_len(lens_model) + 1) : 0;
            for (int i = 0; i < (int)ecnt; i++) {
                int eoff = (int)exif_ifd_off + 2 + i * 12;
                uint16_t tag = exif_r16(g_exif_io + eoff, le);
                uint16_t typ = exif_r16(g_exif_io + eoff + 2, le);
                uint32_t cnt = exif_r32(g_exif_io + eoff + 4, le);
                uint32_t val = exif_r32(g_exif_io + eoff + 8, le);
                if (tag == 0x829Du && fnum_x100 > 0 && typ == 5u && cnt == 1u && val + 8u <= (uint32_t)n) {
                    exif_w32(g_exif_io + val, fnum_x100, le);
                    exif_w32(g_exif_io + val + 4, 100u, le);
                    dirty = 1;
                } else if (tag == 0x920Au && focal_x10 > 0 && typ == 5u && cnt == 1u && val + 8u <= (uint32_t)n) {
                    exif_w32(g_exif_io + val, focal_x10, le);
                    exif_w32(g_exif_io + val + 4, 10u, le);
                    dirty = 1;
                } else if (tag == 0xA405u && focal35 > 0 && typ == 3u && cnt == 1u) {
                    g_exif_io[eoff + 8] = 0; g_exif_io[eoff + 9] = 0;
                    g_exif_io[eoff + 10] = 0; g_exif_io[eoff + 11] = 0;
                    exif_w16(g_exif_io + eoff + 8, (uint16_t)focal35, le);
                    dirty = 1;
                } else if (tag == 0xA434u && lm_len > 0 && typ == 2u && (int)cnt >= lm_len && val + cnt <= (uint32_t)n) {
                    memset(g_exif_io + val, 0, cnt);
                    memcpy(g_exif_io + val, lens_model, (uint32_t)lm_len);
                    dirty = 1;
                }
            }
        }
    }
    if (dirty && sc3(SYS_LSEEK, fd, 0, 0) == 0) {
        write_all((int)fd, g_exif_io, (uint32_t)n);
    }
    sc1(SYS_CLOSE, fd);
    if (dirty && local_epoch >= 1704067200u) {
        int32_t tv[4] = { (int32_t)local_epoch, 0, (int32_t)local_epoch, 0 };
        sc2(SYS_UTIMES, (long)path, (long)tv);
    }
    return dirty ? 0 : -1;
}

static int str_cmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (int)(uint8_t)*a - (int)(uint8_t)*b;
}

static int str_ends_ci(const char *s, const char *suf) {
    int sl = str_len(s), fl = str_len(suf);
    if (sl < fl) return 0;
    for (int i = 0; i < fl; i++) {
        char a = s[sl - fl + i], b = suf[i];
        if (a >= 'a' && a <= 'z') a = (char)(a - 32);
        if (b >= 'a' && b <= 'z') b = (char)(b - 32);
        if (a != b) return 0;
    }
    return 1;
}

static int find_max_dirent(const char *dir_path, const char *ext1, const char *ext2, char *best, int maxlen) {
    long fd = sc3(SYS_OPEN, (long)dir_path, O_RDONLY, 0);
    if (fd < 0) return 0;
    best[0] = 0;
    uint8_t dbuf[2048];
    while (1) {
        long n = sc3(SYS_GETDENTS64, fd, (long)dbuf, sizeof(dbuf));
        if (n <= 0) break;
        int off = 0;
        while (off < (int)n) {
            uint16_t reclen = *(uint16_t *)(dbuf + off + 16);
            if (reclen < 20) break;
            const char *name = (const char *)(dbuf + off + 19);
            if (name[0] != '.' && !str_ends_ci(name, "MFILM")) {
                int match = 1;
                if (ext1) match = str_ends_ci(name, ext1) || (ext2 && str_ends_ci(name, ext2));
                if (match && (!best[0] || str_cmp(name, best) > 0)) {
                    str_copy(best, name, maxlen);
                }
            }
            off += reclen;
        }
    }
    sc1(SYS_CLOSE, fd);
    return best[0] != 0;
}

static int find_latest_jpgs(const char *dir_path, char out_paths[][64], int max_n) {
    long fd = sc3(SYS_OPEN, (long)dir_path, O_RDONLY, 0);
    if (fd < 0 || max_n <= 0) return 0;
    int count = 0;
    uint8_t dbuf[2048];
    while (1) {
        long n = sc3(SYS_GETDENTS64, fd, (long)dbuf, sizeof(dbuf));
        if (n <= 0) break;
        int off = 0;
        while (off < (int)n) {
            uint16_t reclen = *(uint16_t *)(dbuf + off + 16);
            if (reclen < 20) break;
            const char *name = (const char *)(dbuf + off + 19);
            if (name[0] != '.' && str_ends_ci(name, ".JPG")) {
                char full[64];
                str_copy(full, dir_path, sizeof(full));
                str_cat(full, "/", sizeof(full));
                str_cat(full, name, sizeof(full));
                if (count < max_n) {
                    str_copy(out_paths[count++], full, 64);
                } else {
                    int min_i = 0;
                    for (int i = 1; i < max_n; i++) {
                        if (str_cmp(out_paths[i], out_paths[min_i]) < 0) min_i = i;
                    }
                    if (str_cmp(full, out_paths[min_i]) > 0) str_copy(out_paths[min_i], full, 64);
                }
            }
            off += reclen;
        }
    }
    sc1(SYS_CLOSE, fd);
    /* Sort ascending so frame 1 is oldest of the batch, frame N is newest */
    for (int i = 0; i < count; i++) {
        for (int j = i + 1; j < count; j++) {
            if (str_cmp(out_paths[j], out_paths[i]) < 0) {
                char tmp[64];
                str_copy(tmp, out_paths[i], 64);
                str_copy(out_paths[i], out_paths[j], 64);
                str_copy(out_paths[j], tmp, 64);
            }
        }
    }
    return count;
}

static int roll_parse_num_from_name(const char *name) {
    /* Expects "R018_003.JPG" -> 18 */
    if (!name || (name[0] != 'R' && name[0] != 'r')) return 0;
    if (name[1] < '0' || name[1] > '9' || name[2] < '0' || name[2] > '9' || name[3] < '0' || name[3] > '9') return 0;
    if (name[4] != '_') return 0;
    return (name[1] - '0') * 100 + (name[2] - '0') * 10 + (name[3] - '0');
}

static void roll_load_sidecar(RollArchiveEntry *e) {
    if (!e || e->roll_num <= 0) return;
    char spath[80], r3[4];
    fmt_3digit(e->roll_num, r3);
    str_copy(spath, "/mnt/mmc/DCIM/100MFILM/R", sizeof(spath));
    str_cat(spath, r3, sizeof(spath));
    str_cat(spath, ".TXT", sizeof(spath));
    long fd = sc3(SYS_OPEN, (long)spath, O_RDONLY, 0);
    if (fd < 0) return;
    char buf[256];
    long n = sc3(SYS_READ, fd, (long)buf, (long)(sizeof(buf) - 1));
    sc1(SYS_CLOSE, fd);
    if (n <= 0) return;
    buf[n] = 0;
    for (int i = 0; i < (int)n; i++) {
        if (i == 0 || buf[i - 1] == '\n' || buf[i - 1] == '\r') {
            int eq = i;
            while (eq < (int)n && buf[eq] != '=' && buf[eq] != '\n') eq++;
            if (eq >= (int)n || buf[eq] != '=') continue;
            int end = eq + 1;
            while (end < (int)n && buf[end] != '\n' && buf[end] != '\r') end++;
            char val[40];
            int vl = end - (eq + 1);
            if (vl >= (int)sizeof(val)) vl = (int)sizeof(val) - 1;
            for (int k = 0; k < vl; k++) val[k] = buf[eq + 1 + k];
            val[vl] = 0;
            int kl = eq - i;
            if (kl == 5 && buf[i]=='S' && buf[i+1]=='T' && buf[i+2]=='O' && buf[i+3]=='C' && buf[i+4]=='K')
                str_copy(e->stock_name, val, sizeof(e->stock_name));
            else if (kl == 9 && buf[i]=='S' && buf[i+1]=='T' && buf[i+5]=='_' && buf[i+6]=='I')
                e->stock_idx = (int)gps_parse_int(val);
            else if (kl == 4 && buf[i]=='D' && buf[i+1]=='A' && buf[i+2]=='T' && buf[i+3]=='E')
                str_copy(e->date_str, val, sizeof(e->date_str));
            else if (kl == 4 && buf[i]=='L' && buf[i+1]=='E' && buf[i+2]=='N' && buf[i+3]=='S')
                str_copy(e->lens_str, val, sizeof(e->lens_str));
            else if (kl == 3 && buf[i]=='G' && buf[i+1]=='P' && buf[i+2]=='S')
                str_copy(e->gps_str, val, sizeof(e->gps_str));
        }
    }
}

static void roll_write_sidecar(int roll_num, int stock_idx) {
    if (roll_num <= 0) return;
    char spath[80], r3[4], nb[12], body[256];
    fmt_3digit(roll_num, r3);
    str_copy(spath, "/mnt/mmc/DCIM/100MFILM/R", sizeof(spath));
    str_cat(spath, r3, sizeof(spath));
    str_cat(spath, ".TXT", sizeof(spath));

    int si = (stock_idx > 0 && stock_idx < FILM_STOCK_COUNT) ? stock_idx : 1;
    str_copy(body, "STOCK=", sizeof(body));
    str_cat(body, FILM_STOCKS[si].name, sizeof(body));
    str_cat(body, "\nSTOCK_IDX=", sizeof(body));
    int_to_str(si, nb); str_cat(body, nb, sizeof(body));

    uint32_t utc_ep = gps_current_utc_epoch();
    if (utc_ep >= 1704067200u) {
        int tz_h = gps_tz_hours(g_gps.fix ? g_gps.lat_e5 : g_gps_last_lat_e5,
                                g_gps.fix ? g_gps.lon_e5 : g_gps_last_lon_e5);
        int32_t d = tz_h * 3600;
        uint32_t loc_ep = (d >= 0) ? (utc_ep + (uint32_t)d) : (utc_ep - (uint32_t)(-d));
        char dt[20];
        gps_format_exif_dt(loc_ep, dt);
        dt[4] = '-'; dt[7] = '-'; dt[16] = 0; /* "YYYY-MM-DD HH:MM" */
        str_cat(body, "\nDATE=", sizeof(body));
        str_cat(body, dt, sizeof(body));
    }
    if (g_lens_active_idx >= 0) {
        char lm[48];
        exif_build_lens_model(lm, sizeof(lm));
        if (lm[0]) {
            str_cat(body, "\nLENS=", sizeof(body));
            str_cat(body, lm, sizeof(body));
        }
    }
    if (g_gps.fix && (g_gps.lat_e5 != 0 || g_gps.lon_e5 != 0)) {
        char la[16], lo[16];
        gps_fmt_coord(g_gps.lat_e5, 'N', 'S', la, sizeof(la));
        gps_fmt_coord(g_gps.lon_e5, 'E', 'W', lo, sizeof(lo));
        str_cat(body, "\nGPS=", sizeof(body));
        str_cat(body, la, sizeof(body));
        str_cat(body, " ", sizeof(body));
        str_cat(body, lo, sizeof(body));
    }
    str_cat(body, "\n", sizeof(body));
    long fd = sc3(SYS_OPEN, (long)spath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        write_all((int)fd, body, (uint32_t)str_len(body));
        sc1(SYS_CLOSE, fd);
    }
}

/* Scan /mnt/mmc/DCIM/100MFILM and group developed prints by Roll number (newest roll first!) */
static void scan_film_rolls(void) {
    g_roll_arch_cnt = 0;
    for (int i = 0; i < 3; i++) { g_roll_thumb_id[i] = -1; g_roll_thumb_w[i] = 0; }
    long fd = sc3(SYS_OPEN, (long)"/mnt/mmc/DCIM/100MFILM", O_RDONLY, 0);
    if (fd < 0) return;
    uint8_t dbuf[2048];
    while (1) {
        long n = sc3(SYS_GETDENTS64, fd, (long)dbuf, sizeof(dbuf));
        if (n <= 0) break;
        int off = 0;
        while (off < (int)n) {
            uint16_t reclen = *(uint16_t *)(dbuf + off + 16);
            if (reclen < 20) break;
            const char *name = (const char *)(dbuf + off + 19);
            if (name[0] != '.' && str_ends_ci(name, ".JPG")) {
                int rnum = roll_parse_num_from_name(name);
                if (rnum <= 0) rnum = 1;
                int slot = -1;
                for (int k = 0; k < g_roll_arch_cnt; k++) {
                    if (g_roll_arch[k].roll_num == rnum) { slot = k; break; }
                }
                if (slot < 0) {
                    if (g_roll_arch_cnt < ROLL_ARCH_MAX) {
                        slot = g_roll_arch_cnt++;
                        memset(&g_roll_arch[slot], 0, sizeof(RollArchiveEntry));
                        g_roll_arch[slot].roll_num = rnum;
                    } else {
                        /* Evict oldest (smallest roll_num) if newer roll found */
                        int min_k = 0;
                        for (int k = 1; k < ROLL_ARCH_MAX; k++) {
                            if (g_roll_arch[k].roll_num < g_roll_arch[min_k].roll_num) min_k = k;
                        }
                        if (rnum > g_roll_arch[min_k].roll_num) {
                            slot = min_k;
                            memset(&g_roll_arch[slot], 0, sizeof(RollArchiveEntry));
                            g_roll_arch[slot].roll_num = rnum;
                        }
                    }
                }
                if (slot >= 0) {
                    g_roll_arch[slot].frame_count++;
                    char full[80];
                    str_copy(full, "/mnt/mmc/DCIM/100MFILM/", sizeof(full));
                    str_cat(full, name, sizeof(full));
                    if (!g_roll_arch[slot].cover_path[0] || str_cmp(full, g_roll_arch[slot].cover_path) > 0) {
                        str_copy(g_roll_arch[slot].cover_path, full, sizeof(g_roll_arch[slot].cover_path));
                    }
                }
            }
            off += reclen;
        }
    }
    sc1(SYS_CLOSE, fd);

    /* Sort rolls descending (newest roll # first) */
    for (int i = 0; i < g_roll_arch_cnt; i++) {
        for (int j = i + 1; j < g_roll_arch_cnt; j++) {
            if (g_roll_arch[j].roll_num > g_roll_arch[i].roll_num) {
                RollArchiveEntry tmp = g_roll_arch[i];
                g_roll_arch[i] = g_roll_arch[j];
                g_roll_arch[j] = tmp;
            }
        }
    }
    for (int i = 0; i < g_roll_arch_cnt; i++) roll_load_sidecar(&g_roll_arch[i]);
}

static void scan_developed_prints(int roll_num);

static void open_roll_viewer(int arch_idx) {
    if (arch_idx < 0 || arch_idx >= g_roll_arch_cnt) return;
    g_view_roll_idx = arch_idx;
    g_view_roll_num = g_roll_arch[arch_idx].roll_num;
    scan_developed_prints(g_view_roll_num);
    g_prints_idx = 0;
    g_prints_loaded_idx = -1;
    prints_reset_zoom();
}

static uint32_t mt_isqrt(uint32_t n) {
    uint32_t x = n, y = (x + 1u) >> 1;
    while (y < x) { x = y; y = (x + udiv32(n, x, NULL)) >> 1; }
    return x;
}

static void scan_developed_prints(int roll_num) {
    g_prints_count = 0;
    g_prints_idx = 0;
    g_prints_loaded_idx = -1;
    int all_mode = (roll_num <= 0);
    char prefix[8], r3[4];
    if (!all_mode) {
        fmt_3digit(roll_num, r3);
        prefix[0] = 'R'; prefix[1] = r3[0]; prefix[2] = r3[1]; prefix[3] = r3[2]; prefix[4] = '_'; prefix[5] = 0;
    }

    for (int pass = (all_mode ? 1 : 0); pass < 2 && g_prints_count == 0; pass++) {
        long fd = sc3(SYS_OPEN, (long)"/mnt/mmc/DCIM/100MFILM", O_RDONLY, 0);
        if (fd < 0) return;
        uint8_t dbuf[2048];
        while (1) {
            long n = sc3(SYS_GETDENTS64, fd, (long)dbuf, sizeof(dbuf));
            if (n <= 0) break;
            int off = 0;
            while (off < (int)n) {
                uint16_t reclen = *(uint16_t *)(dbuf + off + 16);
                if (reclen < 20) break;
                const char *name = (const char *)(dbuf + off + 19);
                if (name[0] != '.' && str_ends_ci(name, ".JPG")) {
                    int ok = 1;
                    if (pass == 0) {
                        for (int k = 0; k < 5; k++) if (name[k] != prefix[k]) { ok = 0; break; }
                    }
                    if (ok) {
                        char full[80];
                        str_copy(full, "/mnt/mmc/DCIM/100MFILM/", sizeof(full));
                        str_cat(full, name, sizeof(full));
                        if (g_prints_count < PRINTS_MAX) {
                            str_copy(g_prints_files[g_prints_count++], full, 80);
                        } else if (all_mode) {
                            /* Keep the newest PRINTS_MAX developed photos */
                            int min_i = 0;
                            for (int k = 1; k < PRINTS_MAX; k++) {
                                if (str_cmp(g_prints_files[k], g_prints_files[min_i]) < 0) min_i = k;
                            }
                            if (str_cmp(full, g_prints_files[min_i]) > 0) str_copy(g_prints_files[min_i], full, 80);
                        }
                    }
                }
                off += reclen;
            }
        }
        sc1(SYS_CLOSE, fd);
    }
    /* Sort: descending (newest first) in gallery-all mode, ascending (frame 1..N) for a single roll */
    for (int i = 0; i < g_prints_count; i++) {
        for (int j = i + 1; j < g_prints_count; j++) {
            int swap = all_mode ? (str_cmp(g_prints_files[j], g_prints_files[i]) > 0)
                                : (str_cmp(g_prints_files[j], g_prints_files[i]) < 0);
            if (swap) {
                char tmp[80];
                str_copy(tmp, g_prints_files[i], 80);
                str_copy(g_prints_files[i], g_prints_files[j], 80);
                str_copy(g_prints_files[j], tmp, 80);
            }
        }
    }
}

static int find_recent_stems(const char *dir_path, const char *after_stem, char stems[6][64]) {
    long fd = sc3(SYS_OPEN, (long)dir_path, O_RDONLY, 0);
    if (fd < 0) return 0;
    int count = 0;
    uint8_t dbuf[2048];
    while (1) {
        long n = sc3(SYS_GETDENTS64, fd, (long)dbuf, sizeof(dbuf));
        if (n <= 0) break;
        int off = 0;
        while (off < (int)n) {
            uint16_t reclen = *(uint16_t *)(dbuf + off + 16);
            if (reclen < 20) break;
            const char *name = (const char *)(dbuf + off + 19);
            if (name[0] != '.' && (str_ends_ci(name, ".JPG") || str_ends_ci(name, ".SRW"))) {
                char stem[64];
                str_copy(stem, dir_path, sizeof(stem));
                str_cat(stem, "/", sizeof(stem));
                str_cat(stem, name, sizeof(stem));
                int sl = str_len(stem);
                if (sl > 4) stem[sl - 4] = 0;
                if (!after_stem[0] || str_cmp(stem, after_stem) > 0) {
                    int dup = 0;
                    for (int i = 0; i < count; i++) {
                        if (str_equal(stems[i], stem)) { dup = 1; break; }
                    }
                    if (!dup) {
                        if (!after_stem[0]) {
                            /* First shot since boot: keep only the single newest stem */
                            if (count == 0 || str_cmp(stem, stems[0]) > 0) {
                                str_copy(stems[0], stem, 64);
                                count = 1;
                            }
                        } else if (count < 6) {
                            str_copy(stems[count++], stem, 64);
                        } else {
                            /* Keep the 6 newest stems */
                            int min_i = 0;
                            for (int i = 1; i < 6; i++) {
                                if (str_cmp(stems[i], stems[min_i]) < 0) min_i = i;
                            }
                            if (str_cmp(stem, stems[min_i]) > 0) str_copy(stems[min_i], stem, 64);
                        }
                    }
                }
            }
            off += reclen;
        }
    }
    sc1(SYS_CLOSE, fd);
    return count;
}

typedef struct {
    int32_t count;
    char    stems[6][64];
} ExifStampReply;

static long start_exif_stamp(int xfd, int *out_fd) {
    gps_poll_file(); /* Refresh latest ESP32 GPS/BeiDou fix & satellite clock right before stamping */
    int do_lens = (g_lens_active_idx >= 0);
    int do_gps  = (g_gps.fix && (g_gps.lat_e5 != 0 || g_gps.lon_e5 != 0));
    uint32_t utc_ep = gps_current_utc_epoch();
    int do_time = (utc_ep >= 1704067200u);
    int do_roll = (g_film_active_idx > 0);

    uint32_t focal_x10 = do_lens ? parse_decimal_scaled(g_lens_focal, 10u) : 0u;
    uint32_t focal35 = (focal_x10 > 0) ? udiv32(focal_x10 * 15u + 50u, 100u, NULL) : 0u;
    uint32_t fnum_x100 = do_lens ? parse_decimal_scaled(g_lens_ap, 100u) : 0u;
    char lens_model[48];
    lens_model[0] = 0;
    if (do_lens) exif_build_lens_model(lens_model, sizeof(lens_model));
    if (!focal_x10 && !fnum_x100 && !lens_model[0]) do_lens = 0;
    if (!do_lens && !do_gps && !do_time && !do_roll) return 0;

    uint32_t local_ep = 0u;
    char local_dt[20];
    local_dt[0] = 0;
    if (do_time) {
        int32_t delta;
        if (g_phone_tz_valid) {
            delta = g_phone_tz_min * 60;
        } else {
            int32_t tz_lat = do_gps ? g_gps.lat_e5 : g_gps_last_lat_e5;
            int32_t tz_lon = do_gps ? g_gps.lon_e5 : g_gps_last_lon_e5;
            delta = gps_tz_hours(tz_lat, tz_lon) * 3600;
        }
        local_ep = (delta >= 0) ? (utc_ep + (uint32_t)delta) : (utc_ep - (uint32_t)(-delta));
        gps_format_exif_dt(local_ep, local_dt);
    }

    GpsState gps_snap = g_gps;
    int pipefd[2];
    if (sc1(SYS_PIPE, (long)pipefd) < 0) return -1;
    long pid = sc0(SYS_FORK);
    if (pid == 0) {
        sc1(SYS_CLOSE, xfd);
        sc1(SYS_CLOSE, pipefd[0]);
        close_inherited_hw_fds();
        sc3(SYS_SETPRIORITY, 0, 0, 19); /* Lowest CPU priority so shutter/saving NEVER lags */
        ExifStampReply rep;
        memset(&rep, 0, sizeof(rep));
        char folder[32];
        if (find_max_dirent("/mnt/mmc/DCIM", NULL, NULL, folder, sizeof(folder))) {
            char dirp[64] = "/mnt/mmc/DCIM/";
            str_cat(dirp, folder, sizeof(dirp));
            int scnt = find_recent_stems(dirp, g_last_exif_file, rep.stems);
            /* Sort ascending so roll logs frames in chronological order */
            for (int i = 0; i < scnt; i++) {
                for (int j = i + 1; j < scnt; j++) {
                    if (str_cmp(rep.stems[j], rep.stems[i]) < 0) {
                        char tmp[64];
                        str_copy(tmp, rep.stems[i], 64);
                        str_copy(rep.stems[i], rep.stems[j], 64);
                        str_copy(rep.stems[j], tmp, 64);
                    }
                }
            }
            rep.count = scnt;
            if (do_lens || do_gps || do_time) {
                for (int i = 0; i < scnt; i++) {
                    char p_jpg[80], p_srw[80];
                    str_copy(p_jpg, rep.stems[i], sizeof(p_jpg));
                    str_cat(p_jpg, ".JPG", sizeof(p_jpg));
                    str_copy(p_srw, rep.stems[i], sizeof(p_srw));
                    str_cat(p_srw, ".SRW", sizeof(p_srw));
                    exif_patch_jpeg_file(p_jpg, focal_x10, focal35, fnum_x100, lens_model,
                                         do_gps ? &gps_snap : NULL, utc_ep, local_ep, do_time ? local_dt : NULL);
                    if (do_lens || do_time) {
                        exif_patch_srw_file(p_srw, focal_x10, focal35, fnum_x100, lens_model,
                                            local_ep, do_time ? local_dt : NULL);
                    }
                }
            }
        }
        write_all(pipefd[1], &rep, sizeof(rep));
        sc1(SYS_CLOSE, pipefd[1]);
        sc1(SYS_EXIT, 0);
    }
    sc1(SYS_CLOSE, pipefd[1]);
    if (pid > 0) *out_fd = pipefd[0];
    else sc1(SYS_CLOSE, pipefd[0]);
    return pid;
}

/* ---- Freestanding Forked In-Camera Darkroom Worker (develops roll JPGs -> /mnt/mmc/DCIM/100MFILM/) ---- */
static int  g_dr_w_fd = -1;
static int  g_dr_w_cur = 0;
static int  g_dr_w_tot = 1;
static int  g_dr_w_ok = 0;
static int  g_dr_w_avg_ms = 4500;
static int  g_dr_w_pw = 1368;
static int  g_dr_w_ph = 912;
static char g_dr_w_out[32];

static void dr_fill_lum_fit(const uint8_t *rgb, int sw, int sh, uint8_t *dst, int dw, int dh) {
    memset(dst, 255, (uint32_t)(dw * dh)); /* White photographic paper rebate */
    if (sw <= 0 || sh <= 0) return;
    int rw = dw, rh = dh;
    if (sw * dh > sh * dw) {
        rh = (sh * dw) / sw;
        if (rh < 1) rh = 1;
    } else {
        rw = (sw * dh) / sh;
        if (rw < 1) rw = 1;
    }
    int ox = (dw - rw) >> 1;
    int oy = (dh - rh) >> 1;
    for (int y = 0; y < rh; y++) {
        int sy = (y * sh) / rh;
        const uint8_t *srow = &rgb[sy * sw * 3];
        uint8_t *drow = &dst[(oy + y) * dw + ox];
        for (int x = 0; x < rw; x++) {
            int sx = (x * sw) / rw;
            const uint8_t *p = &srow[sx * 3];
            drow[x] = (uint8_t)((p[0] * 77 + p[1] * 150 + p[2] * 29) >> 8);
        }
    }
}

static void dr_send_msg(int stage, int frame_pct, int status) {
    if (g_dr_w_fd < 0) return;
    DarkroomMsg m;
    memset(&m, 0, sizeof(m));
    m.frame_idx = g_dr_w_cur + 1;
    m.total     = g_dr_w_tot;
    m.stage     = stage;
    m.pct       = (g_dr_w_tot > 0) ? ((g_dr_w_cur * 100 + frame_pct) / g_dr_w_tot) : 100;
    if (m.pct > 100) m.pct = 100;
    m.status    = status;
    m.ok_count  = g_dr_w_ok;
    m.avg_ms    = g_dr_w_avg_ms;
    m.print_w   = g_dr_w_pw;
    m.print_h   = g_dr_w_ph;
    str_copy(m.out_name, g_dr_w_out, sizeof(m.out_name));
    write_all(g_dr_w_fd, &m, sizeof(m));
}

static void dr_look_cb(int stage, int pct) {
    dr_send_msg(stage, pct, DR_RUNNING);
}

static long start_darkroom_worker(int xfd, int stock_idx, int roll_num, int *out_fd) {
    static char inputs[ROLL_MAX_FRAMES][64];
    int total = 0;
    g_dr_demo_mode = 0;
    if (g_roll_count > 0) {
        total = (g_roll_count <= ROLL_MAX_FRAMES) ? g_roll_count : ROLL_MAX_FRAMES;
        for (int i = 0; i < total; i++) str_copy(inputs[i], g_roll_files[i], 64);
    } else {
        /* If user hasn't shot on this roll yet, develop up to 3 latest DCIM JPGs so they can test immediately! */
        char folder[32];
        if (find_max_dirent("/mnt/mmc/DCIM", NULL, NULL, folder, sizeof(folder))) {
            char dirp[64] = "/mnt/mmc/DCIM/";
            str_cat(dirp, folder, sizeof(dirp));
            total = find_latest_jpgs(dirp, inputs, 3);
            g_dr_demo_mode = 1;
        }
    }
    if (!g_dr_shm) {
        /* 46 KB MAP_SHARED | MAP_ANONYMOUS buffer shared between darkroom child and UI parent */
        long shm_addr = sc6(SYS_MMAP2, 0, (long)sizeof(DarkroomPreviewBuf), 3, 0x21, -1, 0);
        if ((unsigned long)shm_addr < (unsigned long)-4095L) {
            g_dr_shm = (DarkroomPreviewBuf *)shm_addr;
        }
    }
    if (g_dr_shm) {
        memset(g_dr_shm, 0, sizeof(DarkroomPreviewBuf));
        memset(g_dr_shm->tray_lum, 255, sizeof(g_dr_shm->tray_lum));
    }
    memset(&g_dr, 0, sizeof(g_dr));
    g_dr_dimmed = 0;
    g_dr_ask_stop = 0;
    g_dr_frame_t0 = monotonic_ms();
    if (total <= 0) {
        g_dr.total = 0;
        g_dr.status = DR_ERROR;
        g_dr.stage = DR_STAGE_PREWASH;
        return 0;
    }
    int ps = (g_film_jpg_q >= 0 && g_film_jpg_q < 3) ? g_film_jpg_q : 1;
    g_dr.frame_idx = 1;
    g_dr.total = total;
    g_dr.stage = DR_STAGE_PREWASH;
    g_dr.pct = 0;
    g_dr.avg_ms = (ps == 0) ? 2000 : ((ps == 2) ? 14000 : 4500);
    g_dr.print_w = (ps == 0) ? 684 : ((ps == 2) ? 2736 : 1368);
    g_dr.print_h = (ps == 0) ? 456 : ((ps == 2) ? 1824 : 912);
    g_dr.status = DR_RUNNING;
    darkroom_update_countdown(g_dr_frame_t0);

    int pipefd[2];
    if (sc1(SYS_PIPE, (long)pipefd) < 0) {
        g_dr.status = DR_ERROR;
        return -1;
    }
    long pid = sc0(SYS_FORK);
    if (pid == 0) {
        sc1(SYS_CLOSE, xfd);
        sc1(SYS_CLOSE, pipefd[0]);
        close_inherited_hw_fds();
        sc3(SYS_SETPRIORITY, 0, 0, 10);
        sc2(SYS_MKDIR, (long)"/mnt/mmc/DCIM", 0755);
        sc2(SYS_MKDIR, (long)"/mnt/mmc/DCIM/100MFILM", 0755);

        g_dr_w_fd     = pipefd[1];
        g_dr_w_tot    = total;
        g_dr_w_ok     = 0;
        g_dr_w_avg_ms = g_dr.avg_ms;

        const uint32_t RGB_CAP = (ps == 2) ? (16u * 1024u * 1024u) : (4u * 1024u * 1024u);
        long rgb_addr = sc6(SYS_MMAP2, 0, (long)RGB_CAP, 3, 0x22, -1, 0);
        if ((unsigned long)rgb_addr >= (unsigned long)-4095L) {
            dr_send_msg(DR_STAGE_PREWASH, 0, DR_ERROR);
            sc1(SYS_CLOSE, pipefd[1]);
            sc1(SYS_EXIT, 1);
        }
        uint8_t *rgb = (uint8_t *)rgb_addr;

        char r3[4], f3[4];
        fmt_3digit(roll_num, r3);
        for (int i = 0; i < total; i++) {
            uint32_t f_t0 = monotonic_ms();
            g_dr_w_cur = i;
            fmt_3digit(i + 1, f3);
            g_dr_w_out[0] = 0;
            str_cat(g_dr_w_out, "R", sizeof(g_dr_w_out));
            str_cat(g_dr_w_out, r3, sizeof(g_dr_w_out));
            str_cat(g_dr_w_out, "_", sizeof(g_dr_w_out));
            str_cat(g_dr_w_out, f3, sizeof(g_dr_w_out));
            str_cat(g_dr_w_out, ".JPG", sizeof(g_dr_w_out));

            dr_send_msg(DR_STAGE_PREWASH, 8, DR_RUNNING);

            long fd = sc3(SYS_OPEN, (long)inputs[i], O_RDONLY, 0);
            if (fd < 0) continue;
            long fsz = sc3(SYS_LSEEK, fd, 0, 2); /* SEEK_END */
            sc3(SYS_LSEEK, fd, 0, 0);            /* SEEK_SET */
            if (fsz < 64 || fsz > 16 * 1024 * 1024) {
                sc1(SYS_CLOSE, fd);
                continue;
            }
            long j_addr = sc6(SYS_MMAP2, 0, fsz, 3, 0x22, -1, 0);
            if ((unsigned long)j_addr >= (unsigned long)-4095L) {
                sc1(SYS_CLOSE, fd);
                continue;
            }
            uint8_t *jbuf = (uint8_t *)j_addr;
            int r_ok = (read_all((int)fd, jbuf, (uint32_t)fsz) == 0);
            sc1(SYS_CLOSE, fd);

            char date_str[10];
            date_str[0] = 0;
            if (r_ok && g_film_date_stamp) {
                mfilm_extract_exif_date(jbuf, (uint32_t)fsz, date_str);
            }

            int dw = 0, dh = 0;
            int dec_ok = 0;
            if (r_ok) {
                if (ps == 2) {
                    dec_ok = (jdec_decode_half(jbuf, (uint32_t)fsz, rgb, (int)RGB_CAP, &dw, &dh) == 0);
                    if (!dec_ok) dec_ok = (jdec_decode_quarter(jbuf, (uint32_t)fsz, rgb, (int)RGB_CAP, &dw, &dh) == 0);
                } else {
                    dec_ok = (jdec_decode_quarter(jbuf, (uint32_t)fsz, rgb, (int)RGB_CAP, &dw, &dh) == 0);
                    if (dec_ok && ps == 0) mfilm_downscale_half_rgb(rgb, &dw, &dh);
                }
            }
            sc2(SYS_MUNMAP, j_addr, fsz);
            if (!dec_ok) continue;

            g_dr_w_pw = dw;
            g_dr_w_ph = dh;
            /* Show faint latent image emerging on photographic paper in the red safelight bath */
            if (g_dr_shm) {
                dr_fill_lum_fit(rgb, dw, dh, g_dr_shm->tray_lum, DR_GHOST_W, DR_GHOST_H);
                g_dr_shm->tray_is_final = 0;
                g_dr_shm->tray_has_img  = 1;
            }

            /* Apply M-Film color science, user-configured halation & organic grain */
            g_mfilm_grain_pct = film_grain_pct();
            g_mfilm_hal_pct   = film_hal_pct();
            mfilm_apply_look_rgb(rgb, dw, dh, stock_idx, dr_look_cb);
            if (g_film_date_stamp && date_str[0]) {
                mfilm_stamp_date_rgb(rgb, dw, dh, date_str);
            }

            /* Update tray to full developed print + hang thumbnail on drying line */
            if (g_dr_shm) {
                dr_fill_lum_fit(rgb, dw, dh, g_dr_shm->tray_lum, DR_GHOST_W, DR_GHOST_H);
                g_dr_shm->tray_is_final = 1;
                g_dr_shm->tray_has_img  = 1;
            }
            dr_send_msg(DR_STAGE_FIX, 80, DR_RUNNING);

            char out_path[80];
            str_copy(out_path, "/mnt/mmc/DCIM/100MFILM/", sizeof(out_path));
            str_cat(out_path, g_dr_w_out, sizeof(out_path));
            if (jenc_write_rgb_jpeg(out_path, rgb, dw, dh, film_print_jpeg_q()) == 0) {
                g_dr_w_ok++;
                if (g_dr_shm) {
                    int lim = (g_dr_shm->dry_count < DR_DRY_N) ? (int)g_dr_shm->dry_count : (DR_DRY_N - 1);
                    for (int k = lim; k > 0; k--) {
                        memcpy(g_dr_shm->dry_lum[k], g_dr_shm->dry_lum[k - 1], DR_DRY_W * DR_DRY_H);
                    }
                    dr_fill_lum_fit(rgb, dw, dh, g_dr_shm->dry_lum[0], DR_DRY_W, DR_DRY_H);
                    if (g_dr_shm->dry_count < DR_DRY_N) g_dr_shm->dry_count++;
                }
            }
            int took = (int)(monotonic_ms() - f_t0);
            if (took < 500) took = 500;
            g_dr_w_avg_ms = (i == 0) ? took : ((g_dr_w_avg_ms * 3 + took) >> 2);
            dr_send_msg(DR_STAGE_WASH, 100, DR_RUNNING);
        }

        sc2(SYS_MUNMAP, rgb_addr, (long)RGB_CAP);
        if (g_dr_w_ok > 0) roll_write_sidecar(roll_num, stock_idx);
        g_dr_w_cur = total - 1;
        dr_send_msg(DR_STAGE_DONE, 100, (g_dr_w_ok > 0) ? DR_DONE : DR_ERROR);
        sc1(SYS_CLOSE, pipefd[1]);
        sc1(SYS_EXIT, 0);
    }
    sc1(SYS_CLOSE, pipefd[1]);
    if (pid > 0) *out_fd = pipefd[0];
    else { sc1(SYS_CLOSE, pipefd[0]); g_dr.status = DR_ERROR; }
    return pid;
}
#else
static void scan_film_rolls(void) {}
static void open_roll_viewer(int arch_idx) { (void)arch_idx; }
static uint32_t mt_isqrt(uint32_t n) {
    uint32_t x = n, y = (x + 1u) >> 1;
    while (y < x) { x = y; y = (x + udiv32(n, x, NULL)) >> 1; }
    return x;
}
#endif

static int nx2000_read_pw_switch(void) {
#ifdef HOST_PREVIEW
    return 1;
#else
    long fd = sc3(SYS_OPEN, (long)"/sys/devices/platform/d4keys-polled/pw", O_RDONLY, 0);
    if (fd < 0) return -1;
    char ch = 0;
    long n = sc3(SYS_READ, fd, (long)&ch, 1);
    sc1(SYS_CLOSE, fd);
    if (n <= 0) return -1;
    return (ch == '1') ? 1 : (ch == '0' ? 0 : -1);
#endif
}

/* ---- Main ---- */
void arm_main(void) {
#ifndef HOST_PREVIEW
    /* Close ALL ~50 hardware/DSP/lens/pipe FDs inherited from di-camera-app (fd 3..127) */
    for (int fd = 3; fd < 128; fd++) sc1(SYS_CLOSE, fd);
#endif
    log_msg("[m11] enter arm_main\n");
    X11Conn x;
    int ok = 0;
    for (int tries = 0; tries < 60; tries++) {
        if (x11_connect(&x) == 0) { ok = 1; break; }
        msleep(500);
    }
    if (!ok) { log_msg("[m11] x11_connect failed\n"); sc1(SYS_EXIT, 1); }
    active_xfd = x.fd;
    log_hex("[m11] x11 ok wid=", x.wid);

    CamState st = {
        .ss_val = 128, .ss_other_val = 128, .fno_val = 41, .fno_other_val = 41,
        .iso_auto_max = 4, .iso_auto_max3 = 14, .ev_val = 9, .mode_val = 1,
        .quality_val = 3, .peaking_lvl = 2, .aflamp_val = 1, .qview_val = 0,
        .sound_val = 2, .bat_level = -1, .live_m_ev = -1, .storage_str = "SD READY"
    };
    read_cam_state(&st, 1, 1);
    sync_miso_memory(&st);
    lens_presets_load();
    film_cfg_load();
    roll_cfg_load();
    film_custom_looks_load();
    fotos_write_cam_meta(&st);
    log_hex("[m11] pref_ss=", (uint32_t)st.ss_val);
    log_hex("[m11] pref_fno=", (uint32_t)st.fno_val);
    log_hex("[m11] initial mode=", (uint32_t)st.mode_val);

    int view_mode = VIEW_FULL;
    uint32_t capture_quiet_until = monotonic_ms();
    int page = PAGE_STATUS;
    int menu_page = 0;
    int menu_row = 0;
    int pref_dirty = 0;
    MenuWrites menu_writes = {0};

    /* One-time neutral ISP restore if not already done. Never override user's native Q-View setting! */
#ifndef HOST_PREVIEW
    {
        uint32_t boot_now = monotonic_ms();
        long cfd = sc3(SYS_OPEN, (long)"/mnt/mmc/M11-ISP-CLEAN", O_RDONLY, 0);
        if (cfd >= 0) {
            sc1(SYS_CLOSE, cfd);
        } else {
            st.effect_val = 0;
            st.wb_val = 0;
            queue_menu_write(&menu_writes, 0xb0, 0, boot_now + 350);  /* Effect Mode = Off */
            queue_menu_write(&menu_writes, 0xb8, 0, boot_now + 350);  /* Picture Wizard = Standard */
            queue_menu_write(&menu_writes, 0xec, 0, boot_now + 350);
            queue_menu_write(&menu_writes, 0x11c, 0, boot_now + 350);
            queue_menu_write(&menu_writes, 0x14c, 0, boot_now + 350);
            queue_menu_write(&menu_writes, 0x74, 0, boot_now + 350);  /* WB = Auto */
            long mfd = sc3(SYS_OPEN, (long)"/mnt/mmc/M11-ISP-CLEAN", O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (mfd >= 0) {
                write_all((int)mfd, "OK\n", 3);
                sc1(SYS_CLOSE, mfd);
            }
        }
    }
#endif

    render_page(page, menu_page, &st, menu_row);
    x11_set_geom(&x, x.wid, 0, 0, PANEL_WIDTH, PH);
    x11_blit_full(&x);
    x11_raise(&x, x.wid);
    log_msg("[m11] ready\n");

    struct { int fd; short events; short revents; } pfds[11];
    int ev_dev_idx[11];
    uint16_t ev_role_code[11] = {0};
    pfds[0].fd = x.fd;
    pfds[0].events = POLLIN;
    ev_dev_idx[0] = -1;
    int nfds = 1;
    g_ev1_fd = -1;
    g_ev1_grabbed = 0;
    for (int ei = 0; ei < 10; ei++) {
        char evpath[24] = "/dev/input/event0";
        evpath[16] = (char)('0' + ei);
        long efd = sc3(SYS_OPEN, (long)evpath, O_RDONLY | O_NONBLOCK | O_CLOEXEC, 0);
        if (efd >= 0 && nfds < 11) {
            char dname[48];
            memset(dname, 0, sizeof(dname));
            sc3(SYS_IOCTL, efd, (long)0x80304506u, (long)dname); /* EVIOCGNAME(48) */
            int is_keys = str_equal(dname, "d4-keys");
            int is_poll = str_equal(dname, "d4keys-polled");
            int is_mt = 0;
            if (!is_keys && !is_poll) {
                uint8_t absbits[16];
                memset(absbits, 0, sizeof(absbits));
                /* EVIOCGBIT(EV_ABS=3, 16) = 0x80104523; check ABS_MT_POSITION_X (0x35 = bit 53) */
                if (sc3(SYS_IOCTL, efd, (long)0x80104523u, (long)absbits) >= 0) {
                    if (absbits[0x35 >> 3] & (1u << (0x35 & 7))) is_mt = 1;
                }
            }
            if (!is_keys && !is_poll && !is_mt) {
                sc1(SYS_CLOSE, efd);
                continue;
            }
            log_hex(is_mt ? "[m11] evdev_mt=" : "[m11] evdev=", (uint32_t)ei);
            log_msg(dname);
            log_msg("\n");
            if (is_keys) {
                ev_role_code[nfds] = INPUT_CAMERA_KEYS;
            } else if (is_poll) {
                ev_role_code[nfds] = NX_PLAYBACK;
                g_ev1_fd = (int)efd;
            } else if (is_mt) {
                ev_role_code[nfds] = INPUT_TOUCH_MT; /* Passive read-only MT listener (NEVER EVIOCGRAB!) */
            }
            pfds[nfds].fd = (int)efd;
            pfds[nfds].events = POLLIN;
            ev_dev_idx[nfds] = ei;
            nfds++;
        }
    }
    x11_grab_home_keys(&x, 1);
    g_child_close_cnt = 0;
    for (int k = 1; k < nfds && g_child_close_cnt < 10; k++) {
        g_child_close_fds[g_child_close_cnt++] = pfds[k].fd;
    }
    log_hex("[m11] ev1_grab=", (uint32_t)g_ev1_grabbed);
    uint16_t ev_pb_code = (x.kc_pb >= 8u) ? (uint16_t)(x.kc_pb - 8u) : 0u;
    log_hex("[m11] ev_fds=", (uint32_t)(nfds - 1));
    diag_flush_ram();

    int diag_keys = 0, diag_dirty = 0;
    int boot_raises = 0;
    int sync_hold = 0;
    int ev_dragging = 0;
    int list_dragging = 0, list_press_y = 0, list_start_scroll = 0, list_moved = 0;
    int quick_dragging = 0, quick_press_x = 0, quick_start_scroll = 0, quick_moved = 0;
    int film_dragging = 0, film_press_x = 0, film_last_x = 0, film_drag_start_off = 0, film_vel = 0, film_swiped = 0;
    uint8_t xev_q[64][32];
    int xev_head = 0, xev_count = 0;
    int xev_eof = 0;
    int view_dragging = 0, view_press_x = 0, view_press_y = 0, view_start_px = 0, view_start_py = 0, view_moved = 0;
    /* Passive Multitouch (Protocol A + B) pinch-to-zoom state for PAGE_ROLL_VIEW */
    int mt_slot = 0, mt_proto_b = 0;
    int mt_active[2] = {0, 0}, mt_x[2] = {0, 0}, mt_y[2] = {0, 0};
    int mt_pa_cnt = 0, mt_pa_cur_x = 0, mt_pa_cur_y = 0, mt_pa_has_xy = 0;
    int mt_pa_x[2] = {0, 0}, mt_pa_y[2] = {0, 0};
    int mt_pinching = 0, mt_pinch_dist0 = 0, mt_pinch_zoom0 = 256;
    int32_t mt_pinch_span0 = 2400;
    int gps_dragging = 0, gps_press_x = 0, gps_press_y = 0, gps_moved = 0;
    int32_t gps_start_pan_lon = 0, gps_start_pan_lat = 0;
    uint32_t mt_pinch_cooldown = 0, mt_pinch_last_blit = 0;
    uint32_t last_home_ms = 0;
    uint32_t last_rec_ms = 0;
    uint32_t last_pb_ms = 0;

    unsigned pending_fields = 0;
    CamState target_state = st;
    long parameter_worker = 0;
    long state_worker = 0;
    int state_fd = -1;
    CamState state_baseline = st;
    long shot_worker = 0;
    long mf_worker = 0;
    long exif_worker = 0;
    int exif_fd = -1;
    uint32_t exif_stamp_due = 0;
    long darkroom_worker = 0;
    int darkroom_fd = -1;
    uint32_t darkroom_anim_due = 0;
    uint32_t film_anim_due = 0;
    uint32_t post_shot_guard_until = 0, post_shot_next_raise = 0;
    int shot_in_film_page = 0;
    int shutter_held = 0;
    int fotos_pause_armed = 0;
    int pw_seen_on = 0, pw_off_streak = 0;
    int ev_worker_active = 0;
    uint32_t commit_due = 0, diag_due = 0;
    uint32_t started = monotonic_ms();
    uint32_t pw_poll_due = started + 500u;
    syscfg_load_and_inject(&st, &menu_writes, started);
    film_sync_qview_hw(&st, &menu_writes, started);
    if (menu_writes.count > 0) flush_menu_writes(&menu_writes, 0, st.mode_val);
    uint32_t last_suspend = suspend_offset(started);
    uint32_t refresh_at = started + 1500;
    uint32_t battery_due = started + 20000;
    uint32_t storage_due = started + 60000;
    uint32_t gps_due = started + 1000;
    uint32_t esp_sleep_toast_until = 0;
    uint32_t gps_search_pulse_until = 0;
    gps_poll_file();
    while (1) {
        uint32_t now = monotonic_ms();
        uint32_t slept = suspend_offset(now);
        if ((int32_t)(slept - last_suspend) > 1500) {
            log_msg("[m11] resumed; refreshing existing window\n");
            refresh_at = now;
        }
        last_suspend = slept;
        /* Poll NX2000 physical power collar switch (/sys/devices/platform/d4keys-polled/pw: 1=ON, 0=OFF).
         * On switch OFF: release EVIOCGRAB + unmap overlay (Samsung shutdown logo shows cleanly),
         * stop leica_fotosd/hostapd/udhcpd/inetd & unload ath6kl_sdio via wlan.sh stop_softap,
         * then stay silently asleep in Suspend-Standby until NX2000 wakes (pw -> 1), when we
         * automatically re-map Leica M11-P UI AND relaunch Wi-Fi + leica_fotosd! */
        if ((int32_t)(now - pw_poll_due) >= 0) {
            pw_poll_due = now + 150u;
            int pws = nx2000_read_pw_switch();
            if (pws == 1) {
                pw_seen_on = 1;
                pw_off_streak = 0;
            } else if (pws == 0 && pw_seen_on) {
                pw_off_streak++;
                if (pw_off_streak >= 2) {
#ifndef HOST_PREVIEW
                    log_msg("[m11] pw=0 -> suspend standby (unmap + wlan stop_softap)\n");
                    fotos_set_pause_sec(30u);
                    x11_grab_home_keys(&x, 0);
                    x11_unmap(&x, x.wid);
                    x11_unmap(&x, x.wid_top);
                    x11_unmap_lv_bot(&x);
                    if (darkroom_worker > 0) { sc2(SYS_KILL, darkroom_worker, 15); sc4(SYS_WAIT4, darkroom_worker, 0, 0, 0); darkroom_worker = 0; }
                    if (darkroom_fd >= 0) { sc1(SYS_CLOSE, darkroom_fd); darkroom_fd = -1; }
                    if (exif_worker > 0) { sc2(SYS_KILL, exif_worker, 15); sc4(SYS_WAIT4, exif_worker, 0, 0, 0); exif_worker = 0; }
                    if (exif_fd >= 0) { sc1(SYS_CLOSE, exif_fd); exif_fd = -1; }
                    if (state_worker > 0) { sc2(SYS_KILL, state_worker, 15); sc4(SYS_WAIT4, state_worker, 0, 0, 0); state_worker = 0; }
                    if (state_fd >= 0) { sc1(SYS_CLOSE, state_fd); state_fd = -1; }
                    if (parameter_worker > 0) { sc2(SYS_KILL, parameter_worker, 15); sc4(SYS_WAIT4, parameter_worker, 0, 0, 0); parameter_worker = 0; }
                    if (shot_worker > 0) { sc2(SYS_KILL, shot_worker, 15); sc4(SYS_WAIT4, shot_worker, 0, 0, 0); shot_worker = 0; }
                    if (mf_worker > 0) { sc2(SYS_KILL, mf_worker, 15); sc4(SYS_WAIT4, mf_worker, 0, 0, 0); mf_worker = 0; }

                    /* Cleanly stop leica_fotosd/inetd/udhcpd/hostapd & down wlan0 WITHOUT rmmod ath6kl_sdio!
                     * (Samsung's own wlan.sh remove() keeps ath6kl_sdio loaded because SDIO re-insmod fails after S3!) */
                    {
                        long spid = sc0(SYS_FORK);
                        if (spid == 0) {
                            sc1(SYS_CLOSE, x.fd);
                            close_inherited_hw_fds();
                            const char *cmd =
                                "killall -SIGTERM leica_fotosd inetd udhcpd hostapd 2>/dev/null; "
                                "usleep 200000; "
                                "killall -SIGKILL leica_fotosd hostapd udhcpd inetd 2>/dev/null; "
                                "rm -f /var/run/hostapd.pid /var/run/udhcpd.pid /tmp/m11_thmb.tmp /tmp/m11_fotos_pause; "
                                "ifconfig wlan0 0 down 2>/dev/null; "
                                "sync; exit 0";
                            const char *argv[4] = { "/bin/sh", "-c", cmd, NULL };
                            const char *envp[2] = { "PATH=/usr/sbin:/usr/bin:/sbin:/bin", NULL };
                            sc3(SYS_EXECVE, (long)"/bin/sh", (long)argv, (long)envp);
                            sc1(SYS_EXIT, 0);
                        } else if (spid > 0) {
                            sc4(SYS_WAIT4, spid, 0, 0, 0);
                        }
                    }

                    /* Stay silently asleep while Power Switch is OFF (ZERO X11, ZERO evdev grab, ZERO Wi-Fi) */
                    while (nx2000_read_pw_switch() == 0) {
                        msleep(200);
                    }

                    /* NX2000 woke from Suspend-to-RAM (Power Switch -> ON)! */
                    log_msg("[m11] pw=1 -> waking Leica M11-P UI & Wi-Fi\n");
                    msleep(900); /* Allow di-camera-app & Xorg to finish waking display */

                    /* Re-open evdev handles cleanly in case kernel reset input devices during suspend */
                    g_ev1_fd = -1;
                    g_ev1_grabbed = 0;
                    for (int k = 1; k < nfds; k++) {
                        if (pfds[k].fd >= 0) sc1(SYS_CLOSE, pfds[k].fd);
                        char path[24] = "/dev/input/event0";
                        path[16] = (char)('0' + ev_dev_idx[k]);
                        pfds[k].fd = (int)sc3(SYS_OPEN, (long)path, O_RDONLY | O_NONBLOCK | O_CLOEXEC, 0);
                        if (pfds[k].fd >= 0 && ev_role_code[k] == NX_PLAYBACK) g_ev1_fd = pfds[k].fd;
                    }
                    g_child_close_cnt = 0;
                    for (int k = 1; k < nfds && g_child_close_cnt < 10; k++) {
                        if (pfds[k].fd >= 0) g_child_close_fds[g_child_close_cnt++] = pfds[k].fd;
                    }

                    /* Relaunch Wi-Fi SoftAP + Telnet + leica_fotosd cleanly via /tmp/m11_wifi_up.sh */
                    {
                        long wpid = sc0(SYS_FORK);
                        if (wpid == 0) {
                            sc1(SYS_CLOSE, x.fd);
                            close_inherited_hw_fds();
                            const char *argv[3] = { "/tmp/m11_wifi_up.sh", "resume", NULL };
                            const char *envp[2] = { "PATH=/usr/sbin:/usr/bin:/sbin:/bin", NULL };
                            sc3(SYS_EXECVE, (long)"/tmp/m11_wifi_up.sh", (long)argv, (long)envp);
                            sc1(SYS_EXIT, 0);
                        } else if (wpid > 0) {
                            sc4(SYS_WAIT4, wpid, 0, 0, 0);
                        }
                    }

                    /* Re-map Leica M11-P UI cleanly on top of woken display & re-grab event1 */
                    pw_off_streak = 0;
                    fotos_pause_armed = 0;
                    fotos_clear_pause();
                    shutter_held = 0;
                    xev_head = xev_count = 0;
                    page = PAGE_STATUS;
                    g_quick_mode = QUICK_NONE;
                    view_mode = VIEW_PILL; /* Forces enter_full_page() to x11_map + x11_grab_home_keys(1)! */
                    enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                    x11_blit_full(&x);
                    boot_raises = 0;
                    now = monotonic_ms();
                    post_shot_guard_until = now + 2200u; /* Keep Leica UI cleanly on top as di-camera-app finishes waking */
                    post_shot_next_raise = now + 100u;
                    last_suspend = suspend_offset(now);
                    refresh_at = now + 1500u;
                    pw_poll_due = now + 500u;
                    continue;
#endif
                }
            }
        }
        /* Continuous top-lock + hardware CopyArea repaint during S1/S2 shot window so moving LiveView NEVER peeks through VIEW_FULL */
        if (post_shot_guard_until) {
            if ((int32_t)(now - post_shot_guard_until) >= 0) {
                post_shot_guard_until = 0;
                post_shot_next_raise = 0;
            } else if (view_mode == VIEW_FULL && (int32_t)(now - post_shot_next_raise) >= 0) {
                x11_raise(&x, x.wid);
                x11_present_region(&x, 0, PW | (PH << 16));
                post_shot_next_raise = now + 33;
            }
        }
        if (shot_worker > 0 && sc4(SYS_WAIT4, shot_worker, 0, 1, 0) == shot_worker) {
            shot_worker = 0;
            capture_quiet_until = now + 4500;
            if (st.remain_shots > 0) st.remain_shots--;
            exif_stamp_due = now + 4500;
            if (view_mode == VIEW_FULL && !(st.qview_val > 0 && (page == PAGE_ROLL || page == PAGE_FILM))) {
                post_shot_guard_until = now + 3200;
                post_shot_next_raise = now;
            }
        }
        if (mf_worker > 0 && sc4(SYS_WAIT4, mf_worker, 0, 1, 0) == mf_worker) {
            mf_worker = 0;
        }
        if (exif_worker > 0 && sc4(SYS_WAIT4, exif_worker, 0, 1, 0) == exif_worker) {
            if (exif_fd >= 0) {
#ifndef HOST_PREVIEW
                ExifStampReply rep;
                memset(&rep, 0, sizeof(rep));
                if (read_all(exif_fd, &rep, sizeof(rep)) == 0 && rep.count > 0) {
                    int cnt = (rep.count <= 6) ? rep.count : 6;
                    for (int ri = 0; ri < cnt; ri++) {
                        if (!rep.stems[ri][0]) continue;
                        if (!g_last_exif_file[0] || str_cmp(rep.stems[ri], g_last_exif_file) > 0) {
                            str_copy(g_last_exif_file, rep.stems[ri], sizeof(g_last_exif_file));
                        }
                        if (shot_in_film_page) {
                            char jpath[64];
                            str_copy(jpath, rep.stems[ri], sizeof(jpath));
                            str_cat(jpath, ".JPG", sizeof(jpath));
                            fotos_record_film_skip(jpath);
                            if (g_film_active_idx > 0) roll_record_shot(jpath, &st);
                        }
                    }
                    shot_in_film_page = 0;
                    if (view_mode == VIEW_FULL && (page == PAGE_ROLL || page == PAGE_STATUS)) {
                        render_page(page, menu_page, &st, menu_row);
                        x11_blit_full(&x);
                    }
                }
#else
                (void)shot_in_film_page;
#endif
                sc1(SYS_CLOSE, exif_fd);
                exif_fd = -1;
            }
            exif_worker = 0;
        }
        /* Keep Leica FOTOS film/darkroom transfer gate synced in RAM (/tmp/m11_fotos_gate, zero SD writes):
         * - While on Film/Roll pages or shooting a film frame or running Darkroom DEVELOP -> hold auto-transfer
         * - The moment DEVELOP finishes (DR_DONE, darkroom_worker == 0) -> immediately release finished roll! */
        {
            int gate_dev_roll = (darkroom_worker > 0) ? g_roll_num : 0;
            int gate_in_film = (view_mode == VIEW_FULL &&
                                (page == PAGE_FILM || page == PAGE_ROLL || page == PAGE_FILM_SET)) ? 1 : 0;
            int gate_hold = (gate_dev_roll > 0 || gate_in_film || shot_in_film_page) ? 1 : 0;
            fotos_write_film_gate(gate_hold, gate_dev_roll);
        }
        /* Poll in-camera Darkroom developing progress pipe non-blockingly & tick live 1s countdown */
        if (darkroom_fd >= 0) {
            int dr_updated = 0;
            struct { int fd; short events; short revents; } dp = { darkroom_fd, POLLIN, 0 };
            while (sc3(SYS_POLL, (long)&dp, 1, 0) > 0 && (dp.revents & POLLIN)) {
                DarkroomMsg dm;
                if (read_all(darkroom_fd, &dm, sizeof(dm)) == 0) {
                    if (dm.frame_idx != g_dr.frame_idx) g_dr_frame_t0 = now;
                    g_dr = dm;
                    darkroom_update_countdown(now);
                    dr_updated = 1;
                } else {
                    break;
                }
                dp.revents = 0;
            }
            if (darkroom_worker > 0 && sc4(SYS_WAIT4, darkroom_worker, 0, 1, 0) == darkroom_worker) {
                darkroom_worker = 0;
                sc1(SYS_CLOSE, darkroom_fd);
                darkroom_fd = -1;
                g_dr_dimmed = 0;
                g_dr_ask_stop = 0;
                if (g_dr.status == DR_RUNNING) {
                    g_dr.status = (g_dr.ok_count > 0) ? DR_DONE : DR_ERROR;
                    g_dr.stage = DR_STAGE_DONE;
                    g_dr.pct = 100;
                }
                g_dr_rem_sec = 0;
                if (g_dr.status == DR_DONE) {
                    int dev_roll = g_roll_num;
                    int dev_film = (g_film_active_idx > 0) ? g_film_active_idx : g_dr_last_film_idx;
                    roll_finish_developed(dev_film);
                    film_sync_qview_hw(&st, &menu_writes, now);
#ifndef HOST_PREVIEW
                    scan_developed_prints(dev_roll);
#else
                    (void)dev_roll;
#endif
                }
                dr_updated = 1;
            } else if (darkroom_worker > 0 && (int32_t)(now - darkroom_anim_due) >= 0) {
                int prev_sec = g_dr_rem_sec;
                darkroom_update_countdown(now);
                darkroom_anim_due = now + 500;
                if (g_dr_rem_sec != prev_sec) dr_updated = 1;
            }
            if (dr_updated && view_mode == VIEW_FULL && page == PAGE_DARKROOM) {
                render_darkroom_screen(&st);
                x11_blit_full(&x);
            }
        }
        int ui_anim_busy = film_dragging || ev_dragging || list_dragging || quick_dragging ||
                           gps_dragging || view_dragging || mt_pinching ||
                           (!film_dragging && g_film_anim_off != 0 && page == PAGE_FILM);
        /* Smooth ease-out Film Card spring animation on PAGE_FILM (zero RLE decode + tight card-only blit!) */
        if (!film_dragging && g_film_anim_off != 0 && view_mode == VIEW_FULL && page == PAGE_FILM &&
            (int32_t)(now - film_anim_due) >= 0) {
            g_film_anim_off = (g_film_anim_off * 124) >> 8;
            if (g_film_anim_off > -14 && g_film_anim_off < 14) {
                g_film_anim_off = 0;
                render_film_screen(&st);
                x11_blit_canvas_region(&x, x.wid, 0, 96, LW, LH - 96, 0, 0);
            } else {
                render_film_carousel_cards_only();
                x11_blit_canvas_region(&x, x.wid, 0, 96, LW, 208, 0, 0);
                film_anim_due = now + 14;
            }
        }
        int capture_busy = shutter_held || shot_worker > 0 || (int32_t)(now - capture_quiet_until) < 0;
        if (!capture_busy && exif_stamp_due && !exif_worker && (int32_t)(now - exif_stamp_due) >= 0) {
            exif_stamp_due = 0;
#ifndef HOST_PREVIEW
            exif_worker = start_exif_stamp(x.fd, &exif_fd);
            if (exif_worker > 0) {
                log_msg("[m11] exif auto-stamp queued\n");
                if (!diag_dirty) diag_due = now + 1000;
                diag_dirty = 1;
            }
#endif
        }
        if (!capture_busy && (menu_writes.count || menu_writes.worker) &&
                (int32_t)(now - menu_writes.due) >= 0) {
            flush_menu_writes(&menu_writes, 0, st.mode_val);
        }
        int worker_status = 0;
        if (parameter_worker > 0 && sc4(SYS_WAIT4, parameter_worker, (long)&worker_status, 1, 0) == parameter_worker) {
            if (ev_worker_active && !pending_fields && !ev_dragging) {
                ev_unconfirmed = worker_status != 0;
                if (!capture_busy && view_mode == VIEW_FULL) {
                    render_page(page, menu_page, &st, menu_row);
                    x11_blit_full(&x);
                } else if (!capture_busy && view_mode == VIEW_LIVEVIEW) {
                    render_liveview_bars(&st);
                    x11_stage_lv_bottom(&x);
                    x11_copy_lv_bot(&x);
                }
            }
            parameter_worker = 0;
            ev_worker_active = 0;
        }
        if (!capture_busy && !parameter_worker && pending_fields && !ev_dragging
                && (int32_t)(now - commit_due) >= 0) {
            long pid = commit_parameters_async(pending_fields, &target_state, 0);
            if (pid > 0) {
                parameter_worker = pid;
                ev_worker_active = (pending_fields & (1u << PARAM_EV)) != 0;
                pending_fields = 0;
            } else {
                commit_due = now + 250;
            }
        }
        if (diag_dirty && !ui_anim_busy && (int32_t)(now - diag_due) >= 0) {
            diag_flush_ram();
            diag_dirty = 0;
        }
        int can_refresh_state = !capture_busy && !ui_anim_busy && view_mode != VIEW_PILL && !pref_dirty &&
                                !sync_hold && !pending_fields && !parameter_worker;
        if (state_worker > 0 && sc4(SYS_WAIT4, state_worker, 0, 1, 0) == state_worker) {
            CamState snapshot;
            int read_ok = read_all(state_fd, &snapshot, sizeof(snapshot)) == 0;
            sc1(SYS_CLOSE, state_fd);
            state_worker = 0;
            state_fd = -1;
            if (read_ok && can_refresh_state && !cam_state_changed(&st, &state_baseline)) {
                CamState prev = st;
                snapshot.live_m_ev = st.live_m_ev;
                st = snapshot;
                sync_miso_memory(&st);
                fotos_write_cam_meta(&st);
                if (cam_state_changed(&st, &prev)) {
                    if (view_mode == VIEW_LIVEVIEW) {
                        render_liveview_bars(&st);
                        if (st.bat_level != prev.bat_level || st.nolens_val != prev.nolens_val ||
                            st.fno_val != prev.fno_val || st.fno_other_val != prev.fno_other_val ||
                            st.wb_val != prev.wb_val || st.quality_val != prev.quality_val ||
                            st.meter_val != prev.meter_val || st.drive_val != prev.drive_val ||
                            st.wifi_on != prev.wifi_on || st.peaking_val != prev.peaking_val) {
                            x11_blit_lv_bars(&x);
                        } else {
                            x11_stage_lv_bottom(&x);
                            x11_copy_lv_bot(&x);
                        }
                    } else {
                        render_page(page, menu_page, &st, menu_row);
                        if (page == PAGE_EV && st.bat_level == prev.bat_level) {
                            x11_blit_canvas_region(&x, x.wid, 0, 49, LW, 355, 0, 0);
                        } else if (page == PAGE_STATUS &&
                                   st.drive_val == prev.drive_val && st.meter_val == prev.meter_val &&
                                   st.wb_val == prev.wb_val && st.quality_val == prev.quality_val &&
                                   st.nolens_val == prev.nolens_val && st.fno_val == prev.fno_val &&
                                   st.fno_other_val == prev.fno_other_val && st.wifi_on == prev.wifi_on) {
                            x11_blit_canvas_region(&x, x.wid, 0, 0, LW, 298, 0, 0);
                        } else {
                            x11_blit_full(&x);
                        }
                    }
                }
            }
        }
        if (gps_search_pulse_until && (int32_t)(now - gps_search_pulse_until) >= 0) {
            gps_search_pulse_until = 0;
            g_gps.search_pulse = 0;
            if (view_mode == VIEW_FULL && page == PAGE_GPS) {
                render_gps_screen(&st);
                x11_blit_full(&x);
            }
        }
        if (esp_sleep_toast_until && (int32_t)(now - esp_sleep_toast_until) >= 0) {
            esp_sleep_toast_until = 0;
            g_esp_sleep_toast = 0;
            if (view_mode == VIEW_FULL && page != PAGE_WIFI && page != PAGE_GPS) {
                render_page(page, menu_page, &st, menu_row);
                x11_blit_full(&x);
            }
        }
        if (!ui_anim_busy && (int32_t)(now - gps_due) >= 0) {
            gps_due = now + 1500;
            if (film_custom_looks_poll_reload() && view_mode == VIEW_FULL && page == PAGE_FILM) {
                render_film_screen(&st);
                x11_blit_full(&x);
            }
            if (view_mode == VIEW_FULL && page == PAGE_FOTOS) {
                if (fotos_poll_stat()) {
                    draw_fotos_status_panel(&st);
                    x11_blit_canvas_region(&x, x.wid, 534, 64, 242, 392, 0, 0);
                }
            }
            int was_sleeping = g_gps.sleeping;
            int gps_chg = gps_poll_file();
            int gps_vis_chg = (gps_chg & 1);
            if (view_mode == VIEW_FULL && (gps_vis_chg || (g_esp_up_valid && (page == PAGE_GPS || page == PAGE_WIFI)))) {
                if (g_gps.sleeping && !was_sleeping) {
                    g_esp_sleep_toast = 1;
                    esp_sleep_toast_until = now + 5000;
                } else if (!g_gps.sleeping && was_sleeping) {
                    g_esp_sleep_toast = 0;
                    esp_sleep_toast_until = 0;
                }
                if (page == PAGE_GPS) {
                    if (gps_vis_chg) {
                        render_gps_screen(&st);
                        x11_blit_full(&x);
                    } else {
                        /* Only ESP uptime clock ticked: dirty-blit 128x28 pill -> ZERO vector map redraw! */
                        draw_gps_uptime_pill();
                        x11_blit_canvas_region(&x, x.wid, 636, 70, 124, 28, 0, 0);
                    }
                } else if (page == PAGE_WIFI) {
                    if (gps_vis_chg) {
                        render_wifi_screen(&st);
                        x11_blit_full(&x);
                    } else {
                        /* Only ESP uptime ticked: dirty-blit bottom telemetry banner only */
                        draw_wifi_uptime_banner();
                        x11_blit_canvas_region(&x, x.wid, 36, 388, 728, 68, 0, 0);
                    }
                } else if (page == PAGE_STATUS) {
                    if (g_esp_sleep_toast || was_sleeping != g_gps.sleeping) {
                        render_page(page, menu_page, &st, menu_row);
                        x11_blit_full(&x);
                    } else {
                        draw_status_top_bar(&st);
                        x11_blit_canvas_region(&x, x.wid, 480, 0, 80, 58, 0, 0);
                    }
                } else if (g_esp_sleep_toast) {
                    render_page(page, menu_page, &st, menu_row);
                    x11_blit_full(&x);
                }
            }
        }
        if (!ui_anim_busy && (int32_t)(now - refresh_at) >= 0) {
            refresh_at = now + 10000;
            for (int k = 1; k < nfds; k++) {
                if (pfds[k].fd >= 0) continue;
                char path[24] = "/dev/input/event0";
                path[16] = (char)('0' + ev_dev_idx[k]);
                pfds[k].fd = (int)sc3(SYS_OPEN, (long)path, O_RDONLY | O_NONBLOCK | O_CLOEXEC, 0);
                if (pfds[k].fd >= 0 && ev_role_code[k] == NX_PLAYBACK) {
                    g_ev1_fd = pfds[k].fd;
                    if (view_mode != VIEW_PILL) x11_grab_home_keys(&x, 1);
                }
            }
            g_child_close_cnt = 0;
            for (int k = 1; k < nfds && g_child_close_cnt < 10; k++) {
                if (pfds[k].fd >= 0) g_child_close_fds[g_child_close_cnt++] = pfds[k].fd;
            }
            if (sync_hold > 0) sync_hold--;
            if ((view_mode == VIEW_PILL && !str_equal(native_key_name, "pb")) ||
                (view_mode == VIEW_FULL && boot_raises < 8)) {
                if (view_mode == VIEW_FULL) boot_raises++;
                x11_raise(&x, x.wid);
            }
            /* Avoid 5MB fork() CoW page-fault stutters on Film/GPS/WiFi/Prints pages unless battery refresh is due */
            int do_bat = ((int32_t)(now - battery_due) >= 0);
            int do_df  = ((int32_t)(now - storage_due) >= 0);
            int is_cam_exp_page = (page == PAGE_STATUS || page == PAGE_SHUTTER || page == PAGE_EV ||
                                   page == PAGE_FN || page == PAGE_MENU || page == PAGE_LIST);
            if (can_refresh_state && view_mode != VIEW_LIVEVIEW && darkroom_worker <= 0 && state_worker <= 0 &&
                (is_cam_exp_page || do_bat)) {
                if (do_bat) battery_due = now + 25000;
                if (do_df)  storage_due = now + 60000;
                state_baseline = st;
                state_worker = start_state_read(x.fd, &state_baseline, do_bat, do_df, &state_fd);
            }
        }
        for (int k = 0; k < nfds; k++) pfds[k].revents = 0;
        long pr = sc3(SYS_POLL, (long)pfds, nfds,
                      (xev_count > 0) ? 0 :
                      (!film_dragging && g_film_anim_off != 0 && page == PAGE_FILM) ? 14 :
                      (post_shot_guard_until) ? 40 :
                      (parameter_worker || shot_worker > 0 || (pending_fields && !capture_busy)) ? 50 :
                      (darkroom_worker > 0 ? 90 : (view_mode == VIEW_LIVEVIEW ? 120 : 220)));
        if (pr < 0 && pr != -4) {
            log_hex("[m11] poll failed=", (uint32_t)pr);
            break;
        }
        if (pfds[0].revents & (8 | 16 | 32)) {
            log_hex("[m11] X disconnected=", (uint32_t)pfds[0].revents);
            break;
        }
        for (int k = 1; k < nfds; k++) {
            if (!(pfds[k].revents & (8 | 16 | 32))) continue;
            log_hex("[m11] input disconnected=", (uint32_t)ev_dev_idx[k]);
            if (ev_role_code[k] == INPUT_CAMERA_KEYS) shutter_held = 0;
            if (pfds[k].fd == g_ev1_fd) { g_ev1_fd = -1; g_ev1_grabbed = 0; }
            sc1(SYS_CLOSE, pfds[k].fd);
            pfds[k].fd = -1;
            pfds[k].revents = 0;
            if ((int32_t)(refresh_at - (now + 500)) > 0) refresh_at = now + 500;
        }
        if (pr > 0 || xev_count > 0) {
            /* Passive evdev listener: Playback/HOME/REC, shutter, Jog Dial, and 2-finger MT pinch-to-zoom */
            for (int k = 1; k < nfds; k++) {
                if (!(pfds[k].revents & POLLIN)) continue;
                struct { uint32_t sec; uint32_t usec; uint16_t type; uint16_t code; int32_t value; } iev;
                if (ev_role_code[k] == INPUT_TOUCH_MT) {
                    int pinch_dirty = 0;
                    while (sc3(SYS_READ, pfds[k].fd, (long)&iev, 16) == 16) {
                        if (iev.type == 3u) { /* EV_ABS */
                            if (iev.code == 0x2Fu) { /* ABS_MT_SLOT -> Protocol B */
                                mt_proto_b = 1;
                                mt_slot = iev.value;
                            } else if (iev.code == 0x39u) { /* ABS_MT_TRACKING_ID */
                                mt_proto_b = 1;
                                if (mt_slot >= 0 && mt_slot < 2) mt_active[mt_slot] = (iev.value >= 0) ? 1 : 0;
                            } else if (iev.code == 0x35u) { /* ABS_MT_POSITION_X */
                                if (mt_proto_b) { if (mt_slot >= 0 && mt_slot < 2) { mt_x[mt_slot] = iev.value; mt_active[mt_slot] = 1; } }
                                else { mt_pa_cur_x = iev.value; mt_pa_has_xy |= 1; }
                            } else if (iev.code == 0x36u) { /* ABS_MT_POSITION_Y */
                                if (mt_proto_b) { if (mt_slot >= 0 && mt_slot < 2) { mt_y[mt_slot] = iev.value; mt_active[mt_slot] = 1; } }
                                else { mt_pa_cur_y = iev.value; mt_pa_has_xy |= 2; }
                            }
                        } else if (iev.type == 0u) { /* EV_SYN */
                            if (iev.code == 2u && !mt_proto_b) { /* SYN_MT_REPORT (Protocol A contact) */
                                if (mt_pa_has_xy && mt_pa_cnt < 2) {
                                    mt_pa_x[mt_pa_cnt] = mt_pa_cur_x;
                                    mt_pa_y[mt_pa_cnt] = mt_pa_cur_y;
                                    mt_pa_cnt++;
                                }
                                mt_pa_has_xy = 0;
                            } else if (iev.code == 0u) { /* SYN_REPORT */
                                int two = 0, x0 = 0, y0 = 0, x1 = 0, y1 = 0;
                                if (mt_proto_b) {
                                    if (mt_active[0] && mt_active[1]) {
                                        two = 1; x0 = mt_x[0]; y0 = mt_y[0]; x1 = mt_x[1]; y1 = mt_y[1];
                                    }
                                } else {
                                    if (mt_pa_cnt >= 2) {
                                        two = 1; x0 = mt_pa_x[0]; y0 = mt_pa_y[0]; x1 = mt_pa_x[1]; y1 = mt_pa_y[1];
                                    }
                                    mt_pa_cnt = 0;
                                    mt_pa_has_xy = 0;
                                }
                                if (two && view_mode == VIEW_FULL && (page == PAGE_ROLL_VIEW || page == PAGE_GPS)) {
                                    int32_t dx = x1 - x0, dy = y1 - y0;
                                    int dist = (int)mt_isqrt((uint32_t)(dx * dx + dy * dy));
                                    if (page == PAGE_ROLL_VIEW) {
                                        if (!mt_pinching) {
                                            if (dist >= 16) {
                                                mt_pinching = 1;
                                                mt_pinch_dist0 = dist;
                                                mt_pinch_zoom0 = g_view_zoom_q8;
                                                view_dragging = 0;
                                                mt_pinch_cooldown = now + 300;
                                            }
                                        } else if (mt_pinch_dist0 >= 16 && dist >= 10) {
                                            int nz = (int)udiv32((uint32_t)mt_pinch_zoom0 * (uint32_t)dist, (uint32_t)mt_pinch_dist0, NULL);
                                            if (nz < 256) nz = 256;
                                            if (nz > 1024) nz = 1024;
                                            if (nz != g_view_zoom_q8) {
                                                prints_set_zoom(nz);
                                                pinch_dirty = 1;
                                            }
                                            mt_pinch_cooldown = now + 300;
                                        }
                                    } else if (g_gps.fix || (g_gps.sleeping && (g_gps.lat_e5 != 0 || g_gps.lon_e5 != 0))) {
                                        /* 2-finger pinch-to-zoom on GPS map (Country <-> City <-> Street/Alley 550m!) */
                                        if (!mt_pinching) {
                                            if (dist >= 16) {
                                                mt_pinching = 1;
                                                mt_pinch_dist0 = dist;
                                                mt_pinch_span0 = (g_gps_zoom_mode == 2) ? g_gps_span_e5 : g_gps_cur_vlat_e5;
                                                if (mt_pinch_span0 < 500) mt_pinch_span0 = 500;
                                                gps_dragging = 0;
                                                mt_pinch_cooldown = now + 300;
                                            }
                                        } else if (mt_pinch_dist0 >= 16 && dist >= 10) {
                                            uint32_t ns;
                                            if ((uint32_t)mt_pinch_span0 > 1000000u) {
                                                ns = udiv32(((uint32_t)mt_pinch_span0 >> 4) * (uint32_t)mt_pinch_dist0, (uint32_t)dist, NULL) << 4;
                                            } else {
                                                ns = udiv32((uint32_t)mt_pinch_span0 * (uint32_t)mt_pinch_dist0, (uint32_t)dist, NULL);
                                            }
                                            if (ns < 500u) ns = 500u;
                                            if (ns > 2500000u) ns = 2500000u;
                                            if ((int32_t)ns != g_gps_span_e5 || g_gps_zoom_mode != 2) {
                                                gps_map_set_span((int32_t)ns);
                                                pinch_dirty = 1;
                                            }
                                            mt_pinch_cooldown = now + 300;
                                        }
                                    }
                                } else {
                                    if (mt_pinching) mt_pinch_cooldown = now + 260;
                                    mt_pinching = 0;
                                }
                            }
                        }
                    }
                    if (pinch_dirty && view_mode == VIEW_FULL &&
                        (!mt_pinch_last_blit || (int32_t)(now - mt_pinch_last_blit) >= (page == PAGE_GPS ? 70 : 33))) {
                        mt_pinch_last_blit = now;
                        if (page == PAGE_ROLL_VIEW) {
                            render_roll_view_screen(&st);
                            x11_blit_full(&x);
                        } else if (page == PAGE_GPS) {
                            render_gps_screen(&st);
                            x11_blit_full(&x);
                        }
                    }
                    continue;
                }
                int pb_hit = 0, home_hit = 0, rec_hit = 0, shutter_return = 0, jog_dir = 0;
                while (sc3(SYS_READ, pfds[k].fd, (long)&iev, 16) == 16) {
                    if (iev.type != 1u) continue;
                    uint16_t code = iev.code;
                    if (ev_role_code[k] == INPUT_CAMERA_KEYS && code == 116) {
                        /* Zero-fork/zero-kill SD & HTTP pause shield during NX2000 power-off (auto-expires in 12s) */
                        fotos_set_pause_sec(12u);
                        fotos_pause_armed = 1;
                        continue;
                    }
                    if (fotos_pause_armed) {
                        fotos_clear_pause();
                        fotos_pause_armed = 0;
                    }
                    if (ev_role_code[k] == INPUT_CAMERA_KEYS && (code == 177 || code == 178) && iev.value == 1) {
                        jog_dir += (code == 177) ? 1 : -1;
                        continue;
                    }
                    if (ev_role_code[k] == INPUT_CAMERA_KEYS && (code == 125 || code == 126)) {
                        int mask = code == 125 ? 1 : 2;
                        if (iev.value == 0) shutter_held &= ~mask;
                        else if (iev.value == 1) shutter_held |= mask;
                        uint32_t quiet = now + (code == 126 ? 4500u : 1500u);
                        if ((int32_t)(quiet - capture_quiet_until) > 0) capture_quiet_until = quiet;
                        if (exif_stamp_due) exif_stamp_due = now + 4500;
                        int allow_film_qv = (st.qview_val > 0 && (page == PAGE_ROLL || page == PAGE_FILM));
                        if (code == 125 && iev.value == 1 && view_mode == VIEW_FULL && !allow_film_qv) {
                            /* Guard S1 half-press too: di-camera-app wakes LiveView/AF plane on S1! */
                            post_shot_guard_until = now + 2200;
                            post_shot_next_raise = now;
                            x11_raise(&x, x.wid);
                            x11_present_region(&x, 0, PW | (PH << 16));
                        }
                        if (code == 126 && iev.value == 1) {
                            pending_fields &= ~(1u << PARAM_EV);
                            shot_in_film_page = (view_mode == VIEW_FULL && (page == PAGE_ROLL || page == PAGE_FILM)) ? 1 : 0;
                            if (view_mode == VIEW_FULL && !allow_film_qv) {
                                post_shot_guard_until = now + 3600;
                                post_shot_next_raise = now;
                                x11_raise(&x, x.wid);
                                x11_present_region(&x, 0, PW | (PH << 16));
                            }
                        }
                        if (code == 126 && iev.value == 0) {
                            if (st.remain_shots > 0) st.remain_shots--;
                            exif_stamp_due = now + 2400;
                            if (view_mode == VIEW_FULL && !allow_film_qv) {
                                post_shot_guard_until = now + 3600;
                                post_shot_next_raise = now;
                            }
                        }
                        if (code == 125 && iev.value == 1 && view_mode == VIEW_PILL && str_equal(native_key_name, "pb"))
                            shutter_return = 1;
                        continue;
                    }
                    if (iev.value == 1) {
                        uint16_t c = code;
                        if (c != 125 && c != 126 && ev_role_code[k] && diag_keys < 32 && c != 177u && c != 178u) {
                            diag_keys++;
                            log_hex("[m11] evkey=", ((uint32_t)ev_dev_idx[k] << 16) | (uint32_t)c);
                            if (!diag_dirty) diag_due = now + 1000;
                            diag_dirty = 1;
                        }
                        if ((ev_role_code[k] == NX_PLAYBACK && c == NX_PLAYBACK) ||
                            (ev_pb_code != 0u && c == ev_pb_code)) pb_hit = 1;
                        else if (x11_is_home_evcode(&x, c)) home_hit = 1;
                        else if (x11_is_rec_evcode(&x, c)) rec_hit = 1;
                    }
                }
                if (jog_dir != 0 && view_mode == VIEW_FULL && page == PAGE_ROLL_VIEW && g_prints_count > 0) {
                    if (jog_dir > 0 && g_prints_idx + 1 < g_prints_count) {
                        g_prints_idx++; prints_reset_zoom();
                        render_roll_view_screen(&st);
                        x11_blit_full(&x);
                    } else if (jog_dir < 0 && g_prints_idx > 0) {
                        g_prints_idx--; prints_reset_zoom();
                        render_roll_view_screen(&st);
                        x11_blit_full(&x);
                    }
                }
                if ((pb_hit && (!last_pb_ms || (int32_t)(now - last_pb_ms) >= 450)) || shutter_return) {
                    if (pb_hit) last_pb_ms = now;
                    post_shot_guard_until = 0;
                    stop_ev_input(&parameter_worker, &pending_fields, &ev_worker_active);
                    flush_menu_writes(&menu_writes, 1, st.mode_val);
                    int in_film_ctx = (view_mode == VIEW_FULL &&
                                       (page == PAGE_FILM || page == PAGE_ROLL || page == PAGE_FILM_SET ||
                                        page == PAGE_DARKROOM || page == PAGE_PRINTS || page == PAGE_ROLL_VIEW));
                    if (pb_hit && in_film_ctx && darkroom_worker <= 0) {
                        /* Film Simulation Playback: Roll-by-Roll Archive (PAGE_PRINTS) <-> Standalone Viewer (PAGE_ROLL_VIEW) */
                        if (page == PAGE_ROLL_VIEW) {
                            page = PAGE_PRINTS;
                        } else if (page == PAGE_PRINTS) {
                            page = (g_roll_return_page == PAGE_ROLL && g_film_active_idx > 0) ? PAGE_ROLL : PAGE_FILM;
                        } else {
                            g_roll_return_page = (page == PAGE_ROLL) ? PAGE_ROLL : PAGE_FILM;
                            scan_film_rolls();
                            g_roll_arch_page = 0;
                            page = PAGE_PRINTS;
                        }
                        enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                    } else if (view_mode != VIEW_PILL) {
                        /* Normal Home / LiveView Playback: Native Samsung Playback */
                        enter_pill_for_native(&x, &view_mode, g_ev1_grabbed ? "pb" : NULL);
                        /* Re-anchor debounce AFTER msleep(300) + st key click pb so synthetic pb echo NEVER bounces back to Home! */
                        last_pb_ms = monotonic_ms() + 250u;
                        if (g_ev1_fd >= 0) {
                            while (sc3(SYS_READ, g_ev1_fd, (long)&iev, 16) == 16) {}
                        }
                    } else {
                        if (native_origin == VIEW_LIVEVIEW) {
                            enter_liveview(&x, &view_mode, &st);
                        } else {
                            enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                        }
                    }
                } else if (home_hit && view_mode != VIEW_PILL && darkroom_worker <= 0 &&
                           (!last_home_ms || (int32_t)(now - last_home_ms) >= 300)) {
                    last_home_ms = now;
                    post_shot_guard_until = 0;
                    g_quick_mode = QUICK_NONE;
                    list_dragging = 0;
                    ev_dragging = 0;
                    if (view_mode == VIEW_LIVEVIEW) {
                        page = PAGE_STATUS;
                        enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                    } else {
                        enter_liveview(&x, &view_mode, &st);
                    }
                    if (pref_dirty) {
                        flush_menu_writes(&menu_writes, 0, st.mode_val);
                        pref_dirty = 0;
                        sync_hold = 2;
                    }
                } else if (rec_hit && view_mode != VIEW_PILL &&
                           (!last_rec_ms || (int32_t)(now - last_rec_ms) >= 350)) {
                    last_rec_ms = now;
                    g_quick_mode = QUICK_NONE;
                    list_dragging = 0;
                    ev_dragging = 0;
                    int need_delay = 0;
                    if (view_mode != VIEW_LIVEVIEW) {
                        enter_liveview(&x, &view_mode, &st);
                        need_delay = 150;
                    }
                    if (mf_worker <= 0) {
                        log_msg("[m11] rec -> mf_assist (193,36)\n");
                        mf_worker = start_mf_assist(x.fd, need_delay);
                    }
                }
            }
            /* Drain all ready X11 events & coalesce consecutive MotionNotify/Expose/Visibility -> ZERO drag backlog! */
            if (pfds[0].revents & POLLIN) {
                for (int drain = 0; drain < 64 && xev_count < 60; drain++) {
                    if (drain > 0) {
                        struct { int fd; short events; short revents; } xp = { x.fd, POLLIN, 0 };
                        if (sc3(SYS_POLL, (long)&xp, 1, 0) <= 0 || !(xp.revents & POLLIN)) break;
                    }
                    uint8_t tmp[32];
                    if (read_all(x.fd, tmp, 32) < 0) { xev_eof = 1; break; }
                    uint8_t nt = tmp[0] & 0x7Fu;
                    int merged = 0;
                    if (xev_count > 0 && (nt == 6 || nt == 12 || nt == 15)) {
                        int last_i = (xev_head + xev_count - 1) & 63;
                        uint8_t *prev = xev_q[last_i];
                        uint8_t pt = prev[0] & 0x7Fu;
                        if (pt == nt) {
                            if (nt == 6 && *(uint32_t *)(prev + 12) == *(uint32_t *)(tmp + 12)) {
                                memcpy(prev, tmp, 32);
                                merged = 1;
                            } else if ((nt == 12 || nt == 15) && *(uint32_t *)(prev + 4) == *(uint32_t *)(tmp + 4)) {
                                memcpy(prev, tmp, 32);
                                merged = 1;
                            }
                        }
                    }
                    if (!merged) {
                        int tail_i = (xev_head + xev_count) & 63;
                        memcpy(xev_q[tail_i], tmp, 32);
                        xev_count++;
                    }
                }
            }
            if (xev_eof && xev_count == 0) {
                log_msg("[m11] X event read failed\n");
                break;
            }
            if (xev_count == 0) continue;
            uint8_t ev[32];
            memcpy(ev, xev_q[xev_head], 32);
            xev_head = (xev_head + 1) & 63;
            xev_count--;
            if (ev[0] == 0) {
                log_hex("[m11] X11 ERR=", (uint32_t)ev[1]);
                if (!diag_dirty) diag_due = now + 1000;
                diag_dirty = 1;
                continue;
            }
            uint8_t etype = ev[0] & 0x7Fu;
            if (etype == 15) { /* VisibilityNotify: immediately re-raise + repaint x.wid if di-camera-app flashes over VIEW_FULL */
                if (view_mode == VIEW_FULL && ev[8] != 0) {
                    x11_raise(&x, x.wid);
                    x11_present_region(&x, 0, PW | (PH << 16));
                }
                continue;
            }
            if (etype == 2) { /* KeyPress from GrabKey fallback (PB, physical HOME -> LV toggle, physical REC -> MF+ magnify) */
                uint8_t kc = ev[1];
                if (x.kc_pb && kc == x.kc_pb && (!last_pb_ms || (int32_t)(now - last_pb_ms) >= 450)) {
                    last_pb_ms = now;
                    post_shot_guard_until = 0;
                    stop_ev_input(&parameter_worker, &pending_fields, &ev_worker_active);
                    flush_menu_writes(&menu_writes, 1, st.mode_val);
                    int in_film_ctx = (view_mode == VIEW_FULL &&
                                       (page == PAGE_FILM || page == PAGE_ROLL || page == PAGE_FILM_SET ||
                                        page == PAGE_DARKROOM || page == PAGE_PRINTS || page == PAGE_ROLL_VIEW));
                    if (in_film_ctx && darkroom_worker <= 0) {
                        if (page == PAGE_ROLL_VIEW) {
                            page = PAGE_PRINTS;
                        } else if (page == PAGE_PRINTS) {
                            page = (g_roll_return_page == PAGE_ROLL && g_film_active_idx > 0) ? PAGE_ROLL : PAGE_FILM;
                        } else {
                            g_roll_return_page = (page == PAGE_ROLL) ? PAGE_ROLL : PAGE_FILM;
                            scan_film_rolls();
                            g_roll_arch_page = 0;
                            page = PAGE_PRINTS;
                        }
                        enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                    } else if (view_mode != VIEW_PILL) {
                        enter_pill_for_native(&x, &view_mode, "pb");
                        last_pb_ms = monotonic_ms() + 250u;
                    } else {
                        if (native_origin == VIEW_LIVEVIEW) enter_liveview(&x, &view_mode, &st);
                        else enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                    }
                } else if (x11_is_home_kc(&x, kc) && view_mode != VIEW_PILL && darkroom_worker <= 0 &&
                    (!last_home_ms || (int32_t)(now - last_home_ms) >= 300)) {
                    last_home_ms = now;
                    g_quick_mode = QUICK_NONE;
                    list_dragging = 0;
                    ev_dragging = 0;
                    if (view_mode == VIEW_LIVEVIEW) {
                        page = PAGE_STATUS;
                        enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                    } else {
                        enter_liveview(&x, &view_mode, &st);
                    }
                    if (pref_dirty) {
                        flush_menu_writes(&menu_writes, 0, st.mode_val);
                        pref_dirty = 0;
                        sync_hold = 2;
                    }
                } else if (x11_is_rec_kc(&x, kc) && view_mode != VIEW_PILL &&
                           (!last_rec_ms || (int32_t)(now - last_rec_ms) >= 350)) {
                    last_rec_ms = now;
                    g_quick_mode = QUICK_NONE;
                    list_dragging = 0;
                    ev_dragging = 0;
                    int need_delay = 0;
                    if (view_mode != VIEW_LIVEVIEW) {
                        enter_liveview(&x, &view_mode, &st);
                        need_delay = 150;
                    }
                    if (mf_worker <= 0) {
                        log_msg("[m11] rec -> mf_assist (193,36)\n");
                        mf_worker = start_mf_assist(x.fd, need_delay);
                    }
                }
                continue;
            }
            if (etype == 12) { /* Expose */
                if (*(uint16_t *)(ev + 16) != 0) continue;
                uint32_t ewin = *(uint32_t *)(ev + 4);
                if (view_mode == VIEW_PILL) {
                    if (!str_equal(native_key_name, "pb")) x11_blit_pill(&x);
                } else if (view_mode == VIEW_LIVEVIEW) {
                    if (ewin == x.wid_top) x11_copy_lv_top(&x);
                    else if (ewin == x.wid_bot || ewin == x.wid_bot_m || ewin == x.wid_bot_r) x11_copy_lv_bot(&x);
                } else if (ewin == x.wid) {
                    x11_present_region(&x, 0, PW | (PH << 16));
                }
                continue;
            }
            if (etype != 4 && etype != 5 && etype != 6) continue;
            if (etype == 4 && fotos_pause_armed) {
                fotos_clear_pause();
                fotos_pause_armed = 0;
            }
            int16_t rx = *(int16_t *)(ev + 20);
            int16_t ry = *(int16_t *)(ev + 22);
            int lx = (int)ry;
            int ly = 479 - (int)rx;

            if (view_mode == VIEW_LIVEVIEW &&
                    (ev_dragging == 2 || (etype == 4 && ly >= LH - LV_BOT_H && lx >= 323 && lx <= 476))) {
                ev_dragging = etype == 5 ? 0 : 2;
                int target = ev_index((lx - 337 + 3) / 7);
                if (target != st.ev_val && st.mode_val != 3 && st.mode_val != 9) {
                    preview_ev(&st, target);
                    target_state = st;
                    if (!pending_fields) commit_due = now + 80;
                    pending_fields |= 1u << PARAM_EV;
                    render_liveview_bars(&st);
                    x11_stage_lv_bottom(&x);
                    x11_copy_lv_bot(&x);
                }
                if (etype == 5) commit_due = now;
                continue;
            }
            /* Inline EV slider drag directly on Home screen EV ruler (no second PAGE_EV!) */
            if (view_mode != VIEW_FULL || page != PAGE_STATUS || g_quick_mode != QUICK_NONE) {
                if (ev_dragging == 3) ev_dragging = 0;
            }
            if (view_mode == VIEW_FULL && page == PAGE_STATUS && g_quick_mode == QUICK_NONE &&
                    (ev_dragging == 3 || (etype == 4 && hit_box(lx, ly, 256, 62, 288, 98)))) {
                ev_dragging = (etype != 5) ? 3 : 0;
                int target = ev_index((lx - 265 + 7) / 15);
                if (target != st.ev_val && st.mode_val != 3 && st.mode_val != 9) {
                    preview_ev(&st, target);
                    target_state = st;
                    pending_fields |= 1u << PARAM_EV;
                    draw_status_card(&st);
                    x11_blit_canvas_region(&x, x.wid, 31, 62, 738, 226, 0, 0);
                }
                if (!ev_dragging) commit_due = now;
                continue;
            }
            if (view_mode != VIEW_FULL || page != PAGE_EV || ev_dragging == 2 || ev_dragging == 3) {
                if (ev_dragging == 1) ev_dragging = 0;
            }
            if (view_mode == VIEW_FULL && page == PAGE_EV &&
                    (ev_dragging == 1 || (etype == 4 && hit_box(lx, ly, 68, 190, 664, 220)))) {
                ev_dragging = (etype != 5) ? 1 : 0;
                int target = ev_index((lx - 76 + 18) / 36);
                if (target != st.ev_val && st.mode_val != 3 && st.mode_val != 9) {
                    int previous_mode = st.mode_val;
                    preview_ev(&st, target);
                    target_state = st;
                    pending_fields |= 1u << PARAM_EV;
                    x11_update_ev(&x, &st, st.mode_val != previous_mode);
                }
                if (!ev_dragging) commit_due = now;
                continue;
            }
            if (view_mode != VIEW_FULL || page != PAGE_GPS) gps_dragging = 0;
            if (view_mode == VIEW_FULL && page == PAGE_GPS && g_gps_zoom_mode == 2 &&
                (g_gps.fix || (g_gps.sleeping && (g_gps.lat_e5 != 0 || g_gps.lon_e5 != 0)))) {
                if (mt_pinching || (mt_pinch_cooldown && (int32_t)(now - mt_pinch_cooldown) < 0)) {
                    gps_dragging = 0;
                    continue;
                }
                if (etype == 4 && hit_box(lx, ly, 40, 68, 720, 226)) {
                    gps_dragging = 1;
                    gps_press_x = lx;
                    gps_press_y = ly;
                    gps_start_pan_lon = g_gps_pan_lon_e5;
                    gps_start_pan_lat = g_gps_pan_lat_e5;
                    gps_moved = 0;
                    continue;
                }
                if (gps_dragging && etype == 6) {
                    int dx = lx - gps_press_x, dy = ly - gps_press_y;
                    if (dx > 12 || dx < -12 || dy > 12 || dy < -12) gps_moved = 1;
                    if (gps_moved) {
                        int32_t dlon = atlas_sdiv(dx * (g_gps_cur_vlon_e5 >> 3), WMAP_W) << 3;
                        int32_t dlat = atlas_sdiv(dy * (g_gps_cur_vlat_e5 >> 3), WMAP_H) << 3;
                        g_gps_pan_lon_e5 = gps_start_pan_lon - dlon;
                        g_gps_pan_lat_e5 = gps_start_pan_lat + dlat;
                        if (!mt_pinch_last_blit || (int32_t)(now - mt_pinch_last_blit) >= 75) {
                            mt_pinch_last_blit = now;
                            render_gps_screen(&st);
                            x11_blit_full(&x);
                        }
                    }
                    continue;
                }
                if (gps_dragging && etype == 5) {
                    gps_dragging = 0;
                    if (gps_moved) {
                        render_gps_screen(&st);
                        x11_blit_full(&x);
                    }
                    continue;
                }
            }
            if (view_mode != VIEW_FULL || page != PAGE_ROLL_VIEW) view_dragging = 0;
            if (view_mode == VIEW_FULL && page == PAGE_ROLL_VIEW) {
                /* Ignore trailing single-finger X11 events while 2-finger evdev pinch is active/cooling down */
                if (mt_pinching || (mt_pinch_cooldown && (int32_t)(now - mt_pinch_cooldown) < 0)) {
                    view_dragging = 0;
                    continue;
                }
                if (etype == 4 && ly >= 50 && ly < 428) {
                    view_dragging = 1;
                    view_press_x = lx;
                    view_press_y = ly;
                    view_start_px = g_view_pan_x;
                    view_start_py = g_view_pan_y;
                    view_moved = 0;
                    continue;
                }
                if (view_dragging && etype == 6) {
                    int dx = lx - view_press_x;
                    int dy = ly - view_press_y;
                    if (dx > 16 || dx < -16 || dy > 16 || dy < -16) view_moved = 1;
                    if (g_view_zoom_q8 > 256 && g_prints_w > 0 && g_prints_h > 0) {
                        /* Smooth 1-finger pan scaled to current zoom level */
                        g_view_pan_x = view_start_px - (dx * 256) / g_view_zoom_q8;
                        g_view_pan_y = view_start_py - (dy * 256) / g_view_zoom_q8;
                        prints_clamp_pan();
                        if (!mt_pinch_last_blit || (int32_t)(now - mt_pinch_last_blit) >= 33) {
                            mt_pinch_last_blit = now;
                            render_roll_view_screen(&st);
                            x11_blit_full(&x);
                        }
                    }
                    continue;
                }
                if (view_dragging && etype == 5) {
                    int dx = lx - view_press_x;
                    view_dragging = 0;
                    if (view_moved) {
                        if (g_view_zoom_q8 == 256 && (dx > 54 || dx < -54)) {
                            if (dx < -54 && g_prints_idx + 1 < g_prints_count) { g_prints_idx++; prints_reset_zoom(); }
                            else if (dx > 54 && g_prints_idx > 0) { g_prints_idx--; prints_reset_zoom(); }
                            render_roll_view_screen(&st);
                            x11_blit_full(&x);
                        } else if (g_view_zoom_q8 > 256) {
                            render_roll_view_screen(&st);
                            x11_blit_full(&x);
                        }
                    } else if (g_view_show_info) {
                        /* Single tap on photo dismisses PRINT INFO popup cleanly */
                        g_view_show_info = 0;
                        render_roll_view_screen(&st);
                        x11_blit_full(&x);
                    }
                    continue;
                }
            }
            if (view_mode != VIEW_FULL || page != PAGE_LIST) list_dragging = 0;
            if (view_mode == VIEW_FULL && page == PAGE_LIST) {
                if (g_list_kind == LIST_LENS) {
                    if (etype == 4) {
                        if (g_lens_active_idx >= 0 && hit_box(lx, ly, 474, 0, 84, 52)) {
                            lens_begin_edit(g_lens_active_idx);
                            page = PAGE_LENS;
                            enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                            continue;
                        }
                        if (hit_box(lx, ly, 558, 0, 84, 52)) {
                            lens_begin_add();
                            page = PAGE_LENS;
                            enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                            continue;
                        }
                        if (lx >= 20 && lx <= 462 && ly >= 104 && ly < 420) {
                            list_dragging = 1;
                            list_press_y = ly;
                            list_start_scroll = g_list_scroll;
                            list_moved = 0;
                            continue;
                        }
                    }
                    if (list_dragging && etype == 6) {
                        int dy = ly - list_press_y;
                        if (dy > 20 || dy < -20) list_moved = 1;
                        int ns = list_start_scroll - dy;
                        int max_s = list_max_scroll(&st);
                        if (ns < 0) ns = 0;
                        if (ns > max_s) ns = max_s;
                        if (ns != g_list_scroll) {
                            g_list_scroll = ns;
                            render_list_screen(&st);
                            x11_blit_canvas_region(&x, x.wid, 0, 106, 470, 312, 0, 0);
                        }
                        continue;
                    }
                    if (list_dragging && etype == 5) {
                        list_dragging = 0;
                        if (!list_moved && list_press_y >= 108 && list_press_y < 416) {
                            int idx = (list_press_y - 108 + g_list_scroll) / 44;
                            int count = list_item_count(&st);
                            if (idx >= 0 && idx < count) {
                                g_lens_active_idx = idx - 1; /* 0 -> -1 Uncoded, 1..cnt -> preset */
                                lens_apply_active();
                                lens_presets_save();
                                render_list_screen(&st);
                                x11_blit_full(&x);
                            }
                        }
                        continue;
                    }
                } else {
                    if (etype == 4 && ly >= 72 && ly < 464) {
                        list_dragging = 1;
                        list_press_y = ly;
                        list_start_scroll = g_list_scroll;
                        list_moved = 0;
                        continue;
                    }
                    if (list_dragging && etype == 6) {
                        int dy = ly - list_press_y;
                        if (dy > 24 || dy < -24) list_moved = 1;
                        int ns = list_start_scroll - dy;
                        int max_s = list_max_scroll(&st);
                        if (ns < 0) ns = 0;
                        if (ns > max_s) ns = max_s;
                        if (ns != g_list_scroll) {
                            g_list_scroll = ns;
                            render_list_screen(&st);
                            x11_blit_canvas_region(&x, x.wid, 0, 72, LW, 392, 0, 0);
                        }
                        continue;
                    }
                    if (list_dragging && etype == 5) {
                        list_dragging = 0;
                        if (!list_moved && list_press_y >= 76 && list_press_y < 460) {
                            int idx = (list_press_y - 76 + g_list_scroll) / 76;
                            int count = list_item_count(&st);
                            if (idx >= 0 && idx < count) {
                                if (g_list_kind == LIST_MISO) {
                                    set_miso_idx(&st, idx);
                                    target_state = st;
                                    pending_fields |= 1u << PARAM_ISO;
                                    commit_due = now;
                                } else {
                                    set_iso_range_idx(&st, idx);
                                    queue_menu_write(&menu_writes, 0x228, st.iso_auto_max, now);
                                    queue_menu_write(&menu_writes, 0x22c, st.iso_auto_max3, now);
                                    pref_dirty = 1;
                                }
                                render_list_screen(&st);
                                x11_blit_canvas_region(&x, x.wid, 0, 72, LW, 392, 0, 0);
                            }
                        }
                        continue;
                    }
                }
            }
            if (view_mode != VIEW_FULL || page != PAGE_FILM) film_dragging = 0;
            if (view_mode == VIEW_FULL && page == PAGE_FILM) {
                if (etype == 4 && ly >= 96 && ly < 378) {
                    film_dragging = 1;
                    film_press_x = lx;
                    film_last_x = lx;
                    film_drag_start_off = g_film_anim_off;
                    film_vel = 0;
                    film_swiped = 0;
                    continue;
                }
                if (film_dragging && etype == 6) {
                    int items[16];
                    int n = film_list_group(g_film_browse_grp, items);
                    int dx = lx - film_press_x;
                    if (dx > 8 || dx < -8) film_swiped = 1;
                    film_vel = lx - film_last_x;
                    film_last_x = lx;
                    if (film_swiped && n > 1) {
                        int off = film_drag_start_off + ((dx * 301) >> 8);
                        int pos_changed = 0;
                        while (off <= -256 && g_film_browse_pos + 1 < n) {
                            g_film_browse_pos++;
                            off += 256;
                            film_press_x = lx;
                            film_drag_start_off = off;
                            pos_changed = 1;
                        }
                        while (off >= 256 && g_film_browse_pos > 0) {
                            g_film_browse_pos--;
                            off -= 256;
                            film_press_x = lx;
                            film_drag_start_off = off;
                            pos_changed = 1;
                        }
                        /* Soft rubber-band resistance at first / last roll */
                        if (g_film_browse_pos == 0 && off > 0) {
                            off >>= 2;
                            if (off > 72) off = 72;
                        } else if (g_film_browse_pos + 1 >= n && off < 0) {
                            off = -((-off) >> 2);
                            if (off < -72) off = -72;
                        }
                        if (off != g_film_anim_off || pos_changed) {
                            g_film_anim_off = off;
                            if (pos_changed) {
                                render_film_carousel_band();
                                x11_blit_canvas_region(&x, x.wid, 0, 96, LW, 282, 0, 0);
                            } else {
                                render_film_carousel_cards_only();
                                x11_blit_canvas_region(&x, x.wid, 0, 96, LW, 208, 0, 0);
                            }
                        }
                    }
                    continue;
                }
                if (film_dragging && etype == 5) {
                    film_dragging = 0;
                    int items[16];
                    int n = film_list_group(g_film_browse_grp, items);
                    if (film_swiped) {
                        int pos_changed = 0;
                        if ((g_film_anim_off < -56 || film_vel < -10) && g_film_browse_pos + 1 < n) {
                            g_film_browse_pos++;
                            g_film_anim_off += 256;
                            pos_changed = 1;
                        } else if ((g_film_anim_off > 56 || film_vel > 10) && g_film_browse_pos > 0) {
                            g_film_browse_pos--;
                            g_film_anim_off -= 256;
                            pos_changed = 1;
                        }
                        if (g_film_anim_off != 0) {
                            if (pos_changed) {
                                render_film_carousel_band();
                                x11_blit_canvas_region(&x, x.wid, 0, 96, LW, 282, 0, 0);
                            } else {
                                render_film_carousel_cards_only();
                                x11_blit_canvas_region(&x, x.wid, 0, 96, LW, 208, 0, 0);
                            }
                            film_anim_due = now + 14;
                        } else {
                            render_film_screen(&st);
                            x11_blit_canvas_region(&x, x.wid, 0, 96, LW, LH - 96, 0, 0);
                        }
                    } else {
                        if (lx < 254 && g_film_browse_pos > 0) {
                            g_film_browse_pos--;
                            g_film_anim_off = -256;
                            render_film_carousel_band();
                            x11_blit_canvas_region(&x, x.wid, 0, 96, LW, 282, 0, 0);
                            film_anim_due = now + 14;
                        } else if (lx > 546 && g_film_browse_pos + 1 < n) {
                            g_film_browse_pos++;
                            g_film_anim_off = 256;
                            render_film_carousel_band();
                            x11_blit_canvas_region(&x, x.wid, 0, 96, LW, 282, 0, 0);
                            film_anim_due = now + 14;
                        } else if (lx >= 260 && lx <= 540) {
                            /* Tap hero Film Card -> Load Film & open Roll */
                            int cur = film_current_browse_idx();
                            if (cur > 0 && cur == g_film_active_idx) {
                                page = PAGE_ROLL;
                                enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                            } else {
                                film_apply_recipe(&st, cur, NULL, now, NULL);
                                roll_start_new();
                                page = PAGE_ROLL;
                                enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                            }
                        }
                    }
                    continue;
                }
            }
            if (view_mode != VIEW_FULL || page != PAGE_STATUS || g_quick_mode == QUICK_NONE) quick_dragging = 0;
            if (view_mode == VIEW_FULL && page == PAGE_STATUS && g_quick_mode != QUICK_NONE) {
                if (etype == 4 && ly >= 352 && ly < 462 && lx >= 74 && lx < 726) {
                    int max_s = quick_max_scroll();
                    if (max_s == 0) {
                        /* Non-scrollable pickers (Meter / Drive / Fn): trigger IMMEDIATELY on 1st touch-down! */
                        int item = (lx - 76) / quick_slot_w();
                        if (item < 0) item = 0;
                        if (item >= quick_item_count()) item = quick_item_count() - 1;
                        uint32_t off = 0; int32_t val = 0;
                        int act = quick_apply_item(&st, item, 1, &off, &val);
                        if (act == 1 || act == 5) {
                            if (off) {
                                queue_menu_write(&menu_writes, off, val, now);
                                if (off == 0x1b8) {
                                    queue_menu_write(&menu_writes, 0x7c0, val ? 2 : 0, now); /* v1.18 FOCUS_PEAKING_LEVEL */
                                    queue_menu_write(&menu_writes, 0x1b4, val ? 1 : 0, now); /* MF_ASSIST Enlarge x5 */
                                    if (val) queue_menu_write(&menu_writes, 0x184, 2, now);
                                }
                                pref_dirty = 1;
                            }
                            if (act == 5) {
                                /* Single-tap switched & closed picker straight back to Home! */
                                render_status_screen(&st);
                                x11_blit_full(&x);
                            } else {
                                draw_quick_picker(&st);
                                x11_blit_canvas_region(&x, x.wid, 0, 294, LW, LH - 294, 0, 0);
                            }
                        } else if (act == 2) {
                            render_status_screen(&st);
                            x11_blit_full(&x);
                        } else if (act == 3) {
                            flush_menu_writes(&menu_writes, 1, st.mode_val);
                            stop_ev_input(&parameter_worker, &pending_fields, &ev_worker_active);
                            enter_pill_for_native(&x, &view_mode, "pb");
                        } else if (act == 4 && shot_worker <= 0) {
                            stop_ev_input(&parameter_worker, &pending_fields, &ev_worker_active);
                            shot_worker = start_touch_shot(x.fd);
                        }
                        continue;
                    }
                    quick_dragging = 1;
                    quick_press_x = lx;
                    quick_start_scroll = g_quick_scroll;
                    quick_moved = 0;
                    continue;
                }
                if (quick_dragging && etype == 6) {
                    int max_s = quick_max_scroll();
                    int dx = lx - quick_press_x;
                    if (dx > 24 || dx < -24) quick_moved = 1;
                    if (max_s > 0) {
                        int ns = quick_start_scroll - dx;
                        if (ns < 0) ns = 0;
                        if (ns > max_s) ns = max_s;
                        if (ns != g_quick_scroll) {
                            g_quick_scroll = ns;
                            draw_quick_picker(&st);
                            x11_blit_canvas_region(&x, x.wid, 0, 294, LW, LH - 294, 0, 0);
                        }
                    } else if (g_quick_mode == QUICK_METER || g_quick_mode == QUICK_DRIVE) {
                        int item = (lx - 76) / quick_slot_w();
                        if (item < 0) item = 0;
                        if (item >= quick_item_count()) item = quick_item_count() - 1;
                        uint32_t off = 0; int32_t val = 0;
                        if (quick_apply_item(&st, item, 0, &off, &val) == 1) {
                            quick_moved = 1;
                            draw_quick_picker(&st);
                            x11_blit_canvas_region(&x, x.wid, 0, 294, LW, LH - 294, 0, 0);
                            if (off) {
                                queue_menu_write(&menu_writes, off, val, now);
                                if (off == 0x1b8) {
                                    queue_menu_write(&menu_writes, 0x7c0, val ? 2 : 0, now); /* v1.18 FOCUS_PEAKING_LEVEL */
                                    queue_menu_write(&menu_writes, 0x1b4, val ? 1 : 0, now); /* MF_ASSIST Enlarge x5 */
                                    if (val) queue_menu_write(&menu_writes, 0x184, 2, now);
                                }
                                pref_dirty = 1;
                            }
                        }
                    }
                    continue;
                }
                if (quick_dragging && etype == 5) {
                    quick_dragging = 0;
                    if (!quick_moved) {
                        int item = (quick_press_x - 76 + g_quick_scroll) / quick_slot_w();
                        uint32_t off = 0; int32_t val = 0;
                        int act = quick_apply_item(&st, item, 1, &off, &val);
                        if (act == 1 || act == 5) {
                            if (off) {
                                queue_menu_write(&menu_writes, off, val, now);
                                if (off == 0x1b8) {
                                    queue_menu_write(&menu_writes, 0x7c0, val ? 2 : 0, now); /* v1.18 FOCUS_PEAKING_LEVEL */
                                    queue_menu_write(&menu_writes, 0x1b4, val ? 1 : 0, now); /* MF_ASSIST Enlarge x5 */
                                    if (val) queue_menu_write(&menu_writes, 0x184, 2, now);
                                }
                                pref_dirty = 1;
                            }
                            if (act == 5) {
                                render_status_screen(&st);
                                x11_blit_full(&x);
                            } else {
                                draw_quick_picker(&st);
                                x11_blit_canvas_region(&x, x.wid, 0, 294, LW, LH - 294, 0, 0);
                            }
                        } else if (act == 2) {
                            render_status_screen(&st);
                            x11_blit_full(&x);
                        } else if (act == 3) {
                            flush_menu_writes(&menu_writes, 1, st.mode_val);
                            stop_ev_input(&parameter_worker, &pending_fields, &ev_worker_active);
                            enter_pill_for_native(&x, &view_mode, "pb");
                        } else if (act == 4 && shot_worker <= 0) {
                            stop_ev_input(&parameter_worker, &pending_fields, &ev_worker_active);
                            shot_worker = start_touch_shot(x.fd);
                        }
                    }
                    continue;
                }
            }
            if (etype != 4) continue;

            /* 1. VIEW_PILL -> restore full status immediately */
            if (view_mode == VIEW_PILL) {
                if (*(uint32_t *)(ev + 12) != x.wid) continue;
                send_st_key("click", native_key_name, NULL);
                if (native_origin == VIEW_LIVEVIEW) enter_liveview(&x, &view_mode, &st);
                else enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                refresh_at = now;
                continue;
            }

            /* 2. VIEW_LIVEVIEW -> Full-Width Top Bar (800x38) + Bottom Bar (800x44) */
            if (view_mode == VIEW_LIVEVIEW) {
                if (ly < LV_TOP_H) {
                    if (lx >= 560 && lx < 724) {
                        g_lens_list_return = PAGE_STATUS;
                        g_list_kind = LIST_LENS;
                        list_center_on_current(&st);
                        page = PAGE_LIST;
                    } else {
                        page = PAGE_STATUS;
                    }
                    enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                } else if (ly >= LH - LV_BOT_H) {
                    if (lx < 96) {
                        page = PAGE_STATUS;
                        enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                    } else if (lx < 285) {
                        toggle_auto_manual_iso(&st);
                        target_state = st;
                        pending_fields |= 1u << PARAM_ISO;
                        commit_due = now;
                        render_liveview_bars(&st);
                        x11_stage_lv_bottom(&x);
                        x11_copy_lv_bot(&x);
                    } else if (lx <= 515) {
                        /* Side tap on LiveView EV bar steps -/+ 1/3 EV inline (no second PAGE_EV!) */
                        int cur_ev = ev_index(st.ev_val);
                        int nxt = ev_index(cur_ev + (lx < 400 ? -1 : 1));
                        if (nxt != cur_ev && st.mode_val != 3 && st.mode_val != 9) {
                            preview_ev(&st, nxt);
                            target_state = st;
                            pending_fields |= 1u << PARAM_EV;
                            commit_due = now + 120;
                            render_liveview_bars(&st);
                            x11_stage_lv_bottom(&x);
                            x11_copy_lv_bot(&x);
                        }
                    } else if (lx < 700) {
                        page = PAGE_SHUTTER;
                        enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                    } else {
                        page = PAGE_STATUS;
                        enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                    }
                }
                continue;
            }

            /* 3. VIEW_FULL header Back control (no Exit [X] button; disabled while Darkroom is actively running) */
            if (page != PAGE_STATUS && !(page == PAGE_DARKROOM && darkroom_worker > 0) &&
                hit_box(lx, ly, 0, 0, 148, 64)) {
                if (page == PAGE_LENS) {
                    lens_apply_active();
                    g_list_kind = LIST_LENS;
                    list_center_on_current(&st);
                    page = PAGE_LIST;
                } else if (page == PAGE_LIST) {
                    page = (g_list_kind == LIST_LENS) ? g_lens_list_return : PAGE_MENU;
                } else if (page == PAGE_ROLL_VIEW) {
                    prints_reset_zoom();
                    page = PAGE_PRINTS;
                } else if (page == PAGE_PRINTS) {
                    page = (g_roll_return_page == PAGE_ROLL && g_film_active_idx > 0) ? PAGE_ROLL : PAGE_FILM;
                } else if (page == PAGE_DARKROOM) {
                    film_sync_browse_to_active();
                    g_film_anim_off = 0;
                    page = PAGE_FILM;
                } else if (page == PAGE_FILM_SET) {
                    page = (g_film_set_return == PAGE_ROLL && g_film_active_idx > 0) ? PAGE_ROLL : PAGE_FILM;
                } else {
                    page = PAGE_STATUS;
                }
                enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                if (pref_dirty) {
                    flush_menu_writes(&menu_writes, 0, st.mode_val);
                    pref_dirty = 0;
                    sync_hold = 2;
                    boot_raises = 5;
                }
                continue;
            }

            /* 4. VIEW_FULL per-page interactions (direct jump / inline quick-picker / dirty-rect update!) */
            if (page == PAGE_STATUS) {
                if (g_quick_mode != QUICK_NONE) {
                    /* Tapping the title band (294..349) closes picker; tapping Status Card / Top Bar (<294) closes AND triggers immediately on 1st tap! */
                    if (ly < 350) {
                        g_quick_mode = QUICK_NONE;
                        render_status_screen(&st);
                        x11_blit_full(&x);
                        if (ly >= 294) continue;
                    } else {
                    int max_s = quick_max_scroll();
                    /* Left arrow < */
                    if (hit_box(lx, ly, 31, 356, 44, 100)) {
                        if (max_s > 0) {
                            g_quick_scroll -= quick_slot_w() * 2;
                            if (g_quick_scroll < 0) g_quick_scroll = 0;
                            draw_quick_picker(&st);
                            x11_blit_canvas_region(&x, x.wid, 0, 294, LW, LH - 294, 0, 0);
                        } else {
                            int act = quick_active_idx(&st);
                            if (act > 0) {
                                uint32_t off = 0; int32_t val = 0;
                                if (quick_apply_item(&st, act - 1, 0, &off, &val) == 1) {
                                    draw_quick_picker(&st);
                                    x11_blit_canvas_region(&x, x.wid, 0, 294, LW, LH - 294, 0, 0);
                                    if (off) {
                                queue_menu_write(&menu_writes, off, val, now);
                                if (off == 0x1b8) {
                                    queue_menu_write(&menu_writes, 0x7c0, val ? 2 : 0, now); /* v1.18 FOCUS_PEAKING_LEVEL */
                                    queue_menu_write(&menu_writes, 0x1b4, val ? 1 : 0, now); /* MF_ASSIST Enlarge x5 */
                                    if (val) queue_menu_write(&menu_writes, 0x184, 2, now); /* MF mode required for NX2000 Focus Peaking */
                                }
                                pref_dirty = 1;
                            }
                                }
                            }
                        }
                        continue;
                    }
                    /* Right arrow > */
                    if (hit_box(lx, ly, 725, 356, 44, 100)) {
                        if (max_s > 0) {
                            g_quick_scroll += quick_slot_w() * 2;
                            if (g_quick_scroll > max_s) g_quick_scroll = max_s;
                            draw_quick_picker(&st);
                            x11_blit_canvas_region(&x, x.wid, 0, 294, LW, LH - 294, 0, 0);
                        } else {
                            int act = quick_active_idx(&st);
                            if (act >= 0 && act + 1 < quick_item_count()) {
                                uint32_t off = 0; int32_t val = 0;
                                if (quick_apply_item(&st, act + 1, 0, &off, &val) == 1) {
                                    draw_quick_picker(&st);
                                    x11_blit_canvas_region(&x, x.wid, 0, 294, LW, LH - 294, 0, 0);
                                    if (off) {
                                queue_menu_write(&menu_writes, off, val, now);
                                if (off == 0x1b8) {
                                    queue_menu_write(&menu_writes, 0x7c0, val ? 2 : 0, now); /* v1.18 FOCUS_PEAKING_LEVEL */
                                    queue_menu_write(&menu_writes, 0x1b4, val ? 1 : 0, now); /* MF_ASSIST Enlarge x5 */
                                    if (val) queue_menu_write(&menu_writes, 0x184, 2, now); /* MF mode required for NX2000 Focus Peaking */
                                }
                                pref_dirty = 1;
                            }
                                }
                            }
                        }
                        continue;
                    }
                    continue;
                    }
                }

                if (hit_box(lx, ly, 0, 0, 260, 56)) {
                    battery_due = now;
                    storage_due = now;
                    refresh_at = now;
                } else if (hit_box(lx, ly, 440, 0, 52, 58)) {
                    page = PAGE_WIFI;
                    enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                } else if (hit_box(lx, ly, 492, 0, 56, 58)) {
                    gps_poll_file();
                    page = PAGE_GPS;
                    enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                } else if (hit_box(lx, ly, 31, 62, 225, 98)) {
                    /* Left side of Home EV scale -> step -1/3 EV directly inline */
                    int cur_ev = ev_index(st.ev_val);
                    int nxt = ev_index(cur_ev - 1);
                    if (nxt != cur_ev && st.mode_val != 3 && st.mode_val != 9) {
                        preview_ev(&st, nxt);
                        target_state = st;
                        pending_fields |= 1u << PARAM_EV;
                        commit_due = now + 120;
                        draw_status_card(&st);
                        x11_blit_canvas_region(&x, x.wid, 31, 62, 738, 226, 0, 0);
                    }
                } else if (hit_box(lx, ly, 544, 62, 225, 98)) {
                    /* Right side of Home EV scale -> step +1/3 EV directly inline */
                    int cur_ev = ev_index(st.ev_val);
                    int nxt = ev_index(cur_ev + 1);
                    if (nxt != cur_ev && st.mode_val != 3 && st.mode_val != 9) {
                        preview_ev(&st, nxt);
                        target_state = st;
                        pending_fields |= 1u << PARAM_EV;
                        commit_due = now + 120;
                        draw_status_card(&st);
                        x11_blit_canvas_region(&x, x.wid, 31, 62, 738, 226, 0, 0);
                    }
                } else if (hit_box(lx, ly, 31, 162, 177, 126)) {
                    /* Tap MODE column: cycle M (3) -> P (0) -> S (2) -> M (3) (Aperture Priority A removed) */
                    int next_m = 0;
                    unsigned m_bit = 1u << PARAM_MODE_P;
                    if (st.mode_val == 3 || st.mode_val == 9) { next_m = 0; m_bit = 1u << PARAM_MODE_P; }
                    else if (st.mode_val == 0 || st.mode_val == 6 || st.mode_val == 1 || st.mode_val == 7) { next_m = 2; m_bit = 1u << PARAM_MODE_S; }
                    else { next_m = 3; m_bit = 1u << PARAM_MODE_M; }
                    st.mode_val = next_m;
                    draw_status_card(&st);
                    x11_blit_canvas_region(&x, x.wid, 31, 62, 738, 226, 0, 0);
                    target_state = st;
                    pending_fields &= ~((1u << PARAM_MODE_P) | (1u << PARAM_MODE_S) | (1u << PARAM_MODE_M));
                    pending_fields |= m_bit;
                    commit_due = now;
                } else if (hit_box(lx, ly, 208, 162, 170, 126)) {
                    page = PAGE_SHUTTER;
                    enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                } else if (hit_box(lx, ly, 378, 162, 188, 126)) {
                    /* Tap ISO on status card: toggle AUTO ISO <-> Manual M-ISO in-place! */
                    toggle_auto_manual_iso(&st);
                    draw_status_card(&st);
                    x11_blit_canvas_region(&x, x.wid, 378, 162, 188, 126, 0, 0);
                    target_state = st;
                    pending_fields |= 1u << PARAM_ISO;
                    commit_due = now;
                } else if (hit_box(lx, ly, 566, 162, 203, 126)) {
                    /* Tap EV readout box on Home -> reset EV to 0.0 inline (no second page!) */
                    if (st.ev_val != 9 && st.mode_val != 3 && st.mode_val != 9) {
                        preview_ev(&st, 9);
                        target_state = st;
                        pending_fields |= 1u << PARAM_EV;
                        commit_due = now;
                        draw_status_card(&st);
                        x11_blit_canvas_region(&x, x.wid, 31, 62, 738, 226, 0, 0);
                    }
                } else {
                    for (int i = 0; i < 12; i++) {
                        int col = i % 6, row = i / 6;
                        int tx = 31 + col * 124, ty = 298 + row * 84;
                        if (!hit_box(lx, ly, tx, ty, 118, 76)) continue;
                        if (i == 0) {
                            if (pref_dirty) {
                                flush_menu_writes(&menu_writes, 1, st.mode_val);
                                pref_dirty = 0;
                                sync_hold = 2;
                            }
                            enter_liveview(&x, &view_mode, &st);
                        } else if (i == 1) {
                            g_quick_mode = QUICK_DRIVE;
                            quick_center_active(&st);
                            render_status_screen(&st);
                            x11_blit_full(&x);
                        } else if (i == 2) {
                            g_quick_mode = QUICK_METER;
                            quick_center_active(&st);
                            render_status_screen(&st);
                            x11_blit_full(&x);
                        } else if (i == 3) {
                            g_quick_mode = QUICK_WB;
                            quick_center_active(&st);
                            render_status_screen(&st);
                            x11_blit_full(&x);
                        } else if (i == 4) {
                            g_quick_mode = QUICK_FN;
                            quick_center_active(&st);
                            render_status_screen(&st);
                            x11_blit_full(&x);
                        } else if (i == 5) {
                            g_lens_list_return = PAGE_STATUS;
                            g_list_kind = LIST_LENS;
                            list_center_on_current(&st);
                            page = PAGE_LIST;
                            enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                        } else if (i == 6 || i == 7 || i == 8) {
                            g_quick_mode = QUICK_QUALITY;
                            quick_center_active(&st);
                            render_status_screen(&st);
                            x11_blit_full(&x);
                        } else if (i == 9) {
                            film_sync_browse_to_active();
                            g_film_anim_off = 0;
                            /* If there is an unfinished roll, open Roll Counter; otherwise open Film Selection Shelf! */
                            page = (g_film_active_idx > 0) ? PAGE_ROLL : PAGE_FILM;
                            enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                        } else if (i == 10) {
                            page = PAGE_WIFI;
                            enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                        } else if (i == 11) {
                            page = PAGE_MENU;
                            enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                        }
                        break;
                    }
                }
            } else if (page == PAGE_SHUTTER) {
                if (hit_box(lx, ly, 250, 58, 112, 40)) {
                    st.mode_val = 0; /* Switch back to Auto Shutter (P) */
                    target_state = st;
                    pending_fields &= ~((1u << PARAM_SHUTTER) | (1u << PARAM_MODE_S) | (1u << PARAM_MODE_M));
                    pending_fields |= 1u << PARAM_MODE_P;
                    commit_due = now;
                    page = PAGE_STATUS;
                    enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                    continue;
                }
                const int step_cnts[4] = {-3, -1, 1, 3};
                int handled = 0;
                for (int i = 0; i < 4; i++) {
                    if (hit_box(lx, ly, 376 + i * 100, 58, 90, 40)) {
                        int base_idx = lookup_shutter_idx(effective_ss(&st));
                        int idx = base_idx + step_cnts[i];
                        if (idx < 1) idx = 1;
                        if (idx > 54) idx = 54;
                        int need_s = (st.mode_val != 2 && st.mode_val != 8);
                        st.ss_val = SHUTTER_VALS[idx];
                        if (need_s) st.mode_val = 2;
                        render_shutter_screen(&st);
                        x11_blit_full(&x);
                        target_state = st;
                        pending_fields &= ~((1u << PARAM_MODE_P) | (1u << PARAM_MODE_M));
                        pending_fields |= 1u << PARAM_SHUTTER;
                        if (need_s) pending_fields |= 1u << PARAM_MODE_S;
                        commit_due = now + 160;
                        handled = 1;
                        break;
                    }
                }
                if (!handled) {
                    for (int i = 0; i < 16; i++) {
                        int col = i & 3, row = i >> 2;
                        if (hit_box(lx, ly, 36 + col * 184, 114 + row * 86, 172, 74)) {
                            int target = SS_PRESET_IDX[i];
                            int need_s = (SHUTTER_VALS[target] != -96 && st.mode_val != 2 && st.mode_val != 8);
                            st.ss_val = SHUTTER_VALS[target];
                            if (need_s) st.mode_val = 2;
                            page = PAGE_STATUS;
                            enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                            target_state = st;
                            pending_fields &= ~((1u << PARAM_MODE_P) | (1u << PARAM_MODE_M));
                            pending_fields |= 1u << PARAM_SHUTTER;
                            if (need_s) pending_fields |= 1u << PARAM_MODE_S;
                            commit_due = now;
                            break;
                        }
                    }
                }
            } else if (page == PAGE_LENS) {
                int done = 0, nolens_ch = 0;
                if (handle_lens_touch(&st, lx, ly, &done, &nolens_ch)) {
                    if (nolens_ch) {
                        queue_menu_write(&menu_writes, 0x30c, st.nolens_val, now);
                        pref_dirty = 1;
                    }
                    if (done) {
                        if (done == 1) lens_commit_editor();
                        if (pref_dirty) {
                            flush_menu_writes(&menu_writes, 1, st.mode_val);
                            pref_dirty = 0;
                            sync_hold = 2;
                        }
                        g_list_kind = LIST_LENS;
                        list_center_on_current(&st);
                        page = PAGE_LIST;
                        enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                    } else {
                        render_lens_screen(&st);
                        x11_blit_full(&x);
                    }
                }
            } else if (page == PAGE_EV) {
                /* Side taps (-/+ 1/3 EV) on left/right margins; scale band is handled by slider drag above */
                int current = ev_index(st.ev_val);
                int next = current;
                if (ly >= 190 && ly <= 410 && lx < 68) next = ev_index(current - 1);
                else if (ly >= 190 && ly <= 410 && lx > 732) next = ev_index(current + 1);
                if (next != current && st.mode_val != 3 && st.mode_val != 9) {
                    preview_ev(&st, next);
                    target_state = st;
                    pending_fields |= 1u << PARAM_EV;
                    commit_due = now + 120;
                    x11_update_ev(&x, &st, 0);
                }
            } else if (page == PAGE_FN) {
                if (hit_box(lx, ly, 36, 396, 174, 58)) {
                    flush_menu_writes(&menu_writes, 1, st.mode_val);
                    stop_ev_input(&parameter_worker, &pending_fields, &ev_worker_active);
                    enter_pill_for_native(&x, &view_mode, "pb");
                } else if (hit_box(lx, ly, 220, 396, 174, 58)) {
                    if (shot_worker > 0) continue;
                    stop_ev_input(&parameter_worker, &pending_fields, &ev_worker_active);
                    shot_worker = start_touch_shot(x.fd);
                    if (shot_worker < 0) log_msg("[m11] could not start touch shutter\n");
                } else if (hit_box(lx, ly, 404, 396, 174, 58)) {
                    flush_menu_writes(&menu_writes, 1, st.mode_val);
                    stop_ev_input(&parameter_worker, &pending_fields, &ev_worker_active);
                    enter_pill_for_native(&x, &view_mode, "menu");
                } else if (hit_box(lx, ly, 588, 396, 176, 58)) {
                    flush_menu_writes(&menu_writes, 1, st.mode_val);
                    stop_ev_input(&parameter_worker, &pending_fields, &ev_worker_active);
                    enter_pill_for_native(&x, &view_mode, "fn");
                } else {
                    for (int i = 0; i < 6; i++) {
                        int col = i % 3, row = i / 3;
                        int tx = 36 + col * 246, ty = 78 + row * 150;
                        if (hit_box(lx, ly, tx, ty, 232, 134)) {
                            uint32_t off = 0;
                            int32_t nv = 0;
                            if (i == 0) { off = 0x214; nv = (st.meter_val + 1) % 3; st.meter_val = nv; }
                            else if (i == 1) { off = 0x74; nv = (st.wb_val + 1) % 8; st.wb_val = nv; }
                            else if (i == 2) { off = 0x5c; nv = (st.quality_val + 1) % 7; st.quality_val = nv; }
                            else if (i == 3) { off = 0x1b8; nv = (st.peaking_val + 1) % 4; st.peaking_val = nv; st.peaking_lvl = nv ? 2 : 0; }
                            else if (i == 4) { off = 0x274; nv = (st.grid_val + 1) % 4; st.grid_val = nv; }
                            else if (i == 5) { off = 0x30c; nv = st.nolens_val ? 0 : 1; st.nolens_val = nv; }
                            draw_fn_tile(&st, i);
                            x11_blit_canvas_region(&x, x.wid, tx, ty, 232, 134, 0, 0);
                            queue_menu_write(&menu_writes, off, nv, now);
                            if (off == 0x1b8) {
                                queue_menu_write(&menu_writes, 0x7c0, nv ? 2 : 0, now); /* v1.18 FOCUS_PEAKING_LEVEL */
                                queue_menu_write(&menu_writes, 0x1b4, nv ? 1 : 0, now); /* MF_ASSIST Enlarge x5 */
                                if (nv) queue_menu_write(&menu_writes, 0x184, 2, now); /* MF mode required for NX2000 Focus Peaking */
                            }
                            pref_dirty = 1;
                            break;
                        }
                    }
                }
            } else if (page == PAGE_WIFI) {
                if (hit_box(lx, ly, 36, 280, 234, 92)) {
                    fotos_write_cam_meta(&st);
                    fotos_poll_stat();
                    page = PAGE_FOTOS;
                    enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                } else if (hit_box(lx, ly, 283, 280, 234, 92)) {
                    gps_poll_file();
                    page = PAGE_GPS;
                    enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                } else if (hit_box(lx, ly, 530, 280, 234, 92)) {
                    gps_request_esp_sleep();
                    esp_sleep_toast_until = now + 5000;
                    render_wifi_screen(&st);
                    x11_blit_full(&x);
                }
            } else if (page == PAGE_FOTOS) {
                if (hit_box(lx, ly, 548, 398, 214, 48)) {
                    gps_poll_file();
                    page = PAGE_WIFI;
                    enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                }
            } else if (page == PAGE_GPS) {
                /* Top-bar [ SEARCH ] button triggers ATGM336H GPS+BDS dual-mode hot-start search */
                if (hit_box(lx, ly, 402, 0, 128, 52) && !g_gps.sleeping) {
                    gps_request_search();
                    gps_search_pulse_until = now + 2500;
                    gps_poll_file();
                    render_gps_screen(&st);
                    x11_blit_full(&x);
                } else if (hit_box(lx, ly, 31, 60, 738, 286)) {
                    int has_c = (g_gps.fix || (g_gps.sleeping && (g_gps.lat_e5 != 0 || g_gps.lon_e5 != 0)));
                    if (has_c && ly >= 296) {
                        if (lx >= 546 && lx < 590 && g_gps_zoom_mode == 2) {
                            /* [ ◎ ] recenter back onto live GPS fix */
                            g_gps_pan_lon_e5 = 0;
                            g_gps_pan_lat_e5 = 0;
                        } else if (lx >= 590 && lx < 630) {
                            gps_map_zoom_step(0); /* [ - ] zoom out */
                        } else if (lx >= 630 && lx < 670) {
                            gps_map_zoom_step(1); /* [ + ] zoom in */
                        } else if (lx >= 670) {
                            /* Mode pill: COUNTRY -> STREET (2.4km) -> WORLD -> COUNTRY */
                            if (g_gps_zoom_mode == 0) {
                                g_gps_zoom_mode = 1; g_gps_pan_lon_e5 = 0; g_gps_pan_lat_e5 = 0;
                            } else if (g_gps_zoom_mode == 1) {
                                g_gps_span_e5 = 2400; g_gps_pan_lon_e5 = 0; g_gps_pan_lat_e5 = 0; g_gps_zoom_mode = 2;
                            } else {
                                g_gps_zoom_mode = 0; g_gps_pan_lon_e5 = 0; g_gps_pan_lat_e5 = 0;
                            }
                        }
                    } else if (has_c && g_gps_zoom_mode != 2) {
                        /* Tap map canvas in World/Country mode to step closer */
                        gps_map_zoom_step(1);
                    }
                    gps_poll_file();
                    render_gps_screen(&st);
                    x11_blit_full(&x);
                } else if (hit_box(lx, ly, 31, 354, 738, 108)) {
                    gps_poll_file();
                    render_gps_screen(&st);
                    x11_blit_full(&x);
                }
            } else if (page == PAGE_FILM) {
                if (hit_box(lx, ly, 524, 0, 120, 52)) {
                    g_roll_return_page = PAGE_FILM;
                    scan_film_rolls();
                    g_roll_arch_page = 0;
                    page = PAGE_PRINTS;
                    enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                } else if (ly >= 48 && ly < 94) {
                    int ng = -1;
                    if (lx >= 80 && lx < 240) ng = FILM_GRP_COLOUR;
                    else if (lx >= 240 && lx < 400) ng = FILM_GRP_SLIDE;
                    else if (lx >= 400 && lx < 560) ng = FILM_GRP_BW;
                    else if (lx >= 560 && lx < 720) ng = FILM_GRP_CINE;
                    if (ng >= 0 && ng != g_film_browse_grp) {
                        int dir = (ng > g_film_browse_grp) ? 1 : -1;
                        g_film_browse_grp = ng;
                        g_film_browse_pos = 0;
                        g_film_anim_off = dir * 180;
                        render_film_screen(&st);
                        x11_blit_canvas_region(&x, x.wid, 0, 48, LW, LH - 48, 0, 0);
                        film_anim_due = now + 18;
                    }
                } else if (hit_box(lx, ly, 24, 384, 202, 74)) {
                    roll_cycle_exp();
                    render_film_screen(&st);
                    x11_blit_canvas_region(&x, x.wid, 0, 96, LW, LH - 96, 0, 0);
                } else if (hit_box(lx, ly, 232, 384, 214, 74)) {
                    /* Middle button: SETTINGS -> open Film Lab Settings */
                    g_film_set_return = PAGE_FILM;
                    page = PAGE_FILM_SET;
                    enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                } else if (hit_box(lx, ly, 450, 384, 326, 74)) {
                    int cur = film_current_browse_idx();
                    if (cur > 0 && cur == g_film_active_idx) {
                        film_sync_qview_hw(&st, &menu_writes, now);
                        page = PAGE_ROLL;
                        enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                    } else {
                        film_apply_recipe(&st, cur, NULL, now, NULL);
                        roll_start_new();
                        film_sync_qview_hw(&st, &menu_writes, now);
                        page = PAGE_ROLL;
                        enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                    }
                }
            } else if (page == PAGE_ROLL) {
                if (hit_box(lx, ly, 390, 0, 118, 52)) {
                    g_roll_return_page = PAGE_ROLL;
                    scan_film_rolls();
                    g_roll_arch_page = 0;
                    page = PAGE_PRINTS;
                    enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                } else if (hit_box(lx, ly, 508, 0, 136, 52)) {
                    g_film_set_return = PAGE_ROLL;
                    page = PAGE_FILM_SET;
                    enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                } else if (hit_box(lx, ly, 628, 144, 134, 54)) {
                    roll_cycle_exp();
                    render_roll_screen(&st);
                    x11_blit_full(&x);
                } else if (hit_box(lx, ly, 280, 382, 228, 76)) {
                    /* DEVELOP -> Launch In-Camera Safelight Darkroom immediately */
                    page = PAGE_DARKROOM;
#ifndef HOST_PREVIEW
                    if (darkroom_worker <= 0) {
                        int stk = (g_film_active_idx > 0 && g_film_active_idx < FILM_STOCK_COUNT) ? g_film_active_idx : 1;
                        fotos_write_film_gate(1, g_roll_num);
                        darkroom_worker = start_darkroom_worker(x.fd, stk, g_roll_num, &darkroom_fd);
                        darkroom_anim_due = now + 220;
                    }
#endif
                    enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                } else if (hit_box(lx, ly, 512, 382, 128, 76)) {
                    film_sync_browse_to_active();
                    g_film_anim_off = 0;
                    page = PAGE_FILM;
                    enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                } else if (hit_box(lx, ly, 644, 382, 130, 76)) {
                    if (g_roll_count > 0) {
                        roll_start_new();
                        render_roll_screen(&st);
                        x11_blit_full(&x);
                    } else {
                        film_apply_recipe(&st, 0, NULL, now, NULL);
                        film_sync_qview_hw(&st, &menu_writes, now);
                        film_sync_browse_to_active();
                        g_film_anim_off = 0;
                        page = PAGE_FILM;
                        enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                    }
                }
            } else if (page == PAGE_FILM_SET) {
                int act_row = -1;
                if (hit_box(lx, ly, 476, 108, 293, 308)) {
                    if (g_film_set_row == 0) {
                        /* Direct link to Samsung Native Menu to disable stock Quick View permanently */
                        if (pref_dirty) {
                            flush_menu_writes(&menu_writes, 1, st.mode_val);
                            pref_dirty = 0;
                        }
                        stop_ev_input(&parameter_worker, &pending_fields, &ev_worker_active);
                        enter_pill_for_native(&x, &view_mode, "menu");
                        continue;
                    }
                    /* Tapping the right live preview card acts on the currently selected row */
                    act_row = g_film_set_row;
                } else {
                    for (int r = 0; r < 7; r++) {
                        if (!hit_box(lx, ly, 24, 108 + r * 44, 434, 44)) continue;
                        if (r != g_film_set_row && lx < 316) {
                            /* First tap on left label selects row & updates right preview card */
                            g_film_set_row = r;
                            render_film_settings_screen(&st);
                            x11_blit_full(&x);
                        } else {
                            /* Second tap on row OR direct tap on right toggle/value zone acts immediately */
                            g_film_set_row = r;
                            act_row = r;
                        }
                        break;
                    }
                }
                if (act_row >= 0) {
                    if (act_row == 0) {
                        g_film_blind_mode = !g_film_blind_mode;
                        film_cfg_save();
                        film_sync_qview_hw(&st, &menu_writes, now);
                    } else if (act_row == 1) {
                        g_film_jpg_q = (g_film_jpg_q + 1) % 3;
                        film_cfg_save();
                    } else if (act_row == 2) {
                        g_film_date_stamp = !g_film_date_stamp;
                        film_cfg_save();
                    } else if (act_row == 3) {
                        g_film_grain_lvl = (g_film_grain_lvl + 1) % 4;
                        film_cfg_save();
                    } else if (act_row == 4) {
                        g_film_hal_lvl = (g_film_hal_lvl + 1) % 3;
                        film_cfg_save();
                    } else if (act_row == 5) {
                        g_roll_return_page = (g_film_set_return == PAGE_ROLL && g_film_active_idx > 0) ? PAGE_ROLL : PAGE_FILM;
#ifndef HOST_PREVIEW
                        scan_film_rolls();
#endif
                        g_roll_arch_page = 0;
                        page = PAGE_PRINTS;
                        enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                        act_row = -1;
                    } else if (act_row == 6) {
                        g_lens_list_return = PAGE_FILM_SET;
                        g_list_kind = LIST_LENS;
                        list_center_on_current(&st);
                        page = PAGE_LIST;
                        enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                        act_row = -1;
                    }
                    if (act_row >= 0) {
                        render_film_settings_screen(&st);
                        x11_blit_full(&x);
                    }
                }
            } else if (page == PAGE_DARKROOM) {
                if (g_dr.status == DR_RUNNING && darkroom_worker > 0) {
                    if (g_dr_dimmed) {
                        /* First tap brings dimmed screen right back */
                        g_dr_dimmed = 0;
                        render_darkroom_screen(&st);
                        x11_blit_full(&x);
                    } else if (g_dr_ask_stop) {
                        if (hit_box(lx, ly, 152, 376, 234, 56)) {
                            sc2(SYS_KILL, darkroom_worker, 15); /* SIGTERM */
                            while (sc4(SYS_WAIT4, darkroom_worker, 0, 0, 0) == -4) {}
                            darkroom_worker = 0;
                            if (darkroom_fd >= 0) { sc1(SYS_CLOSE, darkroom_fd); darkroom_fd = -1; }
                            g_dr_ask_stop = 0;
                            g_dr_dimmed = 0;
                            g_dr.status = DR_STOPPED;
                            g_dr_rem_sec = 0;
                            render_darkroom_screen(&st);
                            x11_blit_full(&x);
                        } else {
                            g_dr_ask_stop = 0;
                            render_darkroom_screen(&st);
                            x11_blit_full(&x);
                        }
                    } else if (hit_box(lx, ly, 24, 404, 214, 64)) {
                        g_dr_ask_stop = 1;
                        render_darkroom_screen(&st);
                        x11_blit_full(&x);
                    } else if (hit_box(lx, ly, 246, 404, 264, 64)) {
                        g_dr_dimmed = 1;
                        render_darkroom_screen(&st);
                        x11_blit_full(&x);
                    }
                } else {
                    if (hit_box(lx, ly, 24, 404, 368, 64)) {
                        /* LARGE Button 1: SEE PRINTS -> open this roll directly in Standalone Roll Viewer */
                        g_roll_return_page = PAGE_FILM;
#ifndef HOST_PREVIEW
                        scan_film_rolls();
                        int target_ai = 0;
                        for (int ri = 0; ri < g_roll_arch_cnt; ri++) {
                            if (g_roll_arch[ri].roll_num == g_dr_last_roll_num) { target_ai = ri; break; }
                        }
                        if (g_roll_arch_cnt > 0) {
                            open_roll_viewer(target_ai);
                            page = PAGE_ROLL_VIEW;
                        } else {
                            page = PAGE_PRINTS;
                        }
#else
                        page = PAGE_ROLL_VIEW;
#endif
                        enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                    } else if (hit_box(lx, ly, 408, 404, 368, 64)) {
                        /* LARGE Button 2: CHOOSE FILM -> return to Film Card Selection screen */
                        film_sync_browse_to_active();
                        g_film_anim_off = 0;
                        page = PAGE_FILM;
                        enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                    }
                }
            } else if (page == PAGE_PRINTS) {
                /* Level 1: Film Roll Shelf — tap any of the 3 roll cards to enter Standalone Viewer */
                int total_pages = (g_roll_arch_cnt > 0) ? ((g_roll_arch_cnt + 2) / 3) : 1;
                if (ly >= 418 && lx < 180 && g_roll_arch_page > 0) {
                    g_roll_arch_page--;
                    render_prints_screen(&st);
                    x11_blit_full(&x);
                } else if (ly >= 418 && lx > 620 && g_roll_arch_page + 1 < total_pages) {
                    g_roll_arch_page++;
                    render_prints_screen(&st);
                    x11_blit_full(&x);
                } else if (ly >= 60 && ly <= 412) {
                    for (int slot = 0; slot < 3; slot++) {
                        int cx = 24 + slot * 258;
                        int idx = g_roll_arch_page * 3 + slot;
                        if (idx < g_roll_arch_cnt && hit_box(lx, ly, cx, 60, 236, 352)) {
#ifndef HOST_PREVIEW
                            open_roll_viewer(idx);
#endif
                            page = PAGE_ROLL_VIEW;
                            enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                            break;
                        }
                    }
                }
            } else if (page == PAGE_ROLL_VIEW) {
                /* Level 2: Standalone Roll Viewer — bottom [<] | clickable filename (toggles INFO) | [>] ; zoom via 2-finger pinch */
                if (ly >= 426) {
                    if (lx < 110 && g_prints_idx > 0) {
                        g_prints_idx--;
                        prints_reset_zoom();
                        render_roll_view_screen(&st);
                        x11_blit_full(&x);
                    } else if (lx >= 160 && lx <= 640 && g_prints_count > 0) {
                        g_view_show_info = !g_view_show_info;
                        render_roll_view_screen(&st);
                        x11_blit_full(&x);
                    } else if (lx > 690 && g_prints_idx + 1 < g_prints_count) {
                        g_prints_idx++;
                        prints_reset_zoom();
                        render_roll_view_screen(&st);
                        x11_blit_full(&x);
                    }
                }
            } else if (page == PAGE_MENU) {
                if (hit_box(lx, ly, 480, 0, 44, 48)) {
                    menu_page = 0;
                    enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                } else if (hit_box(lx, ly, 524, 0, 44, 48)) {
                    menu_page = 1;
                    enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                } else if (hit_box(lx, ly, 568, 0, 44, 48)) {
                    menu_page = 2;
                    enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                } else {
                    for (int r = 0; r < 6; r++) {
                        if (hit_box(lx, ly, 32, 58 + r * 68, 736, 64)) {
                            int prev_r = menu_row;
                            menu_row = r;
                            if (menu_page == 0 && r == 2) {
                                g_list_kind = LIST_MISO;
                                list_center_on_current(&st);
                                page = PAGE_LIST;
                                enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                            } else if (menu_page == 0 && r == 3) {
                                g_list_kind = LIST_ISORANGE;
                                list_center_on_current(&st);
                                page = PAGE_LIST;
                                enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                            } else if (menu_page == 0 && r == 4) {
                                /* EV is adjusted inline on Home screen (no second EV page!) */
                                page = PAGE_STATUS;
                                enter_full_page(&x, &view_mode, page, menu_page, &st, menu_row);
                            } else if (menu_page == 2 && r == 4) {
                                if (pref_dirty) {
                                    flush_menu_writes(&menu_writes, 1, st.mode_val);
                                    pref_dirty = 0;
                                }
                                stop_ev_input(&parameter_worker, &pending_fields, &ev_worker_active);
                                enter_pill_for_native(&x, &view_mode, "menu");
                            } else if (menu_page == 2 && r == 5) {
                                x11_grab_home_keys(&x, 0);
                                x11_unmap(&x, x.wid);
                                x11_unmap(&x, x.wid_top);
                                x11_unmap_lv_bot(&x);
                                sc1(SYS_CLOSE, x.fd);
                                flush_menu_writes(&menu_writes, 1, st.mode_val);
                                stop_ev_input(&parameter_worker, &pending_fields, &ev_worker_active);
                                send_st_key("click", "pwoff", NULL);
                                sc1(SYS_EXIT, 0);
                            } else {
                                uint32_t off = 0;
                                int32_t nv = 0;
                                if (menu_page == 0) {
                                    if (r == 0) { off = 0x1cc; nv = (st.drive_val + 1) % 5; st.drive_val = nv; }
                                    else if (r == 1) { off = 0x214; nv = (st.meter_val + 1) % 3; st.meter_val = nv; }
                                    else if (r == 5) { off = 0x74; nv = (st.wb_val + 1) % 8; st.wb_val = nv; }
                                } else if (menu_page == 1) {
                                    if (r == 0) { off = 0x5c; nv = (st.quality_val + 1) % 7; st.quality_val = nv; }
                                    else if (r == 1) { off = 0xb0; nv = (st.effect_val + 1) % 9; st.effect_val = nv; }
                                    else if (r == 2) { off = 0x21c; nv = st.cspace_val ? 0 : 1; st.cspace_val = nv; }
                                    else if (r == 3) { off = 0x1b8; nv = (st.peaking_val + 1) % 4; st.peaking_val = nv; st.peaking_lvl = nv ? 2 : 0; }
                                    else if (r == 4) { off = 0x274; nv = (st.grid_val + 1) % 4; st.grid_val = nv; }
                                    else if (r == 5) { off = 0x30c; nv = st.nolens_val ? 0 : 1; st.nolens_val = nv; }
                                } else {
                                    if (r == 0) {
                                        off = 0x278; nv = st.aflamp_val ? 0 : 1; st.aflamp_val = nv;
                                    } else if (r == 1) {
                                        /* Direct Samsung prefman 0x294 (APPPREF_Q_VIEW) injection + SD persist */
                                        off = 0x294;
                                        nv = (st.qview_val + 1) % 4;
                                        st.qview_val = nv;
                                        g_sys_qview = nv;
                                        g_hw_reload_pending = 1;
                                        syscfg_save();
                                    } else if (r == 2) {
                                        /* Direct Samsung prefman 0x2ac (APPPREF_POWER_SAVE) + 0x304/0x300 disable flags */
                                        int cur_ps = (st.dis_pwrsave || st.powersave_val <= 0) ? 0 :
                                                     ((st.powersave_val < 6) ? st.powersave_val : 5);
                                        nv = (cur_ps + 1) % 6;
                                        off = 0x2ac;
                                        st.powersave_val = nv;
                                        st.dis_pwrsave = (nv == 0) ? 1 : 0;
                                        g_sys_pwrsave = nv;
                                        g_hw_reload_pending = 1;
                                        syscfg_save();
                                    } else if (r == 3) {
                                        off = 0x2d0; nv = (st.sound_val + 1) % 4; st.sound_val = nv;
                                    }
                                }
                                if (prev_r != r) {
                                    draw_menu_row(&st, menu_page, prev_r, 0);
                                    x11_blit_canvas_region(&x, x.wid, 32, 58 + prev_r * 68, 736, 65, 0, 0);
                                }
                                draw_menu_row(&st, menu_page, r, 1);
                                x11_blit_canvas_region(&x, x.wid, 32, 58 + r * 68, 736, 65, 0, 0);
                                queue_menu_write(&menu_writes, off, nv, now);
                                if (off == 0x2ac) {
                                    int dis = (nv == 0) ? 1 : 0;
                                    if (nv > 0) queue_menu_write(&menu_writes, 0x2a8, nv, now); /* APPPREF_DISPLAY_SAVE */
                                    queue_menu_write(&menu_writes, 0x304, dis, now); /* APPPREF_B_DISABLE_POWER_SAVE */
                                    queue_menu_write(&menu_writes, 0x300, dis, now); /* APPPREF_B_DISABLE_DISPLAY_SAVE */
                                } else if (off == 0x1b8) {
                                    queue_menu_write(&menu_writes, 0x7c0, nv ? 2 : 0, now); /* v1.18 FOCUS_PEAKING_LEVEL */
                                    queue_menu_write(&menu_writes, 0x1b4, nv ? 1 : 0, now); /* MF_ASSIST Enlarge x5 */
                                    if (nv) queue_menu_write(&menu_writes, 0x184, 2, now);
                                }
                                pref_dirty = 1;
                            }
                            break;
                        }
                    }
                }
            }
        }
    }

    stop_ev_input(&parameter_worker, &pending_fields, &ev_worker_active);
    if (state_fd >= 0) sc1(SYS_CLOSE, state_fd);
    for (int k = 1; k < nfds; k++) sc1(SYS_CLOSE, pfds[k].fd);
    sc1(SYS_CLOSE, x.fd);
    sc1(SYS_EXIT, 75); /* Restart with fresh X resources and input devices. */
}

#ifndef HOST_PREVIEW
__attribute__((naked)) void _start(void) {
    __asm__ volatile(
        "bic sp, sp, #7\n"
        "bl arm_main\n"
        "mov r0, #0\n"
        "mov r7, #1\n"
        "svc #0\n"
    );
}
#endif
