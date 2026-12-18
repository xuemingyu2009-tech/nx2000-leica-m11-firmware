/*
 * Leica FOTOS Wireless Photo Transfer Server & Camera QR UI for Samsung NX2000
 *
 * - Camera-side PAGE_FOTOS: Apple-verified Wi-Fi Join QR + Gallery URL QR + Live Transfer Telemetry
 * - Pure-C Freestanding HTTP/1.1 Server on Port 80 (0.0.0.0:80, zero libc, zero FPU, zero 64-bit div)
 *   - GET /                       : Authentic Leica FOTOS Mobile Web App (single-file SPA)
 *   - GET /api/info               : Live camera model, active M-lens, active film stock, counts
 *   - GET /api/photos             : Fast DCIM + 100MFILM scan with RAW (.SRW) pairing & Roll grouping
 *   - GET /api/thumb/<dir>/<file> : Ultra-fast APP1 EXIF embedded thumbnail extractor (~8KB vs 6MB)
 *   - GET /api/exif/<dir>/<file>  : Pure-C EXIF parser (shutter, aperture, ISO, lens, date, GPS)
 *   - GET /api/file/<dir>/<file>  : Lossless full-res JPG / SRW streaming (?dl=1 attachment)
 *   - GET /api/zip?f=...          : Streaming STORE-method ZIP archive with IEEE CRC32 for multi-select
 *   - GET /DCIM/<dir>/<file>      : Backward-compatible direct file access
 */

#ifndef LEICA_FOTOS_H
#define LEICA_FOTOS_H

#include "leica_fotos_assets.h"

#define FOTOS_STAT_PATH      "/tmp/m11_fotos_stat"
#define FOTOS_CAM_PATH       "/tmp/m11_fotos_cam"
#define FOTOS_GATE_PATH      "/tmp/m11_fotos_gate"
#define FOTOS_FILM_SKIP_PATH "/tmp/m11_film_skip.txt"
#define FOTOS_PAUSE_PATH     "/tmp/m11_fotos_pause"
#define FOTOS_THMB_TMP_PATH  "/tmp/m11_thmb.tmp"
#define FOTOS_MAX_ITEMS      131072
#define FOTOS_INIT_ITEMS     4096
#define FOTOS_MAX_DIRS       64
#define FOTOS_MAX_ROLLS      1024
#define FOTOS_INIT_ROLLS     256
#define FOTOS_MAX_ZIP        32
#define FOTOS_RAW_INIT_SZ    4096
#define FOTOS_RAW_MAX_SZ     32768
#define FOTOS_SZ_CACHE_SZ    1024
#define FOTOS_SZ_MASK        (FOTOS_SZ_CACHE_SZ - 1)
#define FOTOS_JSONBUF_SZ     262144
#define FOTOS_MAX_SKIP       256

#ifdef HOST_PREVIEW
static const char *g_fotos_dcim_root = "/tmp/m11_fotos_demo/DCIM";
#else
static const char *g_fotos_dcim_root = "/mnt/mmc/DCIM";
#endif

#ifndef FOTOS_SERVER_ONLY

typedef struct {
    int      srv_alive;
    uint32_t tx_count;
    char     client_ip[24];
    char     last_file[40];
} FotosStat;

static FotosStat g_fotos_stat;

/* ============================================================================
 * 1. Camera-Side Live Telemetry & PAGE_FOTOS QR UI (800x480 Leica M11-P Style)
 * ============================================================================ */

static void fotos_set_pause_sec(uint32_t dur_sec) {
#ifndef HOST_PREVIEW
    struct { uint32_t sec, nsec; } ts = {0, 0};
    sc2(SYS_CLOCK_GETTIME, 1, (long)&ts); /* CLOCK_MONOTONIC */
    uint32_t until = ts.sec + dur_sec;
    char buf[20];
    int_to_str((int)until, buf);
    str_cat(buf, "\n", sizeof(buf));
    long fd = sc3(SYS_OPEN, (long)FOTOS_PAUSE_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        write_all((int)fd, buf, (uint32_t)str_len(buf));
        sc1(SYS_CLOSE, fd);
    }
#else
    (void)dur_sec;
#endif
}

static void fotos_clear_pause(void) {
#ifndef HOST_PREVIEW
    sc1(SYS_UNLINK, (long)FOTOS_PAUSE_PATH);
#endif
}

static void fotos_write_film_gate(int hold_inc, int dev_roll) {
#ifndef HOST_PREVIEW
    static int s_last_hold = -1;
    static int s_last_dev_roll = -1;
    if (hold_inc == s_last_hold && dev_roll == s_last_dev_roll) return;
    s_last_hold = hold_inc;
    s_last_dev_roll = dev_roll;
    char buf[64], nb[16];
    buf[0] = 0;
    str_cat(buf, "HOLD_INC=", sizeof(buf));
    str_cat(buf, hold_inc ? "1\nDEV_ROLL=" : "0\nDEV_ROLL=", sizeof(buf));
    int_to_str(dev_roll > 0 ? dev_roll : 0, nb);
    str_cat(buf, nb, sizeof(buf));
    str_cat(buf, "\n", sizeof(buf));
    long fd = sc3(SYS_OPEN, (long)"/tmp/m11_fotos_gate.tmp", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        write_all((int)fd, buf, (uint32_t)str_len(buf));
        sc1(SYS_CLOSE, fd);
        sc2(SYS_RENAME, (long)"/tmp/m11_fotos_gate.tmp", (long)FOTOS_GATE_PATH);
    }
#else
    (void)hold_inc; (void)dev_roll;
#endif
}

static void fotos_record_film_skip(const char *full_jpg_path) {
#ifndef HOST_PREVIEW
    if (!full_jpg_path || !full_jpg_path[0]) return;
    const char *rel = full_jpg_path;
    for (const char *p = full_jpg_path; *p; p++) {
        if (p[0] == '/' && p[1] == 'D' && p[2] == 'C' && p[3] == 'I' && p[4] == 'M' && p[5] == '/') {
            rel = p + 6;
            break;
        }
    }
    if (!rel[0]) return;
    char line[72];
    str_copy(line, rel, sizeof(line) - 2);
    str_cat(line, "\n", sizeof(line));
    long fd = sc3(SYS_OPEN, (long)FOTOS_FILM_SKIP_PATH, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) {
        write_all((int)fd, line, (uint32_t)str_len(line));
        sc1(SYS_CLOSE, fd);
    }
#else
    (void)full_jpg_path;
#endif
}

static void fotos_write_cam_meta(const CamState *st) {
#ifndef HOST_PREVIEW
    char buf[384], nb[16];
    buf[0] = 0;
    str_cat(buf, "LENS=", sizeof(buf));
    if (g_lens_active_idx >= 0 && g_lens_name[0]) {
        str_cat(buf, g_lens_name, sizeof(buf));
        if (g_lens_focal[0]) { str_cat(buf, " ", sizeof(buf)); str_cat(buf, g_lens_focal, sizeof(buf)); str_cat(buf, "mm", sizeof(buf)); }
        if (g_lens_ap[0])    { str_cat(buf, " f/", sizeof(buf)); str_cat(buf, g_lens_ap, sizeof(buf)); }
    } else {
        str_cat(buf, "Uncoded M-Lens", sizeof(buf));
    }
    str_cat(buf, "\nFILM=", sizeof(buf));
    if (g_film_active_idx > 0 && g_film_active_idx < FILM_STOCK_COUNT) {
        str_cat(buf, FILM_STOCKS[g_film_active_idx].name, sizeof(buf));
    } else {
        str_cat(buf, "Standard", sizeof(buf));
    }
    if (st) {
        int bp = (st->bat_level >= 4) ? 100 : (st->bat_level <= 0 ? 10 : st->bat_level * 25);
        str_cat(buf, "\nBAT=", sizeof(buf));
        int_to_str(bp, nb); str_cat(buf, nb, sizeof(buf));
        str_cat(buf, "\nFREE=", sizeof(buf));
        int_to_str((int)st->remain_shots, nb); str_cat(buf, nb, sizeof(buf));
        str_cat(buf, "\nMODE=", sizeof(buf));
        str_cat(buf, (st->mode_val == 3 || st->mode_val == 9) ? "M" : (st->mode_val == 2 ? "S" : "P"), sizeof(buf));
    }
    str_cat(buf, "\n", sizeof(buf));
    long fd = sc3(SYS_OPEN, (long)FOTOS_CAM_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        write_all((int)fd, buf, (uint32_t)str_len(buf));
        sc1(SYS_CLOSE, fd);
    }
#else
    (void)st;
#endif
}

static int fotos_poll_stat(void) {
#ifdef HOST_PREVIEW
    return 0;
#else
    long fd = sc3(SYS_OPEN, (long)FOTOS_STAT_PATH, O_RDONLY, 0);
    if (fd < 0) return 0;
    char buf[256];
    long n = sc3(SYS_READ, fd, (long)buf, (long)(sizeof(buf) - 1));
    sc1(SYS_CLOSE, fd);
    if (n <= 0) return 0;
    buf[n] = 0;

    FotosStat ns;
    memset(&ns, 0, sizeof(ns));
    ns.srv_alive = g_fotos_stat.srv_alive;
    for (int i = 0; i < (int)n; i++) {
        if (i == 0 || buf[i - 1] == '\n') {
            int eq = i;
            while (eq < (int)n && buf[eq] != '=' && buf[eq] != '\n') eq++;
            if (eq >= (int)n || buf[eq] != '=') continue;
            int end = eq + 1;
            while (end < (int)n && buf[end] != '\n' && buf[end] != '\r') end++;
            char val[48];
            int vl = end - (eq + 1);
            if (vl >= (int)sizeof(val)) vl = (int)sizeof(val) - 1;
            for (int k = 0; k < vl; k++) val[k] = buf[eq + 1 + k];
            val[vl] = 0;
            int kl = eq - i;
            if (kl == 5 && buf[i]=='A' && buf[i+1]=='L' && buf[i+2]=='I') ns.srv_alive = (val[0] == '1');
            else if (kl == 2 && buf[i]=='T' && buf[i+1]=='X') {
                uint32_t v = 0;
                for (int k = 0; val[k] >= '0' && val[k] <= '9'; k++) v = v * 10u + (uint32_t)(val[k] - '0');
                ns.tx_count = v;
            }
            else if (kl == 2 && buf[i]=='I' && buf[i+1]=='P') str_copy(ns.client_ip, val, sizeof(ns.client_ip));
            else if (kl == 4 && buf[i]=='L' && buf[i+1]=='A' && buf[i+2]=='S' && buf[i+3]=='T') str_copy(ns.last_file, val, sizeof(ns.last_file));
        }
    }
    int chg = (ns.srv_alive != g_fotos_stat.srv_alive ||
               ns.tx_count != g_fotos_stat.tx_count ||
               !str_equal(ns.client_ip, g_fotos_stat.client_ip) ||
               !str_equal(ns.last_file, g_fotos_stat.last_file));
    g_fotos_stat = ns;
    return chg;
#endif
}

static void draw_fotos_qr_matrix(int cx, int cy, int n, int bpr, const uint8_t *bits, int mod_px, int box_sz) {
    int bx = cx - (box_sz >> 1);
    int by = cy - (box_sz >> 1);
    fill_round_rect(bx, by, box_sz, box_sz, 10, C_WHITE, 0xFFD0D6DEu, 1);
    int qr_px = n * mod_px;
    int ox = cx - (qr_px >> 1);
    int oy = cy - (qr_px >> 1);
    for (int r = 0; r < n; r++) {
        const uint8_t *row = bits + r * bpr;
        int py = oy + r * mod_px;
        for (int c = 0; c < n; c++) {
            if (row[c >> 3] & (1u << (c & 7))) {
                fill_rect(ox + c * mod_px, py, mod_px, mod_px, C_BLACK);
            }
        }
    }
}

/* Partial-update helper for the right-hand live transfer status card on PAGE_FOTOS */
static void draw_fotos_status_panel(const CamState *st) {
    const int PX = 534, PY = 64, PW_C = 242, PH_C = 392;
    fill_round_rect(PX, PY, PW_C, PH_C, 12, 0xFF0C0F14u, 0xFF232A33u, 1);

    /* Authentic Leica Red Dot + FOTOS title */
    fill_circle(PX + 32, PY + 34, 14, C_RED);
    draw_text_center_v(PX + 32, PY + 34, "L", 2, C_WHITE);
    draw_text(PX + 58, PY + 20, "LEICA FOTOS", 2, C_WHITE);
    draw_text(PX + 58, PY + 42, "WIRELESS TRANSFER", 1, C_DIM);

    fill_rect(PX + 18, PY + 68, PW_C - 36, 1, 0xFF1F262Fu);

    int ready = (st->wifi_on > 0);
    int alive = g_fotos_stat.srv_alive;
    uint32_t dot_col = (ready && alive) ? C_GREEN : (st->wifi_on < 0 ? C_RED : C_AMBER);
    const char *st_txt = (ready && alive) ? "SERVER LIVE  :80" :
                         (ready ? "STARTING HTTP..." : "STARTING WI-FI...");
    fill_circle(PX + 24, PY + 90, 4, dot_col);
    draw_text(PX + 36, PY + 84, st_txt, 1, dot_col);

    /* Live device & transfer rows */
    draw_text(PX + 18, PY + 114, "CONNECTED PHONE", 1, C_DIM);
    draw_text(PX + 18, PY + 132, g_fotos_stat.client_ip[0] ? g_fotos_stat.client_ip : "Waiting for scan...", 2,
              g_fotos_stat.client_ip[0] ? C_WHITE : C_GRAY);

    draw_text(PX + 18, PY + 168, "TRANSFERRED", 1, C_DIM);
    char txb[32], nb[12];
    int_to_str((int)g_fotos_stat.tx_count, nb);
    str_copy(txb, nb, sizeof(txb));
    str_cat(txb, g_fotos_stat.tx_count == 1u ? " photo" : " photos", sizeof(txb));
    draw_text(PX + 18, PY + 186, txb, 2, g_fotos_stat.tx_count > 0u ? C_GREEN : C_WHITE);

    if (g_fotos_stat.last_file[0]) {
        draw_text(PX + 18, PY + 216, g_fotos_stat.last_file, 1, C_GRAY);
    }

    fill_rect(PX + 18, PY + 244, PW_C - 36, 1, 0xFF1F262Fu);

    draw_text(PX + 18, PY + 260, "FEATURES", 1, C_DIM);
    draw_text(PX + 18, PY + 279, "- Full-Res JPG & SRW RAW", 1, C_GRAY);
    draw_text(PX + 18, PY + 297, "- Developed Film Rolls", 1, C_GRAY);
    draw_text(PX + 18, PY + 315, "- Batch ZIP  /  No App", 1, C_GRAY);

    /* Bottom return tile to Wi-Fi / GPS Hub */
    fill_round_rect(PX + 18, PY + 338, PW_C - 36, 40, 8, C_TILE_BG, C_TILE_EDGE, 1);
    draw_text_center_v(PX + (PW_C >> 1), PY + 358, "WI-FI & GPS HUB", 1, C_WHITE);
}

static void render_fotos_screen(const CamState *st) {
    fill_rect(0, 0, LW, LH, C_BLACK);
    draw_top_header(st, "LEICA FOTOS", 1);

    int ready = (st->wifi_on > 0);
    uint32_t bc = ready ? C_GREEN : (st->wifi_on < 0 ? C_RED : C_AMBER);
    draw_text_right(638, 19, ready ? "HOTSPOT READY" : "STARTING...", 1, bc);

    /* Card 1 (Left, x=24..266): Step 1 — Join Camera Wi-Fi QR (29x29 @ 6px = 174px inside 216px box) */
    fill_round_rect(24, 64, 242, 392, 12, 0xFF0C0F14u, 0xFF232A33u, 1);
    fill_circle(48, 92, 11, C_RED);
    draw_text_center_v(48, 92, "1", 1, C_WHITE);
    draw_text(68, 84, "JOIN WI-FI", 2, C_WHITE);
    draw_fotos_qr_matrix(145, 226, FOTOS_QR_WIFI_N, FOTOS_QR_WIFI_BPR, FOTOS_QR_WIFI_BITS, 6, 214);
    draw_text_center(145, 354, "NX2000-ESP32", 2, C_WHITE);
    draw_text_center(145, 384, "PASS: NxEsp32-783264", 1, C_GRAY);
    draw_text_center(145, 412, "Scan with Phone Camera", 1, C_DIM);

    /* Card 2 (Center, x=279..521): Step 2 — Open Leica FOTOS Gallery QR (25x25 @ 6px = 150px inside 214px box) */
    fill_round_rect(279, 64, 242, 392, 12, 0xFF0C0F14u, 0xFF232A33u, 1);
    fill_circle(303, 92, 11, C_WHITE);
    draw_text_center_v(303, 92, "2", 1, C_BLACK);
    draw_text(323, 84, "OPEN FOTOS", 2, C_WHITE);
    draw_fotos_qr_matrix(400, 226, FOTOS_QR_URL_N, FOTOS_QR_URL_BPR, FOTOS_QR_URL_BITS, 6, 214);
    draw_text_center(400, 354, "http://192.168.0.1", 2, C_WHITE);
    draw_text_center(400, 384, "Safari / Chrome Gallery", 1, C_GRAY);
    draw_text_center(400, 412, "iOS & Android Supported", 1, C_DIM);

    /* Card 3 (Right, x=534..776): Live Server & Transfer Status */
    draw_fotos_status_panel(st);
}

#endif /* !FOTOS_SERVER_ONLY */

#ifndef FOTOS_UI_ONLY

/* ============================================================================
 * 2. Pure-C Freestanding Leica FOTOS HTTP/1.1 Server (Port 80)
 * ============================================================================ */

#ifdef HOST_PREVIEW
#include <stdlib.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <dirent.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <sys/stat.h>
#endif

static int fotos_sock_send(int fd, const void *buf, uint32_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    uint32_t sent = 0;
    while (sent < len) {
#ifdef HOST_PREVIEW
        ssize_t n = send(fd, p + sent, (size_t)(len - sent), 0);
#else
        /* SYS_SEND (289) with MSG_NOSIGNAL (0x4000) -> client disconnect NEVER raises SIGPIPE! */
        long n = sc4(SYS_SEND, fd, (long)(p + sent), (long)(len - sent), 0x4000);
#endif
        if (n <= 0) return -1;
        sent += (uint32_t)n;
    }
    return 0;
}

static int fotos_open_ro(const char *path) {
#ifdef HOST_PREVIEW
    return open(path, O_RDONLY);
#else
    return (int)sc3(SYS_OPEN, (long)path, O_RDONLY, 0);
#endif
}

static void fotos_close_fd(int fd) {
    if (fd < 0) return;
#ifdef HOST_PREVIEW
    close(fd);
#else
    sc1(SYS_CLOSE, fd);
#endif
}

static long fotos_read_fd(int fd, void *buf, uint32_t len) {
#ifdef HOST_PREVIEW
    return (long)read(fd, buf, (size_t)len);
#else
    return sc3(SYS_READ, fd, (long)buf, (long)len);
#endif
}

static uint32_t fotos_file_size(int fd) {
#ifdef HOST_PREVIEW
    off_t sz = lseek(fd, 0, SEEK_END);
    lseek(fd, 0, SEEK_SET);
    return (sz > 0) ? (uint32_t)sz : 0u;
#else
    long sz = sc3(SYS_LSEEK, fd, 0, 2); /* SEEK_END = 2 */
    sc3(SYS_LSEEK, fd, 0, 0);          /* SEEK_SET = 0 */
    return (sz > 0) ? (uint32_t)sz : 0u;
#endif
}

static void fotos_u32_str(uint32_t v, char *out) {
    char tmp[16];
    int n = 0;
    if (v == 0u) { out[0] = '0'; out[1] = 0; return; }
    while (v > 0u && n < 12) {
        uint32_t rem = 0;
        v = udiv32(v, 10u, &rem);
        tmp[n++] = (char)('0' + rem);
    }
    for (int i = 0; i < n; i++) out[i] = tmp[n - 1 - i];
    out[n] = 0;
}

static int fotos_str_ci_ends(const char *s, const char *suf) {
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

static int fotos_hex_nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static void fotos_url_decode(const char *src, char *dst, int cap) {
    int o = 0;
    for (int i = 0; src[i] && o + 1 < cap; i++) {
        if (src[i] == '%' && src[i + 1] && src[i + 2]) {
            int hi = fotos_hex_nibble(src[i + 1]);
            int lo = fotos_hex_nibble(src[i + 2]);
            if (hi >= 0 && lo >= 0) {
                dst[o++] = (char)((hi << 4) | lo);
                i += 2;
                continue;
            }
        }
        dst[o++] = src[i];
    }
    dst[o] = 0;
}

/* Strictly validate "<dir>/<file>" with zero path traversal ("..") */
static int fotos_safe_rel(const char *rel) {
    int slashes = 0;
    if (!rel || !rel[0] || rel[0] == '/' || rel[0] == '.') return 0;
    for (int i = 0; rel[i]; i++) {
        char c = rel[i];
        if (c == '/') {
            slashes++;
            if (slashes > 1 || rel[i + 1] == 0 || rel[i + 1] == '.') return 0;
        } else if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                     (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) {
            return 0;
        }
        if (c == '.' && rel[i + 1] == '.') return 0;
    }
    return slashes == 1;
}

static void fotos_build_fullpath(const char *rel, char *out, int cap) {
    str_copy(out, g_fotos_dcim_root, cap);
    str_cat(out, "/", cap);
    str_cat(out, rel, cap);
}

static void fotos_json_esc(char *dst, int cap, const char *s) {
    int o = str_len(dst);
    for (int i = 0; s && s[i] && o + 2 < cap; i++) {
        char c = s[i];
        if (c == '"' || c == '\\') { dst[o++] = '\\'; dst[o++] = c; }
        else if ((uint8_t)c >= 0x20u) dst[o++] = c;
    }
    dst[o] = 0;
}

/* Live transfer telemetry update for camera PAGE_FOTOS */
static uint32_t g_srv_tx_cnt = 0;
static char     g_srv_last_ip[24];
static char     g_srv_last_file[40];

static void fotos_save_stat_file(void) {
    char buf[192], nb[16];
    buf[0] = 0;
    str_cat(buf, "ALIVE=1\nTX=", sizeof(buf));
    fotos_u32_str(g_srv_tx_cnt, nb);
    str_cat(buf, nb, sizeof(buf));
    str_cat(buf, "\nIP=", sizeof(buf));
    str_cat(buf, g_srv_last_ip, sizeof(buf));
    str_cat(buf, "\nLAST=", sizeof(buf));
    str_cat(buf, g_srv_last_file, sizeof(buf));
    str_cat(buf, "\n", sizeof(buf));
#ifdef HOST_PREVIEW
    int fd = open(FOTOS_STAT_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) { ssize_t r = write(fd, buf, (size_t)str_len(buf)); (void)r; close(fd); }
#else
    long fd = sc3(SYS_OPEN, (long)FOTOS_STAT_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        write_all((int)fd, buf, (uint32_t)str_len(buf));
        sc1(SYS_CLOSE, fd);
    }
#endif
}

static void fotos_send_hdr(int cfd, const char *status, const char *ctype, uint32_t clen, const char *extra) {
    char hdr[640], nb[16];
    hdr[0] = 0;
    str_cat(hdr, "HTTP/1.1 ", sizeof(hdr));
    str_cat(hdr, status, sizeof(hdr));
    str_cat(hdr, "\r\nContent-Type: ", sizeof(hdr));
    str_cat(hdr, ctype, sizeof(hdr));
    str_cat(hdr, "\r\nContent-Length: ", sizeof(hdr));
    fotos_u32_str(clen, nb);
    str_cat(hdr, nb, sizeof(hdr));
    str_cat(hdr, "\r\nAccess-Control-Allow-Origin: *"
                 "\r\nAccess-Control-Allow-Methods: GET, POST, OPTIONS"
                 "\r\nAccess-Control-Allow-Headers: Content-Type", sizeof(hdr));
    if (extra && extra[0]) {
        str_cat(hdr, "\r\n", sizeof(hdr));
        str_cat(hdr, extra, sizeof(hdr));
    }
    str_cat(hdr, "\r\nConnection: close\r\n\r\n", sizeof(hdr));
    fotos_sock_send(cfd, hdr, (uint32_t)str_len(hdr));
}

/* ---- Compact 32-Byte Photo Index Structures (Ephemeral Dynamic Scan — 0 Bytes Pinned Between Requests!) ---- */
typedef struct {
    uint8_t  dir_idx;   /* index into g_f_dirs[0..FOTOS_MAX_DIRS-1] */
    uint8_t  raw_ext;   /* 0=none, 1=.SRW, 2=.DNG, 3=.srw, 4=.dng */
    uint16_t roll;      /* 0=camera JPG, 1..999=100MFILM roll number */
    char     name[28];  /* e.g. "SAM_3100.JPG" or "R035_003.JPG" */
} FotosEntry;

typedef struct {
    int     roll;
    int     count;
    uint8_t meta_loaded;
    char    film[28];
    char    date[24];
    char    lens[36];
    char    cover[56];
} FotosRoll;

typedef struct {
    uint32_t h1;
    uint32_t h2;
    uint32_t h3;
    uint8_t  ext;       /* 0=empty, 1=.SRW, 2=.DNG, 3=.srw, 4=.dng */
    uint8_t  pad[3];
} FotosRawSlot;

typedef struct {
    uint32_t h1;
    uint32_t h2;
    uint32_t h3;
    uint32_t size;      /* 0=empty */
} FotosSizeCache;

typedef struct {
    FotosEntry   *items;
    int           item_cap;
    FotosRoll    *rolls;
    int           roll_cap;
    FotosRawSlot *rawhash;
    int           raw_cap;
    char         *jsonbuf;
    char          skip_ids[FOTOS_MAX_SKIP][56];
    int           skip_cnt;
} FotosArena;

static char           g_f_dirs[FOTOS_MAX_DIRS][20];
static int            g_f_dir_cnt = 0;
static FotosArena    *g_f_arena = NULL;
static int            g_f_last_total = 0;
static FotosSizeCache g_f_szcache[FOTOS_SZ_CACHE_SZ]; /* Tiny 16KB static size cache */
static uint8_t        g_f_iobuf[65536];               /* 64KB multipurpose I/O, EXIF & thumb buffer */

#define g_f_items   (g_f_arena->items)
#define g_f_rolls   (g_f_arena->rolls)
#define g_f_jsonbuf (g_f_arena->jsonbuf)
#define g_f_rawhash (g_f_arena->rawhash)

static void *fotos_alloc_pages(uint32_t bytes) {
#ifdef HOST_PREVIEW
    return calloc(1, (size_t)bytes);
#else
    uint32_t sz = (bytes + 4095u) & ~4095u;
    long addr = sc6(SYS_MMAP2, 0, (long)sz, 3 /* PROT_READ|PROT_WRITE */, 0x22 /* MAP_PRIVATE|MAP_ANON */, -1, 0);
    if ((unsigned long)addr >= (unsigned long)-4095L) return NULL;
    return (void *)addr;
#endif
}

static void fotos_free_pages(void *ptr, uint32_t bytes) {
    if (!ptr) return;
#ifdef HOST_PREVIEW
    (void)bytes;
    free(ptr);
#else
    uint32_t sz = (bytes + 4095u) & ~4095u;
    sc2(SYS_MUNMAP, (long)ptr, (long)sz);
#endif
}

static void fotos_release_arena(void) {
    if (!g_f_arena) return;
    if (g_f_arena->items)   fotos_free_pages(g_f_arena->items,   (uint32_t)g_f_arena->item_cap * (uint32_t)sizeof(FotosEntry));
    if (g_f_arena->rolls)   fotos_free_pages(g_f_arena->rolls,   (uint32_t)g_f_arena->roll_cap * (uint32_t)sizeof(FotosRoll));
    if (g_f_arena->rawhash) fotos_free_pages(g_f_arena->rawhash, (uint32_t)g_f_arena->raw_cap  * (uint32_t)sizeof(FotosRawSlot));
    if (g_f_arena->jsonbuf) fotos_free_pages(g_f_arena->jsonbuf, FOTOS_JSONBUF_SZ);
    fotos_free_pages(g_f_arena, (uint32_t)sizeof(FotosArena));
    g_f_arena = NULL;
}

/* Allocate lean ~500KB ephemeral scan arena (auto-grows up to 131K items if needed; freed immediately after request!) */
static int fotos_ensure_arena(void) {
    if (g_f_arena) return 1;
    FotosArena *a = (FotosArena *)fotos_alloc_pages((uint32_t)sizeof(FotosArena));
    if (!a) return 0;
    a->item_cap = FOTOS_INIT_ITEMS;
    a->roll_cap = FOTOS_INIT_ROLLS;
    a->raw_cap  = FOTOS_RAW_INIT_SZ;
    a->items    = (FotosEntry *)fotos_alloc_pages((uint32_t)a->item_cap * (uint32_t)sizeof(FotosEntry));
    a->rolls    = (FotosRoll *)fotos_alloc_pages((uint32_t)a->roll_cap * (uint32_t)sizeof(FotosRoll));
    a->rawhash  = (FotosRawSlot *)fotos_alloc_pages((uint32_t)a->raw_cap * (uint32_t)sizeof(FotosRawSlot));
    a->jsonbuf  = (char *)fotos_alloc_pages(FOTOS_JSONBUF_SZ);
    g_f_arena = a;
    if (!a->items || !a->rolls || !a->rawhash || !a->jsonbuf) {
        fotos_release_arena();
        return 0;
    }
    return 1;
}

static int fotos_grow_items(void) {
    if (!g_f_arena || g_f_arena->item_cap >= FOTOS_MAX_ITEMS) return 0;
    int old_cap = g_f_arena->item_cap;
    int new_cap = old_cap << 1;
    if (new_cap > FOTOS_MAX_ITEMS) new_cap = FOTOS_MAX_ITEMS;
    FotosEntry *ni = (FotosEntry *)fotos_alloc_pages((uint32_t)new_cap * (uint32_t)sizeof(FotosEntry));
    if (!ni) return 0;
    memcpy(ni, g_f_arena->items, (size_t)((uint32_t)old_cap * (uint32_t)sizeof(FotosEntry)));
    fotos_free_pages(g_f_arena->items, (uint32_t)old_cap * (uint32_t)sizeof(FotosEntry));
    g_f_arena->items = ni;
    g_f_arena->item_cap = new_cap;
    return 1;
}

static int fotos_grow_rolls(void) {
    if (!g_f_arena || g_f_arena->roll_cap >= FOTOS_MAX_ROLLS) return 0;
    int old_cap = g_f_arena->roll_cap;
    int new_cap = old_cap << 1;
    if (new_cap > FOTOS_MAX_ROLLS) new_cap = FOTOS_MAX_ROLLS;
    FotosRoll *nr = (FotosRoll *)fotos_alloc_pages((uint32_t)new_cap * (uint32_t)sizeof(FotosRoll));
    if (!nr) return 0;
    memcpy(nr, g_f_arena->rolls, (size_t)((uint32_t)old_cap * (uint32_t)sizeof(FotosRoll)));
    fotos_free_pages(g_f_arena->rolls, (uint32_t)old_cap * (uint32_t)sizeof(FotosRoll));
    g_f_arena->rolls = nr;
    g_f_arena->roll_cap = new_cap;
    return 1;
}

static int fotos_grow_rawhash(void) {
    if (!g_f_arena || g_f_arena->raw_cap >= FOTOS_RAW_MAX_SZ) return 0;
    int old_cap = g_f_arena->raw_cap;
    int new_cap = old_cap << 1;
    if (new_cap > FOTOS_RAW_MAX_SZ) new_cap = FOTOS_RAW_MAX_SZ;
    FotosRawSlot *nh = (FotosRawSlot *)fotos_alloc_pages((uint32_t)new_cap * (uint32_t)sizeof(FotosRawSlot));
    if (!nh) return 0;
    uint32_t nmask = (uint32_t)(new_cap - 1);
    for (int i = 0; i < old_cap; i++) {
        FotosRawSlot *os = &g_f_arena->rawhash[i];
        if (os->ext == 0) continue;
        uint32_t idx = os->h1 & nmask;
        for (int probe = 0; probe < 32; probe++) {
            FotosRawSlot *ns = &nh[(idx + (uint32_t)probe) & nmask];
            if (ns->ext == 0) { *ns = *os; break; }
        }
    }
    fotos_free_pages(g_f_arena->rawhash, (uint32_t)old_cap * (uint32_t)sizeof(FotosRawSlot));
    g_f_arena->rawhash = nh;
    g_f_arena->raw_cap = new_cap;
    return 1;
}

static void fotos_read_gate(int *out_hold_inc, int *out_dev_roll) {
    int hold = 0, droll = 0;
    int fd = fotos_open_ro(FOTOS_GATE_PATH);
    if (fd >= 0) {
        char buf[128];
        long n = fotos_read_fd(fd, buf, (uint32_t)(sizeof(buf) - 1));
        fotos_close_fd(fd);
        if (n > 0) {
            buf[n] = 0;
            for (int i = 0; i < (int)n; i++) {
                if (i == 0 || buf[i - 1] == '\n') {
                    if (i + 9 < (int)n && buf[i]=='H' && buf[i+1]=='O' && buf[i+2]=='L' && buf[i+3]=='D' && buf[i+8]=='=') {
                        hold = (buf[i + 9] == '1') ? 1 : 0;
                    } else if (i + 9 < (int)n && buf[i]=='D' && buf[i+1]=='E' && buf[i+2]=='V' && buf[i+8]=='=') {
                        int v = 0;
                        for (int k = i + 9; k < (int)n && buf[k] >= '0' && buf[k] <= '9'; k++) v = v * 10 + (buf[k] - '0');
                        droll = v;
                    }
                }
            }
        }
    }
    if (out_hold_inc) *out_hold_inc = hold;
    if (out_dev_roll) *out_dev_roll = droll;
}

static void fotos_add_skip_rel(const char *rel) {
    if (!g_f_arena || !rel || !rel[0]) return;
    if (g_f_arena->skip_cnt >= FOTOS_MAX_SKIP) return;
    for (int i = 0; i < g_f_arena->skip_cnt; i++) {
        if (str_equal(g_f_arena->skip_ids[i], rel)) return;
    }
    str_copy(g_f_arena->skip_ids[g_f_arena->skip_cnt++], rel, 56);
}

static void fotos_load_film_skips(void) {
    if (!g_f_arena) return;
    g_f_arena->skip_cnt = 0;
    /* 1. Session RAM skip list (all frames shot in Film Page during current power cycle) */
    int fd = fotos_open_ro(FOTOS_FILM_SKIP_PATH);
    if (fd >= 0) {
        char buf[4096];
        long n = fotos_read_fd(fd, buf, (uint32_t)(sizeof(buf) - 1));
        fotos_close_fd(fd);
        if (n > 0) {
            buf[n] = 0;
            int p = 0;
            while (p < (int)n) {
                int s = p;
                while (p < (int)n && buf[p] != '\n' && buf[p] != '\r') p++;
                if (p > s) {
                    char line[56];
                    int l = p - s;
                    if (l >= (int)sizeof(line)) l = (int)sizeof(line) - 1;
                    for (int k = 0; k < l; k++) line[k] = buf[s + k];
                    line[l] = 0;
                    fotos_add_skip_rel(line);
                }
                while (p < (int)n && (buf[p] == '\n' || buf[p] == '\r')) p++;
            }
        }
    }
    /* 2. Active un-developed roll frames persisted in /mnt/mmc/M11-ROLL.CFG */
#ifndef HOST_PREVIEW
    int rfd = fotos_open_ro("/mnt/mmc/M11-ROLL.CFG");
    if (rfd >= 0) {
        char rbuf[3400];
        long rn = fotos_read_fd(rfd, rbuf, (uint32_t)(sizeof(rbuf) - 1));
        fotos_close_fd(rfd);
        if (rn > 0) {
            rbuf[rn] = 0;
            int p = 0;
            while (p < (int)rn) {
                int s = p;
                while (p < (int)rn && rbuf[p] != '\n' && rbuf[p] != '\r') p++;
                if (p - s > 2 && rbuf[s] == 'F' && rbuf[s + 1] == '=') {
                    int e = s + 2;
                    while (e < p && rbuf[e] != '|') e++;
                    char fp[72];
                    int fl = e - (s + 2);
                    if (fl > 0) {
                        if (fl >= (int)sizeof(fp)) fl = (int)sizeof(fp) - 1;
                        for (int k = 0; k < fl; k++) fp[k] = rbuf[s + 2 + k];
                        fp[fl] = 0;
                        const char *rel = fp;
                        for (const char *q = fp; *q; q++) {
                            if (q[0]=='/' && q[1]=='D' && q[2]=='C' && q[3]=='I' && q[4]=='M' && q[5]=='/') { rel = q + 6; break; }
                        }
                        fotos_add_skip_rel(rel);
                    }
                }
                while (p < (int)rn && (rbuf[p] == '\n' || rbuf[p] == '\r')) p++;
            }
        }
    }
#endif
}

static int fotos_is_film_skipped(const char *dir, const char *name) {
    if (!g_f_arena || g_f_arena->skip_cnt <= 0) return 0;
    char full[56];
    str_copy(full, dir, sizeof(full));
    str_cat(full, "/", sizeof(full));
    str_cat(full, name, sizeof(full));
    for (int i = 0; i < g_f_arena->skip_cnt; i++) {
        if (str_equal(g_f_arena->skip_ids[i], full)) return 1;
    }
    return 0;
}

static void fotos_hash96_str2(const char *a, const char *b, uint32_t *o1, uint32_t *o2, uint32_t *o3) {
    uint32_t h1 = 2166136261u, h2 = 5381u, h3 = 0x9E3779B9u;
    for (int i = 0; a && a[i]; i++) {
        uint8_t c = (uint8_t)a[i];
        h1 = (h1 ^ c) * 16777619u;
        h2 = ((h2 << 5) + h2) ^ c;
        h3 = (h3 * 131u) + c + 1u;
    }
    h1 = (h1 ^ (uint8_t)'/') * 16777619u;
    h2 = ((h2 << 5) + h2) ^ (uint8_t)'/';
    h3 = (h3 * 131u) + (uint8_t)'/' + 1u;
    for (int i = 0; b && b[i]; i++) {
        uint8_t c = (uint8_t)b[i];
        h1 = (h1 ^ c) * 16777619u;
        h2 = ((h2 << 5) + h2) ^ c;
        h3 = (h3 * 131u) + c + 1u;
    }
    *o1 = h1; *o2 = h2; *o3 = h3;
}

static void fotos_hash96_stem_ci(const char *s, uint32_t *o1, uint32_t *o2, uint32_t *o3) {
    uint32_t h1 = 2166136261u, h2 = 5381u, h3 = 0x9E3779B9u;
    for (int i = 0; s && s[i] && s[i] != '.'; i++) {
        char ch = s[i];
        if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
        uint8_t c = (uint8_t)ch;
        h1 = (h1 ^ c) * 16777619u;
        h2 = ((h2 << 5) + h2) ^ c;
        h3 = (h3 * 131u) + c + 1u;
    }
    *o1 = h1; *o2 = h2; *o3 = h3;
}

/* Lazy cached file size: ONLY queried for the ~240 photos actually serialized on the requested page */
static uint32_t fotos_cached_file_size(const char *dir, const char *name) {
    uint32_t h1, h2, h3;
    fotos_hash96_str2(dir, name, &h1, &h2, &h3);
    uint32_t idx = h1 & FOTOS_SZ_MASK;
    for (int probe = 0; probe < 16; probe++) {
        FotosSizeCache *c = &g_f_szcache[(idx + (uint32_t)probe) & FOTOS_SZ_MASK];
        if (c->size == 0u) {
            char fp[96];
            str_copy(fp, g_fotos_dcim_root, sizeof(fp));
            str_cat(fp, "/", sizeof(fp));
            str_cat(fp, dir, sizeof(fp));
            str_cat(fp, "/", sizeof(fp));
            str_cat(fp, name, sizeof(fp));
            uint32_t sz = 0;
            int fd = fotos_open_ro(fp);
            if (fd >= 0) { sz = fotos_file_size(fd); fotos_close_fd(fd); }
            if (sz > 0u) { c->h1 = h1; c->h2 = h2; c->h3 = h3; c->size = sz; }
            return sz;
        }
        if (c->h1 == h1 && c->h2 == h2 && c->h3 == h3) return c->size;
    }
    char fp[96];
    str_copy(fp, g_fotos_dcim_root, sizeof(fp));
    str_cat(fp, "/", sizeof(fp));
    str_cat(fp, dir, sizeof(fp));
    str_cat(fp, "/", sizeof(fp));
    str_cat(fp, name, sizeof(fp));
    int fd = fotos_open_ro(fp);
    if (fd < 0) return 0;
    uint32_t sz = fotos_file_size(fd);
    fotos_close_fd(fd);
    return sz;
}

/* Fast O(N) cursor JSON append helpers (replaces O(N^2) str_cat in /api/photos) */
static void jb_put(char *buf, int *pos, int cap, const char *s) {
    int p = *pos;
    if (!s) return;
    while (*s && p + 1 < cap) buf[p++] = *s++;
    buf[p] = 0;
    *pos = p;
}

static void jb_put_u32(char *buf, int *pos, int cap, uint32_t v) {
    char nb[16];
    fotos_u32_str(v, nb);
    jb_put(buf, pos, cap, nb);
}

static void jb_put_json_esc(char *buf, int *pos, int cap, const char *s) {
    int p = *pos;
    for (int i = 0; s && s[i] && p + 2 < cap; i++) {
        char c = s[i];
        if (c == '"' || c == '\\') { buf[p++] = '\\'; buf[p++] = c; }
        else if ((uint8_t)c >= 0x20u) buf[p++] = c;
    }
    buf[p] = 0;
    *pos = p;
}

/* Read directory entries (portable across ARMv7 SYS_GETDENTS64 and macOS HOST_PREVIEW) */
typedef void (*fotos_dir_cb)(const char *name, void *ctx);

static void fotos_iter_dir(const char *path, fotos_dir_cb cb, void *ctx) {
#ifdef HOST_PREVIEW
    DIR *d = opendir(path);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        cb(de->d_name, ctx);
    }
    closedir(d);
#else
    long fd = sc3(SYS_OPEN, (long)path, O_RDONLY, 0);
    if (fd < 0) return;
    uint8_t dbuf[4096];
    for (;;) {
        long n = sc3(SYS_GETDENTS64, fd, (long)dbuf, (long)sizeof(dbuf));
        if (n <= 0) break;
        long pos = 0;
        while (pos < n) {
            uint16_t reclen = *(uint16_t *)(dbuf + pos + 16);
            if (reclen == 0) break;
            const char *nm = (const char *)(dbuf + pos + 19);
            if (nm[0] != '.') cb(nm, ctx);
            pos += (long)reclen;
        }
    }
    sc1(SYS_CLOSE, fd);
#endif
}

static void fotos_collect_dirs_cb(const char *nm, void *ctx) {
    (void)ctx;
    if (g_f_dir_cnt >= FOTOS_MAX_DIRS) return;
    if (str_len(nm) >= 19) return;
    str_copy(g_f_dirs[g_f_dir_cnt++], nm, 20);
}

typedef struct {
    uint8_t dir_idx;
    int     cnt;
    int     raw_cnt;
    int     dev_roll;
} FileScanCtx;

static int fotos_parse_roll_num(const char *dir, const char *name) {
    if (!str_equal(dir, "100MFILM")) return 0;
    if ((name[0] == 'R' || name[0] == 'r') &&
        name[1] >= '0' && name[1] <= '9' &&
        name[2] >= '0' && name[2] <= '9' &&
        name[3] >= '0' && name[3] <= '9' && name[4] == '_') {
        return (name[1] - '0') * 100 + (name[2] - '0') * 10 + (name[3] - '0');
    }
    return 0;
}

static int fotos_str_cmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (int)(uint8_t)*a - (int)(uint8_t)*b;
}

static int fotos_entry_newer(const FotosEntry *a, const FotosEntry *b) {
    /* g_f_dirs is sorted descending, so LOWER dir_idx = NEWER folder (e.g. 104PHOTO before 100MFILM) */
    if (a->dir_idx != b->dir_idx) return a->dir_idx < b->dir_idx;
    return fotos_str_cmp(a->name, b->name) > 0;
}

static void fotos_collect_files_cb(const char *nm, void *ctx) {
    FileScanCtx *fs = (FileScanCtx *)ctx;
    if (nm[0] == '.' || str_len(nm) >= 27) return;
    if (fotos_str_ci_ends(nm, ".JPG") || fotos_str_ci_ends(nm, ".JPEG")) {
        if (fs->cnt >= g_f_arena->item_cap && !fotos_grow_items()) return;
        const char *dir = g_f_dirs[fs->dir_idx];
        int rn = fotos_parse_roll_num(dir, nm);
        /* Hide in-progress developing roll until Darkroom DEVELOP finishes */
        if (fs->dev_roll > 0 && rn == fs->dev_roll) return;
        /* Hide raw un-developed camera negatives captured on Film Page */
        if (rn == 0 && fotos_is_film_skipped(dir, nm)) return;
        FotosEntry *e = &g_f_items[fs->cnt++];
        e->dir_idx = fs->dir_idx;
        e->raw_ext = 0;
        e->roll = (uint16_t)rn;
        str_copy(e->name, nm, sizeof(e->name));
    } else if (fotos_str_ci_ends(nm, ".SRW") || fotos_str_ci_ends(nm, ".DNG")) {
        if (fs->raw_cnt * 4 >= g_f_arena->raw_cap * 3) fotos_grow_rawhash();
        int nl = str_len(nm);
        uint8_t ext = 1;
        if (nl >= 4 && (nm[nl - 3] == 'D' || nm[nl - 3] == 'd')) {
            ext = (nm[nl - 3] == 'd') ? 4 : 2;
        } else {
            ext = (nl >= 4 && nm[nl - 3] == 's') ? 3 : 1;
        }
        uint32_t h1, h2, h3;
        fotos_hash96_stem_ci(nm, &h1, &h2, &h3);
        uint32_t rmask = (uint32_t)(g_f_arena->raw_cap - 1);
        uint32_t idx = h1 & rmask;
        for (int probe = 0; probe < 32; probe++) {
            FotosRawSlot *rs = &g_f_rawhash[(idx + (uint32_t)probe) & rmask];
            if (rs->ext == 0) {
                rs->h1 = h1; rs->h2 = h2; rs->h3 = h3; rs->ext = ext;
                fs->raw_cnt++;
                break;
            }
            if (rs->h1 == h1 && rs->h2 == h2 && rs->h3 == h3) break;
        }
    }
}

static void fotos_read_roll_meta(int roll_num, FotosRoll *r) {
    char p[96], r3[4];
    fmt_3digit(roll_num, r3);
    /* Primary sidecar format written by Darkroom: /DCIM/100MFILM/R001.TXT (STOCK=/DATE=/LENS=) */
    str_copy(p, g_fotos_dcim_root, sizeof(p));
    str_cat(p, "/100MFILM/R", sizeof(p));
    str_cat(p, r3, sizeof(p));
    str_cat(p, ".TXT", sizeof(p));
    int fd = fotos_open_ro(p);
    if (fd < 0) {
        /* Fallback sidecar name: /DCIM/100MFILM/ROLL_001.TXT */
        str_copy(p, g_fotos_dcim_root, sizeof(p));
        str_cat(p, "/100MFILM/ROLL_", sizeof(p));
        str_cat(p, r3, sizeof(p));
        str_cat(p, ".TXT", sizeof(p));
        fd = fotos_open_ro(p);
    }
    if (fd < 0) return;
    char buf[384];
    long n = fotos_read_fd(fd, buf, (uint32_t)(sizeof(buf) - 1));
    fotos_close_fd(fd);
    if (n <= 0) return;
    buf[n] = 0;
    for (int i = 0; i < (int)n; i++) {
        if (i == 0 || buf[i - 1] == '\n') {
            int eq = i;
            while (eq < (int)n && buf[eq] != '=' && buf[eq] != '\n') eq++;
            if (eq >= (int)n || buf[eq] != '=') continue;
            int end = eq + 1;
            while (end < (int)n && buf[end] != '\n' && buf[end] != '\r') end++;
            char val[44];
            int vl = end - (eq + 1);
            if (vl >= (int)sizeof(val)) vl = (int)sizeof(val) - 1;
            for (int k = 0; k < vl; k++) val[k] = buf[eq + 1 + k];
            val[vl] = 0;
            int kl = eq - i;
            if ((kl == 5 && buf[i]=='S' && buf[i+1]=='T' && buf[i+2]=='O' && buf[i+3]=='C' && buf[i+4]=='K') ||
                (kl == 4 && buf[i]=='F' && buf[i+1]=='I' && buf[i+2]=='L' && buf[i+3]=='M'))
                str_copy(r->film, val, sizeof(r->film));
            else if (kl == 4 && buf[i]=='D' && buf[i+1]=='A' && buf[i+2]=='T' && buf[i+3]=='E') str_copy(r->date, val, sizeof(r->date));
            else if (kl == 4 && buf[i]=='L' && buf[i+1]=='E' && buf[i+2]=='N' && buf[i+3]=='S') str_copy(r->lens, val, sizeof(r->lens));
        }
    }
}

static int fotos_scan_all(int *out_roll_cnt) {
    if (!fotos_ensure_arena()) {
        if (out_roll_cnt) *out_roll_cnt = 0;
        return 0;
    }
    int hold_inc = 0, dev_roll = 0;
    fotos_read_gate(&hold_inc, &dev_roll);
    (void)hold_inc;
    fotos_load_film_skips();

    g_f_dir_cnt = 0;
    fotos_iter_dir(g_fotos_dcim_root, fotos_collect_dirs_cb, NULL);
    /* Sort DCIM folders descending so highest-numbered folders (e.g. 104PHOTO) come first */
    for (int i = 0; i < g_f_dir_cnt; i++) {
        for (int j = i + 1; j < g_f_dir_cnt; j++) {
            if (fotos_str_cmp(g_f_dirs[j], g_f_dirs[i]) > 0) {
                char tmp[20];
                str_copy(tmp, g_f_dirs[i], sizeof(tmp));
                str_copy(g_f_dirs[i], g_f_dirs[j], sizeof(g_f_dirs[i]));
                str_copy(g_f_dirs[j], tmp, sizeof(g_f_dirs[j]));
            }
        }
    }

    FileScanCtx fs;
    memset(&fs, 0, sizeof(fs));
    fs.dev_roll = dev_roll;
    for (int d = 0; d < g_f_dir_cnt; d++) {
        int start_idx = fs.cnt;
        fs.dir_idx = (uint8_t)d;
        fs.raw_cnt = 0;
        memset(g_f_rawhash, 0, (size_t)((uint32_t)g_f_arena->raw_cap * (uint32_t)sizeof(FotosRawSlot)));
        char dp[96];
        str_copy(dp, g_fotos_dcim_root, sizeof(dp));
        str_cat(dp, "/", sizeof(dp));
        str_cat(dp, g_f_dirs[d], sizeof(dp));
        fotos_iter_dir(dp, fotos_collect_files_cb, &fs);
        /* O(N) 96-bit hash-set pairing of .SRW/.DNG with .JPG inside same folder (up to 25K+ RAWs/folder) */
        if (fs.raw_cnt > 0) {
            uint32_t rmask = (uint32_t)(g_f_arena->raw_cap - 1);
            for (int i = start_idx; i < fs.cnt; i++) {
                uint32_t h1, h2, h3;
                fotos_hash96_stem_ci(g_f_items[i].name, &h1, &h2, &h3);
                uint32_t idx = h1 & rmask;
                for (int probe = 0; probe < 32; probe++) {
                    FotosRawSlot *rs = &g_f_rawhash[(idx + (uint32_t)probe) & rmask];
                    if (rs->ext == 0) break;
                    if (rs->h1 == h1 && rs->h2 == h2 && rs->h3 == h3) {
                        g_f_items[i].raw_ext = rs->ext;
                        break;
                    }
                }
            }
        }
    }

    /* Fast Shell sort: newest first by (dir desc, filename desc) — 20K items in <10ms */
    for (int gap = fs.cnt >> 1; gap > 0; gap >>= 1) {
        for (int i = gap; i < fs.cnt; i++) {
            FotosEntry tmp = g_f_items[i];
            int j = i;
            while (j >= gap && fotos_entry_newer(&tmp, &g_f_items[j - gap])) {
                g_f_items[j] = g_f_items[j - gap];
                j -= gap;
            }
            g_f_items[j] = tmp;
        }
    }

    /* Group film rolls (lazy sidecar read only when emitted) */
    int rcnt = 0;
    for (int i = 0; i < fs.cnt; i++) {
        int rn = (int)g_f_items[i].roll;
        if (rn <= 0) continue;
        int ri = -1;
        for (int k = 0; k < rcnt; k++) if (g_f_rolls[k].roll == rn) { ri = k; break; }
        if (ri < 0) {
            if (rcnt >= g_f_arena->roll_cap && !fotos_grow_rolls()) continue;
            ri = rcnt++;
            memset(&g_f_rolls[ri], 0, sizeof(FotosRoll));
            g_f_rolls[ri].roll = rn;
            str_copy(g_f_rolls[ri].film, "M-Film Roll", sizeof(g_f_rolls[ri].film));
            str_copy(g_f_rolls[ri].cover, g_f_dirs[g_f_items[i].dir_idx], sizeof(g_f_rolls[ri].cover));
            str_cat(g_f_rolls[ri].cover, "/", sizeof(g_f_rolls[ri].cover));
            str_cat(g_f_rolls[ri].cover, g_f_items[i].name, sizeof(g_f_rolls[ri].cover));
        }
        g_f_rolls[ri].count++;
    }
    /* Sort rolls newest roll number first */
    for (int i = 0; i < rcnt; i++) {
        for (int j = i + 1; j < rcnt; j++) {
            if (g_f_rolls[j].roll > g_f_rolls[i].roll) {
                FotosRoll tmp = g_f_rolls[i];
                g_f_rolls[i] = g_f_rolls[j];
                g_f_rolls[j] = tmp;
            }
        }
    }
    g_f_last_total = fs.cnt;
    if (out_roll_cnt) *out_roll_cnt = rcnt;
    return fs.cnt;
}

static void fotos_handle_info(int cfd) {
    char lens[64] = "Uncoded M-Lens";
    char film[40] = "Standard";
    char mode[8] = "P";
    uint32_t bat = 80, free_shots = 711;
    int fd = fotos_open_ro(FOTOS_CAM_PATH);
    if (fd >= 0) {
        char buf[384];
        long n = fotos_read_fd(fd, buf, (uint32_t)(sizeof(buf) - 1));
        fotos_close_fd(fd);
        if (n > 0) {
            buf[n] = 0;
            for (int i = 0; i < (int)n; i++) {
                if (i == 0 || buf[i - 1] == '\n') {
                    int eq = i;
                    while (eq < (int)n && buf[eq] != '=' && buf[eq] != '\n') eq++;
                    if (eq >= (int)n || buf[eq] != '=') continue;
                    int end = eq + 1;
                    while (end < (int)n && buf[end] != '\n' && buf[end] != '\r') end++;
                    char val[64];
                    int vl = end - (eq + 1);
                    if (vl >= (int)sizeof(val)) vl = (int)sizeof(val) - 1;
                    for (int k = 0; k < vl; k++) val[k] = buf[eq + 1 + k];
                    val[vl] = 0;
                    int kl = eq - i;
                    if (kl == 4 && buf[i]=='L' && buf[i+1]=='E') str_copy(lens, val, sizeof(lens));
                    else if (kl == 4 && buf[i]=='F' && buf[i+1]=='I') str_copy(film, val, sizeof(film));
                    else if (kl == 4 && buf[i]=='M' && buf[i+1]=='O') str_copy(mode, val, sizeof(mode));
                    else if (kl == 3 && buf[i]=='B' && buf[i+1]=='A') {
                        uint32_t v = 0; for (int k = 0; val[k]>='0' && val[k]<='9'; k++) v = v*10u + (uint32_t)(val[k]-'0');
                        bat = v;
                    } else if (kl == 4 && buf[i]=='F' && buf[i+1]=='R') {
                        uint32_t v = 0; for (int k = 0; val[k]>='0' && val[k]<='9'; k++) v = v*10u + (uint32_t)(val[k]-'0');
                        free_shots = v;
                    }
                }
            }
        }
    }
    int installed_looks = 0;
    for (int s = 0; s < MFILM_CUSTOM_SLOTS; s++) if (g_custom_look_used[s]) installed_looks++;
    char out[512], nb[16];
    out[0] = 0;
    str_cat(out, "{\"camera\":\"LEICA M11-P\",\"body\":\"NX2000\",\"ssid\":\"NX2000-ESP32\",\"lens\":\"", sizeof(out));
    fotos_json_esc(out, sizeof(out), lens);
    str_cat(out, "\",\"film\":\"", sizeof(out));
    fotos_json_esc(out, sizeof(out), film);
    str_cat(out, "\",\"mode\":\"", sizeof(out));
    fotos_json_esc(out, sizeof(out), mode);
    str_cat(out, "\",\"battery\":", sizeof(out));
    fotos_u32_str(bat, nb); str_cat(out, nb, sizeof(out));
    str_cat(out, ",\"free_shots\":", sizeof(out));
    fotos_u32_str(free_shots, nb); str_cat(out, nb, sizeof(out));
    str_cat(out, ",\"installed_looks\":", sizeof(out));
    fotos_u32_str((uint32_t)installed_looks, nb); str_cat(out, nb, sizeof(out));
    str_cat(out, "}", sizeof(out));
    fotos_send_hdr(cfd, "200 OK", "application/json; charset=utf-8", (uint32_t)str_len(out), "Cache-Control: no-cache");
    fotos_sock_send(cfd, out, (uint32_t)str_len(out));
}

static void fotos_bump_looks_ver(void) {
    static uint32_t s_ver = 1;
    s_ver++;
    char b[16];
    fotos_u32_str(s_ver, b);
    str_cat(b, "\n", sizeof(b));
#ifdef HOST_PREVIEW
    int fd = open(FILM_LOOKS_VER_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) { ssize_t r = write(fd, b, (size_t)str_len(b)); (void)r; close(fd); }
#else
    long fd = sc3(SYS_OPEN, (long)FILM_LOOKS_VER_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) { write_all((int)fd, b, (uint32_t)str_len(b)); sc1(SYS_CLOSE, fd); }
#endif
}

static int fotos_find_qparam(const char *qs, const char *key, char *out, int cap) {
    out[0] = 0;
    if (!qs || !qs[0]) return 0;
    int kl = str_len(key);
    const char *p = qs;
    while (*p) {
        int match = 1;
        for (int i = 0; i < kl; i++) if (p[i] != key[i]) { match = 0; break; }
        if (match && p[kl] == '=') {
            const char *v = p + kl + 1;
            char raw[256];
            int rl = 0;
            while (v[rl] && v[rl] != '&' && rl + 1 < (int)sizeof(raw)) {
                raw[rl] = (v[rl] == '+') ? ' ' : v[rl];
                rl++;
            }
            raw[rl] = 0;
            fotos_url_decode(raw, out, cap);
            return 1;
        }
        while (*p && *p != '&') p++;
        if (*p == '&') p++;
    }
    return 0;
}

static void fotos_handle_looks_get(int cfd) {
    film_custom_looks_load();
    char out[2048], nb[16];
    out[0] = 0;
    str_cat(out, "{\"slots\":[", sizeof(out));
    for (int s = 0; s < MFILM_CUSTOM_SLOTS; s++) {
        if (s > 0) str_cat(out, ",", sizeof(out));
        str_cat(out, "{\"slot\":", sizeof(out));
        fotos_u32_str((uint32_t)s, nb); str_cat(out, nb, sizeof(out));
        str_cat(out, ",\"used\":", sizeof(out));
        str_cat(out, g_custom_look_used[s] ? "true" : "false", sizeof(out));
        str_cat(out, ",\"code\":\"", sizeof(out));
        fotos_json_esc(out, sizeof(out), g_custom_look_used[s] ? g_clook_code[s] : "");
        str_cat(out, "\",\"name\":\"", sizeof(out));
        fotos_json_esc(out, sizeof(out), g_custom_look_used[s] ? g_clook_name[s] : "");
        str_cat(out, "\",\"desc\":\"", sizeof(out));
        fotos_json_esc(out, sizeof(out), g_custom_look_used[s] ? g_clook_desc[s] : "");
        str_cat(out, "\",\"mono\":", sizeof(out));
        str_cat(out, (g_custom_look_used[s] && g_custom_looks[s].is_mono) ? "true" : "false", sizeof(out));
        str_cat(out, "}", sizeof(out));
    }
    str_cat(out, "]}", sizeof(out));
    fotos_send_hdr(cfd, "200 OK", "application/json; charset=utf-8", (uint32_t)str_len(out), "Cache-Control: no-cache");
    fotos_sock_send(cfd, out, (uint32_t)str_len(out));
}

static void fotos_handle_looks_install(int cfd, const char *params) {
    char s_slot[8], code[12], name[32], desc[64], acc[16], pstr[256];
    if (!fotos_find_qparam(params, "slot", s_slot, sizeof(s_slot)) ||
        !fotos_find_qparam(params, "code", code, sizeof(code)) ||
        !fotos_find_qparam(params, "name", name, sizeof(name)) ||
        !fotos_find_qparam(params, "p", pstr, sizeof(pstr))) {
        const char *err = "{\"ok\":false,\"error\":\"missing params\"}";
        fotos_send_hdr(cfd, "400 Bad Request", "application/json", (uint32_t)str_len(err), NULL);
        fotos_sock_send(cfd, err, (uint32_t)str_len(err));
        return;
    }
    fotos_find_qparam(params, "desc", desc, sizeof(desc));
    fotos_find_qparam(params, "accent", acc, sizeof(acc));
    int slot = s_slot[0] - '0';
    if (slot < 0 || slot >= MFILM_CUSTOM_SLOTS) {
        const char *err = "{\"ok\":false,\"error\":\"bad slot\"}";
        fotos_send_hdr(cfd, "400 Bad Request", "application/json", (uint32_t)str_len(err), NULL);
        fotos_sock_send(cfd, err, (uint32_t)str_len(err));
        return;
    }
    film_custom_looks_load();
    str_copy(g_clook_code[slot], code, sizeof(g_clook_code[slot]));
    str_copy(g_clook_name[slot], name, sizeof(g_clook_name[slot]));
    str_copy(g_clook_desc[slot], desc[0] ? desc : "Installed from Leica FOTOS", sizeof(g_clook_desc[slot]));
    g_clook_accent[slot] = acc[0] ? film_parse_hex32(acc) : 0xFFE2001Au;
    const char *q = pstr;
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
    film_custom_looks_sync_stock(slot);
    film_custom_looks_save();
    fotos_bump_looks_ver();

    char resp[128], nb[8];
    resp[0] = 0;
    str_cat(resp, "{\"ok\":true,\"slot\":", sizeof(resp));
    fotos_u32_str((uint32_t)slot, nb); str_cat(resp, nb, sizeof(resp));
    str_cat(resp, ",\"code\":\"", sizeof(resp));
    fotos_json_esc(resp, sizeof(resp), g_clook_code[slot]);
    str_cat(resp, "\"}", sizeof(resp));
    fotos_send_hdr(cfd, "200 OK", "application/json", (uint32_t)str_len(resp), "Cache-Control: no-cache");
    fotos_sock_send(cfd, resp, (uint32_t)str_len(resp));
}

static void fotos_handle_looks_delete(int cfd, const char *params) {
    char s_slot[8];
    if (!fotos_find_qparam(params, "slot", s_slot, sizeof(s_slot))) {
        const char *err = "{\"ok\":false}";
        fotos_send_hdr(cfd, "400 Bad Request", "application/json", (uint32_t)str_len(err), NULL);
        fotos_sock_send(cfd, err, (uint32_t)str_len(err));
        return;
    }
    int slot = s_slot[0] - '0';
    if (slot >= 0 && slot < MFILM_CUSTOM_SLOTS) {
        film_custom_looks_load();
        g_custom_look_used[slot] = 0;
        g_clook_code[slot][0] = 0;
        g_clook_name[slot][0] = 0;
        film_custom_looks_save();
        fotos_bump_looks_ver();
    }
    const char *ok = "{\"ok\":true}";
    fotos_send_hdr(cfd, "200 OK", "application/json", (uint32_t)str_len(ok), "Cache-Control: no-cache");
    fotos_sock_send(cfd, ok, (uint32_t)str_len(ok));
}

static int fotos_parse_uint(const char *s) {
    if (!s || !s[0]) return 0;
    int v = 0;
    for (int i = 0; s[i] >= '0' && s[i] <= '9' && i < 8; i++) v = v * 10 + (s[i] - '0');
    return v;
}

static void fotos_build_raw_path(const char *dir, const char *jpg_name, uint8_t raw_ext, char *out, int cap) {
    out[0] = 0;
    if (raw_ext == 0) return;
    str_copy(out, dir, cap);
    str_cat(out, "/", cap);
    int o = str_len(out);
    for (int i = 0; jpg_name[i] && jpg_name[i] != '.' && o + 6 < cap; i++) out[o++] = jpg_name[i];
    out[o] = 0;
    const char *suf = (raw_ext == 2) ? ".DNG" : (raw_ext == 3) ? ".srw" : (raw_ext == 4) ? ".dng" : ".SRW";
    str_cat(out, suf, cap);
}

static uint32_t fotos_parse_u32(const char *s) {
    if (!s || !s[0]) return 0u;
    uint32_t v = 0u;
    for (int i = 0; s[i] >= '0' && s[i] <= '9' && i < 10; i++) v = v * 10u + (uint32_t)(s[i] - '0');
    return v;
}

static void fotos_handle_sync_geo(int cfd, const char *params) {
    char s_ts[20], s_tz[12], s_lat[24], s_lon[24], s_alt[16], s_acc[16];
    s_ts[0] = s_tz[0] = s_lat[0] = s_lon[0] = s_alt[0] = s_acc[0] = 0;
    fotos_find_qparam(params, "ts", s_ts, sizeof(s_ts));
    fotos_find_qparam(params, "tz", s_tz, sizeof(s_tz));
    fotos_find_qparam(params, "lat", s_lat, sizeof(s_lat));
    fotos_find_qparam(params, "lon", s_lon, sizeof(s_lon));
    fotos_find_qparam(params, "alt", s_alt, sizeof(s_alt));
    fotos_find_qparam(params, "acc", s_acc, sizeof(s_acc));

    uint32_t ep = fotos_parse_u32(s_ts);
    int time_ok = 0;
    int gps_ok = (s_lat[0] != 0 && s_lon[0] != 0);

#ifndef HOST_PREVIEW
    /* NEVER call SYS_SETTIMEOFDAY on NX2000 (jumping live Tizen CLOCK_REALTIME breaks power-off/reboot!).
     * Instead store phone epoch/tz/GPS strictly in RAM (/tmp/m11_phone_geo.txt) for monotonic EXIF stamping! */
    char out[256];
    out[0] = 0;
    if (ep >= 1704067200u) {
        str_cat(out, "EPOCH=", sizeof(out));
        str_cat(out, s_ts, sizeof(out));
        str_cat(out, "\n", sizeof(out));
        time_ok = 1;
    }
    if (s_tz[0]) {
        str_cat(out, "TZ_MIN=", sizeof(out));
        str_cat(out, s_tz, sizeof(out));
        str_cat(out, "\n", sizeof(out));
    }
    if (gps_ok) {
        str_cat(out, "LAT=", sizeof(out)); str_cat(out, s_lat, sizeof(out)); str_cat(out, "\n", sizeof(out));
        str_cat(out, "LON=", sizeof(out)); str_cat(out, s_lon, sizeof(out)); str_cat(out, "\n", sizeof(out));
        if (s_alt[0]) { str_cat(out, "ALT=", sizeof(out)); str_cat(out, s_alt, sizeof(out)); str_cat(out, "\n", sizeof(out)); }
        if (s_acc[0]) { str_cat(out, "ACC=", sizeof(out)); str_cat(out, s_acc, sizeof(out)); str_cat(out, "\n", sizeof(out)); }
    }
    if (out[0]) {
        long fd = sc3(SYS_OPEN, (long)"/tmp/m11_phone_geo.txt.tmp", O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd >= 0) {
            write_all((int)fd, out, (uint32_t)str_len(out));
            sc1(SYS_CLOSE, fd);
            sc2(SYS_RENAME, (long)"/tmp/m11_phone_geo.txt.tmp", (long)"/tmp/m11_phone_geo.txt");
        }
    }
#else
    if (ep >= 1704067200u) time_ok = 1;
#endif

    char resp[128];
    resp[0] = 0;
    str_cat(resp, "{\"ok\":true,\"time_synced\":", sizeof(resp));
    str_cat(resp, time_ok ? "true" : "false", sizeof(resp));
    str_cat(resp, ",\"gps_synced\":", sizeof(resp));
    str_cat(resp, gps_ok ? "true" : "false", sizeof(resp));
    str_cat(resp, "}", sizeof(resp));
    fotos_send_hdr(cfd, "200 OK", "application/json; charset=utf-8", (uint32_t)str_len(resp), "Cache-Control: no-cache");
    fotos_sock_send(cfd, resp, (uint32_t)str_len(resp));
}

static void fotos_handle_photos(int cfd, const char *qmark) {
    char since_id[64], since_film[64], s_off[16], s_lim[16], s_roll[16];
    since_id[0] = since_film[0] = s_off[0] = s_lim[0] = s_roll[0] = 0;
    fotos_find_qparam(qmark, "since", since_id, sizeof(since_id));
    fotos_find_qparam(qmark, "since_film", since_film, sizeof(since_film));
    int has_off = fotos_find_qparam(qmark, "offset", s_off, sizeof(s_off));
    int has_lim = fotos_find_qparam(qmark, "limit", s_lim, sizeof(s_lim));
    int has_roll = fotos_find_qparam(qmark, "roll", s_roll, sizeof(s_roll));
    int offset = has_off ? fotos_parse_uint(s_off) : 0;
    int req_limit = has_lim ? fotos_parse_uint(s_lim) : 0;
    int filter_roll = has_roll ? fotos_parse_uint(s_roll) : 0;
    int is_inc = (since_id[0] != 0 || since_film[0] != 0);

    int hold_inc = 0, dev_roll = 0;
    fotos_read_gate(&hold_inc, &dev_roll);
    (void)dev_roll;
    /* Hold incremental auto-sync while shooting on Film Page or running Darkroom DEVELOP;
     * zero RAM allocated while held; releases immediately the moment DEVELOP finishes (DR_DONE)! */
    if (is_inc && hold_inc) {
        char hold_resp[128], nb[16];
        hold_resp[0] = 0;
        str_cat(hold_resp, "{\"total\":", sizeof(hold_resp));
        fotos_u32_str((uint32_t)g_f_last_total, nb);
        str_cat(hold_resp, nb, sizeof(hold_resp));
        str_cat(hold_resp, ",\"offset\":0,\"limit\":500,\"has_more\":false,\"next_offset\":0,\"photos\":[],\"rolls\":[]}", sizeof(hold_resp));
        fotos_send_hdr(cfd, "200 OK", "application/json; charset=utf-8", (uint32_t)str_len(hold_resp), "Cache-Control: no-cache");
        fotos_sock_send(cfd, hold_resp, (uint32_t)str_len(hold_resp));
        return;
    }

    if (!fotos_ensure_arena()) {
        const char *e500 = "{\"total\":0,\"photos\":[],\"rolls\":[]}";
        fotos_send_hdr(cfd, "200 OK", "application/json; charset=utf-8", (uint32_t)str_len(e500), "Cache-Control: no-cache");
        fotos_sock_send(cfd, e500, (uint32_t)str_len(e500));
        return;
    }

    int rcnt = 0;
    int cnt = fotos_scan_all(&rcnt);
    if (offset < 0) offset = 0;
    if (offset > cnt) offset = cnt;

    int eff_limit;
    if (is_inc) {
        eff_limit = (req_limit > 0 && req_limit <= 1000) ? req_limit : 500;
        offset = 0;
    } else if (req_limit > 0) {
        eff_limit = (req_limit > 1000) ? 1000 : req_limit;
    } else if (has_off) {
        eff_limit = 240;
    } else {
        /* Legacy non-paginated caller: emit up to 1500 items within 256KB buffer */
        eff_limit = 1500;
    }

    char *jb = g_f_jsonbuf;
    const int cap = FOTOS_JSONBUF_SZ;

    /* First serialize photos array into g_f_jsonbuf + 160 so we can write exact next_offset/has_more in header */
    const int body_off = 160;
    char *pb = jb + body_off;
    const int pcap = cap - body_off;
    int ppos = 0;
    pb[0] = 0;
    jb_put(pb, &ppos, pcap, ",\"photos\":[");
    int emitted = 0;
    int cam_done = (is_inc && !since_id[0]) ? 1 : 0;
    int film_done = (is_inc && !since_film[0]) ? 1 : 0;
    int scanned_to = offset;
    for (int i = (filter_roll > 0 ? 0 : offset); i < cnt && emitted < eff_limit && ppos < pcap - 1024; i++) {
        scanned_to = i + 1;
        FotosEntry *e = &g_f_items[i];
        if (filter_roll > 0 && (int)e->roll != filter_roll) continue;
        const char *dir = g_f_dirs[e->dir_idx];
        char full_id[56];
        str_copy(full_id, dir, sizeof(full_id));
        str_cat(full_id, "/", sizeof(full_id));
        str_cat(full_id, e->name, sizeof(full_id));
        if (is_inc) {
            int is_film = (e->roll > 0);
            if (!is_film) {
                if (cam_done) continue;
                if (str_equal(full_id, since_id)) { cam_done = 1; continue; }
            } else {
                if (film_done) continue;
                if (str_equal(full_id, since_film)) { film_done = 1; continue; }
            }
            if (cam_done && film_done) break;
        }

        uint32_t fsz = fotos_cached_file_size(dir, e->name);
        const char *rfilm = "", *rdate = "", *rlens = "";
        if (e->roll > 0) {
            for (int k = 0; k < rcnt; k++) {
                if (g_f_rolls[k].roll == (int)e->roll) {
                    if (!g_f_rolls[k].meta_loaded) {
                        fotos_read_roll_meta(g_f_rolls[k].roll, &g_f_rolls[k]);
                        g_f_rolls[k].meta_loaded = 1;
                    }
                    rfilm = g_f_rolls[k].film;
                    rdate = g_f_rolls[k].date;
                    rlens = g_f_rolls[k].lens;
                    break;
                }
            }
        }
        char raw_path[56];
        fotos_build_raw_path(dir, e->name, e->raw_ext, raw_path, sizeof(raw_path));

        if (emitted > 0) jb_put(pb, &ppos, pcap, ",");
        emitted++;
        jb_put(pb, &ppos, pcap, "{\"id\":\"");
        jb_put_json_esc(pb, &ppos, pcap, full_id);
        jb_put(pb, &ppos, pcap, "\",\"name\":\""); jb_put_json_esc(pb, &ppos, pcap, e->name);
        jb_put(pb, &ppos, pcap, "\",\"size\":"); jb_put_u32(pb, &ppos, pcap, fsz);
        jb_put(pb, &ppos, pcap, ",\"roll\":"); jb_put_u32(pb, &ppos, pcap, (uint32_t)e->roll);
        if (rfilm[0]) { jb_put(pb, &ppos, pcap, ",\"film\":\""); jb_put_json_esc(pb, &ppos, pcap, rfilm); jb_put(pb, &ppos, pcap, "\""); }
        if (rdate[0]) { jb_put(pb, &ppos, pcap, ",\"date\":\""); jb_put_json_esc(pb, &ppos, pcap, rdate); jb_put(pb, &ppos, pcap, "\""); }
        if (rlens[0]) { jb_put(pb, &ppos, pcap, ",\"lens\":\""); jb_put_json_esc(pb, &ppos, pcap, rlens); jb_put(pb, &ppos, pcap, "\""); }
        if (raw_path[0]) { jb_put(pb, &ppos, pcap, ",\"raw\":\""); jb_put_json_esc(pb, &ppos, pcap, raw_path); jb_put(pb, &ppos, pcap, "\""); }
        jb_put(pb, &ppos, pcap, "}");
    }
    jb_put(pb, &ppos, pcap, "],\"rolls\":[");
    if (offset == 0 && filter_roll == 0) {
        for (int k = 0; k < rcnt && ppos < pcap - 256; k++) {
            FotosRoll *r = &g_f_rolls[k];
            if (!r->meta_loaded) {
                fotos_read_roll_meta(r->roll, r);
                r->meta_loaded = 1;
            }
            if (k > 0) jb_put(pb, &ppos, pcap, ",");
            jb_put(pb, &ppos, pcap, "{\"roll\":"); jb_put_u32(pb, &ppos, pcap, (uint32_t)r->roll);
            jb_put(pb, &ppos, pcap, ",\"count\":"); jb_put_u32(pb, &ppos, pcap, (uint32_t)r->count);
            jb_put(pb, &ppos, pcap, ",\"film\":\""); jb_put_json_esc(pb, &ppos, pcap, r->film);
            jb_put(pb, &ppos, pcap, "\",\"date\":\""); jb_put_json_esc(pb, &ppos, pcap, r->date);
            jb_put(pb, &ppos, pcap, "\",\"lens\":\""); jb_put_json_esc(pb, &ppos, pcap, r->lens);
            jb_put(pb, &ppos, pcap, "\",\"cover\":\""); jb_put_json_esc(pb, &ppos, pcap, r->cover);
            jb_put(pb, &ppos, pcap, "\"}");
        }
    }
    jb_put(pb, &ppos, pcap, "]}");

    int next_off = (filter_roll > 0) ? emitted : scanned_to;
    int has_more = (!is_inc && filter_roll == 0 && next_off < cnt) ? 1 : 0;

    char head[160];
    int hpos = 0;
    head[0] = 0;
    jb_put(head, &hpos, (int)sizeof(head), "{\"total\":");
    jb_put_u32(head, &hpos, (int)sizeof(head), (uint32_t)cnt);
    jb_put(head, &hpos, (int)sizeof(head), ",\"offset\":");
    jb_put_u32(head, &hpos, (int)sizeof(head), (uint32_t)offset);
    jb_put(head, &hpos, (int)sizeof(head), ",\"limit\":");
    jb_put_u32(head, &hpos, (int)sizeof(head), (uint32_t)eff_limit);
    jb_put(head, &hpos, (int)sizeof(head), ",\"has_more\":");
    jb_put(head, &hpos, (int)sizeof(head), has_more ? "true" : "false");
    jb_put(head, &hpos, (int)sizeof(head), ",\"next_offset\":");
    jb_put_u32(head, &hpos, (int)sizeof(head), (uint32_t)next_off);

    uint32_t total_bytes = (uint32_t)(hpos + ppos);
    fotos_send_hdr(cfd, "200 OK", "application/json; charset=utf-8", total_bytes, "Cache-Control: no-cache");
    fotos_sock_send(cfd, head, (uint32_t)hpos);
    fotos_sock_send(cfd, pb, (uint32_t)ppos);
    /* Immediately return ALL scan/JSON pages to Linux so leica_fotosd ALWAYS stays ~310KB idle! */
    fotos_release_arena();
}

static int fotos_is_paused(void) {
#ifdef HOST_PREVIEW
    return 0;
#else
    long fd = sc3(SYS_OPEN, (long)FOTOS_PAUSE_PATH, O_RDONLY, 0);
    if (fd < 0) return 0;
    char buf[24];
    long n = sc3(SYS_READ, fd, (long)buf, (long)(sizeof(buf) - 1));
    sc1(SYS_CLOSE, fd);
    if (n <= 0) return 0;
    buf[n] = 0;
    uint32_t until = 0u;
    for (int i = 0; buf[i] >= '0' && buf[i] <= '9' && i < 10; i++) until = until * 10u + (uint32_t)(buf[i] - '0');
    struct { uint32_t sec, nsec; } ts = {0, 0};
    sc2(SYS_CLOCK_GETTIME, 1, (long)&ts); /* CLOCK_MONOTONIC */
    if (until > ts.sec && (until - ts.sec) <= 30u) return 1;
    sc1(SYS_UNLINK, (long)FOTOS_PAUSE_PATH);
    return 0;
#endif
}

/* Stream full file (with optional download Content-Disposition) */
static void fotos_handle_file(int cfd, const char *rel, int as_dl, int track_stat) {
    if (!fotos_safe_rel(rel)) {
        fotos_send_hdr(cfd, "400 Bad Request", "text/plain", 11, NULL);
        fotos_sock_send(cfd, "Bad path\r\n ", 11);
        return;
    }
    char fp[128];
    fotos_build_fullpath(rel, fp, sizeof(fp));
    int fd = fotos_open_ro(fp);
    if (fd < 0) {
        fotos_send_hdr(cfd, "404 Not Found", "text/plain", 9, NULL);
        fotos_sock_send(cfd, "Not Found", 9);
        return;
    }
    uint32_t fsz = fotos_file_size(fd);
    const char *ctype = (fotos_str_ci_ends(rel, ".JPG") || fotos_str_ci_ends(rel, ".JPEG"))
                        ? "image/jpeg" : "application/octet-stream";
    const char *bn = rel;
    for (int i = 0; rel[i]; i++) if (rel[i] == '/') bn = rel + i + 1;

    char extra[160];
    extra[0] = 0;
    if (as_dl) {
        str_cat(extra, "Content-Disposition: attachment; filename=\"", sizeof(extra));
        str_cat(extra, bn, sizeof(extra));
        str_cat(extra, "\"", sizeof(extra));
    } else {
        str_cat(extra, "Cache-Control: public, max-age=3600", sizeof(extra));
    }
    fotos_send_hdr(cfd, "200 OK", ctype, fsz, extra);
    uint32_t sent = 0;
    while (sent < fsz) {
        if (fotos_is_paused()) break;
        long n = fotos_read_fd(fd, g_f_iobuf, 32768u);
        if (n <= 0) break;
        if (fotos_sock_send(cfd, g_f_iobuf, (uint32_t)n) < 0) break;
        sent += (uint32_t)n;
    }
    fotos_close_fd(fd);
    if (track_stat && sent == fsz && fsz > 0u) {
        g_srv_tx_cnt++;
        str_copy(g_srv_last_file, bn, sizeof(g_srv_last_file));
        fotos_save_stat_file();
    }
}

/* Ultra-fast APP1 EXIF embedded JPEG thumbnail extractor (~8KB vs 6MB original!) */
static void fotos_handle_thumb(int cfd, const char *rel) {
    if (!fotos_safe_rel(rel)) {
        fotos_send_hdr(cfd, "400 Bad Request", "text/plain", 8, NULL);
        fotos_sock_send(cfd, "Bad path", 8);
        return;
    }
    char fp[128];
    fotos_build_fullpath(rel, fp, sizeof(fp));
    int fd = fotos_open_ro(fp);
    if (fd < 0) {
        fotos_send_hdr(cfd, "404 Not Found", "text/plain", 9, NULL);
        fotos_sock_send(cfd, "Not Found", 9);
        return;
    }
    long n = fotos_read_fd(fd, g_f_iobuf, sizeof(g_f_iobuf));
    if (n > 256 && g_f_iobuf[0] == 0xFFu && g_f_iobuf[1] == 0xD8u) {
        /* Locate APP1 (FF E1) segment bounds */
        int pos = 2;
        while (pos + 4 < n && g_f_iobuf[pos] == 0xFFu) {
            uint8_t mk = g_f_iobuf[pos + 1];
            if (mk == 0xDAu || mk == 0xD9u) break; /* SOS or EOI */
            int seglen = ((int)g_f_iobuf[pos + 2] << 8) | (int)g_f_iobuf[pos + 3];
            if (seglen < 2) break;
            if (mk == 0xE1u && pos + 10 < n &&
                g_f_iobuf[pos + 4] == 'E' && g_f_iobuf[pos + 5] == 'x' &&
                g_f_iobuf[pos + 6] == 'i' && g_f_iobuf[pos + 7] == 'f') {
                int seg_end = pos + 2 + seglen;
                if (seg_end > n) seg_end = (int)n;
                /* Search for embedded thumbnail SOI (FF D8 FF) inside APP1 */
                int soi = -1;
                for (int k = pos + 16; k + 3 < seg_end; k++) {
                    if (g_f_iobuf[k] == 0xFFu && g_f_iobuf[k + 1] == 0xD8u && g_f_iobuf[k + 2] == 0xFFu) {
                        soi = k;
                        break;
                    }
                }
                if (soi > 0) {
                    int eoi = -1;
                    for (int k = seg_end - 2; k > soi + 128; k--) {
                        if (g_f_iobuf[k] == 0xFFu && g_f_iobuf[k + 1] == 0xD9u) {
                            eoi = k + 2;
                            break;
                        }
                    }
                    if (eoi > soi + 256) {
                        fotos_close_fd(fd);
                        uint32_t tlen = (uint32_t)(eoi - soi);
                        fotos_send_hdr(cfd, "200 OK", "image/jpeg", tlen, "Cache-Control: public, max-age=86400");
                        fotos_sock_send(cfd, g_f_iobuf + soi, tlen);
                        return;
                    }
                }
                break;
            }
            pos += 2 + seglen;
        }
    }
    /* Ephemeral on-the-fly ~342x228 (~7KB) thumbnail for JPEGs lacking APP1 EXIF thumb (e.g. 100MFILM prints).
     * Leaves ZERO files in /tmp RAM tmpfs — phone caches via Cache-Control: max-age=86400! */
    fotos_close_fd(fd);
#ifndef HOST_PREVIEW
    {
        int sfd = fotos_open_ro(fp);
        if (sfd >= 0) {
            uint32_t fsz = fotos_file_size(sfd);
            uint32_t csz = 0;
            if (fsz > 512u && fsz <= 12u * 1024u * 1024u) {
                uint32_t j_sz = (fsz + 4095u) & ~4095u;
                uint32_t rgb_cap = (fsz <= 4u * 1024u * 1024u) ? (1536u * 1024u) : (4u * 1024u * 1024u);
                long j_addr = sc6(SYS_MMAP2, 0, (long)j_sz, 3, 0x22, -1, 0);
                long rgb_addr = sc6(SYS_MMAP2, 0, (long)rgb_cap, 3, 0x22, -1, 0);
                if ((unsigned long)j_addr < (unsigned long)-4095L &&
                    (unsigned long)rgb_addr < (unsigned long)-4095L) {
                    uint8_t *jbuf = (uint8_t *)j_addr;
                    uint8_t *rgb = (uint8_t *)rgb_addr;
                    if (read_all(sfd, jbuf, fsz) == 0) {
                        int dw = 0, dh = 0;
                        if (!fotos_is_paused() && jdec_decode_quarter(jbuf, fsz, rgb, (int)rgb_cap, &dw, &dh) == 0 && dw > 0 && dh > 0) {
                            while (dw > 420 && dh > 280) mfilm_downscale_half_rgb(rgb, &dw, &dh);
                            if (!fotos_is_paused() && jenc_write_rgb_jpeg(FOTOS_THMB_TMP_PATH, rgb, dw, dh, 78) == 0) {
                                int tfd = fotos_open_ro(FOTOS_THMB_TMP_PATH);
                                if (tfd >= 0) {
                                    uint32_t tsz = fotos_file_size(tfd);
                                    if (tsz > 256u && tsz <= sizeof(g_f_iobuf) &&
                                        fotos_read_fd(tfd, g_f_iobuf, tsz) == (long)tsz) {
                                        csz = tsz;
                                    }
                                    fotos_close_fd(tfd);
                                }
                                sc1(SYS_UNLINK, (long)FOTOS_THMB_TMP_PATH);
                            }
                        }
                    }
                }
                if ((unsigned long)j_addr < (unsigned long)-4095L) sc2(SYS_MUNMAP, j_addr, (long)j_sz);
                if ((unsigned long)rgb_addr < (unsigned long)-4095L) sc2(SYS_MUNMAP, rgb_addr, (long)rgb_cap);
            }
            fotos_close_fd(sfd);
            if (csz > 256u) {
                fotos_send_hdr(cfd, "200 OK", "image/jpeg", csz, "Cache-Control: public, max-age=86400");
                fotos_sock_send(cfd, g_f_iobuf, csz);
                return;
            }
        }
    }
#endif
    /* Final fallback: stream full JPEG */
    fotos_handle_file(cfd, rel, 0, 0);
}

/* Pure-C EXIF parser for Lightbox metadata drawer (zero FPU, reads <= 64KB) */
static uint16_t fx_r16(const uint8_t *p, int le) {
    return le ? (uint16_t)(p[0] | ((uint16_t)p[1] << 8)) : (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}
static uint32_t fx_r32(const uint8_t *p, int le) {
    return le ? ((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24))
              : (((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3]);
}
static void fx_copy_ascii(const uint8_t *tiff, int tlen, uint32_t cnt, uint32_t off, const uint8_t *inline_p, char *dst, int cap) {
    const uint8_t *src = (cnt <= 4u) ? inline_p : ((off < (uint32_t)tlen) ? (tiff + off) : NULL);
    if (!src) return;
    uint32_t mx = (cnt <= 4u) ? cnt : ((off + cnt <= (uint32_t)tlen) ? cnt : ((uint32_t)tlen - off));
    int o = 0;
    for (uint32_t i = 0; i < mx && o + 1 < cap && src[i] != 0; i++) {
        if (src[i] >= 0x20u && src[i] < 0x7Fu) dst[o++] = (char)src[i];
    }
    while (o > 0 && dst[o - 1] == ' ') o--;
    dst[o] = 0;
}

static void fotos_handle_exif(int cfd, const char *rel) {
    char shutter[24] = "", aperture[24] = "", iso[16] = "", focal[20] = "";
    char lens[64] = "", date[32] = "", gps[48] = "";
    if (fotos_safe_rel(rel)) {
        char fp[128];
        fotos_build_fullpath(rel, fp, sizeof(fp));
        int fd = fotos_open_ro(fp);
        if (fd >= 0) {
            long n = fotos_read_fd(fd, g_f_iobuf, sizeof(g_f_iobuf));
            fotos_close_fd(fd);
            int pos = 2;
            while (pos + 12 < n && g_f_iobuf[pos] == 0xFFu) {
                uint8_t mk = g_f_iobuf[pos + 1];
                if (mk == 0xDAu || mk == 0xD9u) break;
                int seglen = ((int)g_f_iobuf[pos + 2] << 8) | (int)g_f_iobuf[pos + 3];
                if (seglen < 2) break;
                if (mk == 0xE1u && g_f_iobuf[pos + 4] == 'E' && g_f_iobuf[pos + 5] == 'x' &&
                    g_f_iobuf[pos + 6] == 'i' && g_f_iobuf[pos + 7] == 'f') {
                    const uint8_t *tiff = g_f_iobuf + pos + 10;
                    int tlen = (pos + 2 + seglen < n ? (pos + 2 + seglen) : (int)n) - (pos + 10);
                    if (tlen > 16) {
                        int le = (tiff[0] == 'I' && tiff[1] == 'I');
                        uint32_t ifd0 = fx_r32(tiff + 4, le);
                        uint32_t exif_off = 0, gps_off = 0;
                        if (ifd0 + 2u < (uint32_t)tlen) {
                            uint16_t ne = fx_r16(tiff + ifd0, le);
                            for (uint16_t i = 0; i < ne; i++) {
                                uint32_t eo = ifd0 + 2u + (uint32_t)i * 12u;
                                if (eo + 12u > (uint32_t)tlen) break;
                                uint16_t tag = fx_r16(tiff + eo, le);
                                uint32_t cnt = fx_r32(tiff + eo + 4u, le);
                                uint32_t val = fx_r32(tiff + eo + 8u, le);
                                if (tag == 0x8769u) exif_off = val;
                                else if (tag == 0x8825u) gps_off = val;
                                else if (tag == 0x0132u && !date[0]) fx_copy_ascii(tiff, tlen, cnt, val, tiff + eo + 8u, date, sizeof(date));
                            }
                        }
                        if (exif_off > 0u && exif_off + 2u < (uint32_t)tlen) {
                            uint16_t ne = fx_r16(tiff + exif_off, le);
                            for (uint16_t i = 0; i < ne; i++) {
                                uint32_t eo = exif_off + 2u + (uint32_t)i * 12u;
                                if (eo + 12u > (uint32_t)tlen) break;
                                uint16_t tag = fx_r16(tiff + eo, le);
                                uint32_t cnt = fx_r32(tiff + eo + 4u, le);
                                uint32_t val = fx_r32(tiff + eo + 8u, le);
                                if (tag == 0x9003u) fx_copy_ascii(tiff, tlen, cnt, val, tiff + eo + 8u, date, sizeof(date));
                                else if (tag == 0xA434u) fx_copy_ascii(tiff, tlen, cnt, val, tiff + eo + 8u, lens, sizeof(lens));
                                else if (tag == 0x8827u) {
                                    uint16_t iv = fx_r16(tiff + eo + 8u, le);
                                    if (iv > 0u) fotos_u32_str(iv, iso);
                                } else if (tag == 0x829Au && val + 8u <= (uint32_t)tlen) {
                                    uint32_t num = fx_r32(tiff + val, le), den = fx_r32(tiff + val + 4u, le);
                                    if (num > 0u && den > 0u) {
                                        char nb[16];
                                        if (num < den) {
                                            uint32_t inv = udiv32(den + (num >> 1), num, NULL);
                                            str_copy(shutter, "1/", sizeof(shutter));
                                            fotos_u32_str(inv, nb); str_cat(shutter, nb, sizeof(shutter));
                                            str_cat(shutter, "s", sizeof(shutter));
                                        } else {
                                            uint32_t rem = 0, w = udiv32(num, den, &rem);
                                            fotos_u32_str(w, shutter);
                                            if (rem > 0u) {
                                                uint32_t d1 = udiv32(rem * 10u, den, NULL);
                                                if (d1 > 0u) { str_cat(shutter, ".", sizeof(shutter)); fotos_u32_str(d1, nb); str_cat(shutter, nb, sizeof(shutter)); }
                                            }
                                            str_cat(shutter, "s", sizeof(shutter));
                                        }
                                    }
                                } else if (tag == 0x829Du && val + 8u <= (uint32_t)tlen) {
                                    uint32_t num = fx_r32(tiff + val, le), den = fx_r32(tiff + val + 4u, le);
                                    if (num > 0u && den > 0u) {
                                        uint32_t f10 = udiv32(num * 10u + (den >> 1), den, NULL);
                                        uint32_t rem = 0, w = udiv32(f10, 10u, &rem);
                                        char nb[16];
                                        str_copy(aperture, "f/", sizeof(aperture));
                                        fotos_u32_str(w, nb); str_cat(aperture, nb, sizeof(aperture));
                                        if (rem > 0u) { str_cat(aperture, ".", sizeof(aperture)); fotos_u32_str(rem, nb); str_cat(aperture, nb, sizeof(aperture)); }
                                    }
                                } else if (tag == 0x920Au && val + 8u <= (uint32_t)tlen) {
                                    uint32_t num = fx_r32(tiff + val, le), den = fx_r32(tiff + val + 4u, le);
                                    if (num > 0u && den > 0u) {
                                        uint32_t mm = udiv32(num + (den >> 1), den, NULL);
                                        fotos_u32_str(mm, focal);
                                        str_cat(focal, "mm", sizeof(focal));
                                    }
                                }
                            }
                        }
                        if (gps_off > 0u && gps_off + 2u < (uint32_t)tlen) {
                            char lref = 'N', rref = 'E';
                            uint32_t lat_off = 0, lon_off = 0;
                            uint16_t ne = fx_r16(tiff + gps_off, le);
                            for (uint16_t i = 0; i < ne; i++) {
                                uint32_t eo = gps_off + 2u + (uint32_t)i * 12u;
                                if (eo + 12u > (uint32_t)tlen) break;
                                uint16_t tag = fx_r16(tiff + eo, le);
                                uint32_t val = fx_r32(tiff + eo + 8u, le);
                                if (tag == 1u) lref = (char)tiff[eo + 8u];
                                else if (tag == 2u) lat_off = val;
                                else if (tag == 3u) rref = (char)tiff[eo + 8u];
                                else if (tag == 4u) lon_off = val;
                            }
                            if (lat_off > 0u && lon_off > 0u && lat_off + 24u <= (uint32_t)tlen && lon_off + 24u <= (uint32_t)tlen) {
                                uint32_t coords[2] = { lat_off, lon_off };
                                char refs[2] = { lref == 'S' ? 'S' : 'N', rref == 'W' ? 'W' : 'E' };
                                for (int c = 0; c < 2; c++) {
                                    const uint8_t *p = tiff + coords[c];
                                    uint32_t dn = fx_r32(p, le), dd = fx_r32(p + 4, le);
                                    uint32_t mn = fx_r32(p + 8, le), md = fx_r32(p + 12, le);
                                    uint32_t sn = fx_r32(p + 16, le), sd = fx_r32(p + 20, le);
                                    if (!dd) dd = 1;
                                    if (!md) md = 1;
                                    if (!sd) sd = 1;
                                    while ((dn > 200000u || dd > 200000u) && dd > 1u) { dn >>= 1; dd >>= 1; }
                                    while ((mn > 200000u || md > 200000u) && md > 1u) { mn >>= 1; md >>= 1; }
                                    while ((sn > 200000u || sd > 200000u) && sd > 1u) { sn >>= 1; sd >>= 1; }
                                    uint32_t deg_e4 = udiv32(dn * 10000u, dd, NULL) +
                                                      udiv32(mn * 10000u, md * 60u, NULL) +
                                                      udiv32(sn * 1000u, sd * 360u, NULL);
                                    uint32_t frac = 0, whole = udiv32(deg_e4, 10000u, &frac);
                                    char nb[16];
                                    if (c == 1) str_cat(gps, ", ", sizeof(gps));
                                    fotos_u32_str(whole, nb); str_cat(gps, nb, sizeof(gps));
                                    str_cat(gps, ".", sizeof(gps));
                                    uint32_t ftmp = frac;
                                    char f4[5];
                                    f4[4] = 0;
                                    for (int k = 3; k >= 0; k--) { uint32_t r = 0; ftmp = udiv32(ftmp, 10u, &r); f4[k] = (char)('0' + r); }
                                    str_cat(gps, f4, sizeof(gps));
                                    char rs[3] = { ' ', refs[c], 0 };
                                    str_cat(gps, rs, sizeof(gps));
                                }
                            }
                        }
                    }
                    break;
                }
                pos += 2 + seglen;
            }
        }
    }
    char out[512];
    out[0] = 0;
    str_cat(out, "{\"shutter\":\"", sizeof(out)); fotos_json_esc(out, sizeof(out), shutter);
    str_cat(out, "\",\"aperture\":\"", sizeof(out)); fotos_json_esc(out, sizeof(out), aperture);
    str_cat(out, "\",\"iso\":\"", sizeof(out)); fotos_json_esc(out, sizeof(out), iso);
    str_cat(out, "\",\"focal\":\"", sizeof(out)); fotos_json_esc(out, sizeof(out), focal);
    str_cat(out, "\",\"lens\":\"", sizeof(out)); fotos_json_esc(out, sizeof(out), lens);
    str_cat(out, "\",\"date\":\"", sizeof(out)); fotos_json_esc(out, sizeof(out), date);
    str_cat(out, "\",\"gps\":\"", sizeof(out)); fotos_json_esc(out, sizeof(out), gps);
    str_cat(out, "\"}", sizeof(out));
    fotos_send_hdr(cfd, "200 OK", "application/json; charset=utf-8", (uint32_t)str_len(out), "Cache-Control: public, max-age=3600");
    fotos_sock_send(cfd, out, (uint32_t)str_len(out));
}

/* ---- Streaming Uncompressed (STORE) ZIP Generator with IEEE CRC32 ---- */
static uint32_t g_crc32_tab[256];
static int      g_crc32_ready = 0;

static void fotos_crc32_init(void) {
    if (g_crc32_ready) return;
    for (uint32_t i = 0; i < 256u; i++) {
        uint32_t c = i;
        for (int b = 0; b < 8; b++) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        g_crc32_tab[i] = c;
    }
    g_crc32_ready = 1;
}

static uint32_t fotos_crc32_update(uint32_t crc, const uint8_t *buf, uint32_t len) {
    for (uint32_t i = 0; i < len; i++) crc = g_crc32_tab[(crc ^ buf[i]) & 0xFFu] ^ (crc >> 8);
    return crc;
}

static void zip_w16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v & 0xFFu); p[1] = (uint8_t)(v >> 8); }
static void zip_w32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu); p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu); p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

typedef struct {
    char     rel[56];
    char     bn[32];
    uint32_t size;
    uint32_t crc;
    uint32_t loc_off;
} ZipItem;

static void fotos_handle_zip(int cfd, const char *query_f) {
    fotos_crc32_init();
    ZipItem items[FOTOS_MAX_ZIP];
    int cnt = 0;
    const char *p = query_f;
    while (p && *p && cnt < FOTOS_MAX_ZIP) {
        char raw_tok[80], rel[56];
        int tl = 0;
        while (*p && *p != ',' && *p != '&' && tl + 1 < (int)sizeof(raw_tok)) raw_tok[tl++] = *p++;
        raw_tok[tl] = 0;
        if (*p == ',') p++;
        fotos_url_decode(raw_tok, rel, sizeof(rel));
        if (!fotos_safe_rel(rel)) continue;
        char fp[128];
        fotos_build_fullpath(rel, fp, sizeof(fp));
        int fd = fotos_open_ro(fp);
        if (fd < 0) continue;
        uint32_t fsz = fotos_file_size(fd);
        uint32_t crc = 0xFFFFFFFFu;
        uint32_t rd = 0;
        while (rd < fsz) {
            long n = fotos_read_fd(fd, g_f_iobuf, 32768u);
            if (n <= 0) break;
            crc = fotos_crc32_update(crc, g_f_iobuf, (uint32_t)n);
            rd += (uint32_t)n;
        }
        fotos_close_fd(fd);
        if (rd != fsz) continue;
        ZipItem *zi = &items[cnt++];
        str_copy(zi->rel, rel, sizeof(zi->rel));
        const char *bn = rel;
        for (int k = 0; rel[k]; k++) if (rel[k] == '/') bn = rel + k + 1;
        str_copy(zi->bn, bn, sizeof(zi->bn));
        zi->size = fsz;
        zi->crc = crc ^ 0xFFFFFFFFu;
    }
    if (cnt == 0) {
        fotos_send_hdr(cfd, "404 Not Found", "text/plain", 8, NULL);
        fotos_sock_send(cfd, "No files", 8);
        return;
    }

    /* Compute exact ZIP Content-Length */
    uint32_t cur_off = 0, cd_size = 0;
    for (int i = 0; i < cnt; i++) {
        uint32_t nl = (uint32_t)str_len(items[i].bn);
        items[i].loc_off = cur_off;
        cur_off += 30u + nl + items[i].size;
        cd_size += 46u + nl;
    }
    uint32_t total_len = cur_off + cd_size + 22u;
    fotos_send_hdr(cfd, "200 OK", "application/zip", total_len,
                   "Content-Disposition: attachment; filename=\"Leica_M11_Photos.zip\"");

    /* Stream Local File Headers + Uncompressed File Payloads */
    for (int i = 0; i < cnt; i++) {
        uint32_t nl = (uint32_t)str_len(items[i].bn);
        uint8_t lh[30];
        memset(lh, 0, sizeof(lh));
        zip_w32(lh + 0, 0x04034B50u);
        zip_w16(lh + 4, 20u);
        zip_w32(lh + 14, items[i].crc);
        zip_w32(lh + 18, items[i].size);
        zip_w32(lh + 22, items[i].size);
        zip_w16(lh + 26, (uint16_t)nl);
        if (fotos_sock_send(cfd, lh, 30u) < 0) return;
        if (fotos_sock_send(cfd, items[i].bn, nl) < 0) return;
        char fp[128];
        fotos_build_fullpath(items[i].rel, fp, sizeof(fp));
        int fd = fotos_open_ro(fp);
        if (fd < 0) return;
        uint32_t sent = 0;
        while (sent < items[i].size) {
            if (fotos_is_paused()) { fotos_close_fd(fd); return; }
            long n = fotos_read_fd(fd, g_f_iobuf, 32768u);
            if (n <= 0) break;
            if (fotos_sock_send(cfd, g_f_iobuf, (uint32_t)n) < 0) { fotos_close_fd(fd); return; }
            sent += (uint32_t)n;
        }
        fotos_close_fd(fd);
    }

    /* Stream Central Directory */
    for (int i = 0; i < cnt; i++) {
        uint32_t nl = (uint32_t)str_len(items[i].bn);
        uint8_t ch[46];
        memset(ch, 0, sizeof(ch));
        zip_w32(ch + 0, 0x02014B50u);
        zip_w16(ch + 4, 20u);
        zip_w16(ch + 6, 20u);
        zip_w32(ch + 16, items[i].crc);
        zip_w32(ch + 20, items[i].size);
        zip_w32(ch + 24, items[i].size);
        zip_w16(ch + 28, (uint16_t)nl);
        zip_w32(ch + 42, items[i].loc_off);
        if (fotos_sock_send(cfd, ch, 46u) < 0) return;
        if (fotos_sock_send(cfd, items[i].bn, nl) < 0) return;
    }

    /* End of Central Directory Record */
    uint8_t eocd[22];
    memset(eocd, 0, sizeof(eocd));
    zip_w32(eocd + 0, 0x06054B50u);
    zip_w16(eocd + 8, (uint16_t)cnt);
    zip_w16(eocd + 10, (uint16_t)cnt);
    zip_w32(eocd + 12, cd_size);
    zip_w32(eocd + 16, cur_off);
    fotos_sock_send(cfd, eocd, 22u);

    g_srv_tx_cnt += (uint32_t)cnt;
    str_copy(g_srv_last_file, "Leica_M11_Photos.zip", sizeof(g_srv_last_file));
    fotos_save_stat_file();
}

static int fotos_starts_with(const char *s, const char *pre) {
    for (int i = 0; pre[i]; i++) if (s[i] != pre[i]) return 0;
    return 1;
}

static void fotos_handle_client(int cfd, const char *peer_ip) {
    if (fotos_is_paused()) {
        fotos_send_hdr(cfd, "503 Service Unavailable", "text/plain", 0, "Cache-Control: no-cache");
        return;
    }
    if (peer_ip && peer_ip[0] && !str_equal(peer_ip, g_srv_last_ip)) {
        str_copy(g_srv_last_ip, peer_ip, sizeof(g_srv_last_ip));
        fotos_save_stat_file();
    }
    char req[2048];
    long n = fotos_read_fd(cfd, req, (uint32_t)(sizeof(req) - 1));
    if (n <= 4) return;
    req[n] = 0;

    if (fotos_starts_with(req, "OPTIONS ")) {
        fotos_send_hdr(cfd, "204 No Content", "text/plain", 0, "Access-Control-Max-Age: 86400");
        return;
    }
    int is_get = fotos_starts_with(req, "GET ");
    int is_post = fotos_starts_with(req, "POST ");
    if (!is_get && !is_post) {
        fotos_send_hdr(cfd, "405 Method Not Allowed", "text/plain", 3, NULL);
        fotos_sock_send(cfd, "405", 3);
        return;
    }
    int off0 = is_post ? 5 : 4;
    char raw_uri[512];
    int ui = 0;
    for (int i = off0; i < (int)n && req[i] != ' ' && req[i] != '\r' && req[i] != '\n' && ui + 1 < (int)sizeof(raw_uri); i++) {
        raw_uri[ui++] = req[i];
    }
    raw_uri[ui] = 0;

    char *qmark = NULL;
    for (int i = 0; raw_uri[i]; i++) if (raw_uri[i] == '?') { qmark = raw_uri + i; *qmark++ = 0; break; }

    /* Extract optional HTTP POST body if query string empty */
    const char *body = NULL;
    for (int i = 0; i + 3 < (int)n; i++) {
        if (req[i] == '\r' && req[i+1] == '\n' && req[i+2] == '\r' && req[i+3] == '\n') {
            body = req + i + 4;
            break;
        }
    }
    const char *params = (qmark && qmark[0]) ? qmark : body;

    char uri[512];
    fotos_url_decode(raw_uri, uri, sizeof(uri));

    if (str_equal(uri, "/") || str_equal(uri, "/index.html")) {
        fotos_send_hdr(cfd, "200 OK", "text/html; charset=utf-8", FOTOS_HTML_LEN, "Cache-Control: no-cache");
        fotos_sock_send(cfd, FOTOS_HTML_DATA, FOTOS_HTML_LEN);
    } else if (str_equal(uri, "/api/info")) {
        fotos_handle_info(cfd);
    } else if (str_equal(uri, "/api/photos")) {
        fotos_handle_photos(cfd, qmark);
    } else if (str_equal(uri, "/api/looks")) {
        fotos_handle_looks_get(cfd);
    } else if (str_equal(uri, "/api/looks/install")) {
        fotos_handle_looks_install(cfd, params);
    } else if (str_equal(uri, "/api/looks/delete")) {
        fotos_handle_looks_delete(cfd, params);
    } else if (str_equal(uri, "/api/sync_geo")) {
        fotos_handle_sync_geo(cfd, params);
    } else if (fotos_starts_with(uri, "/api/thumb/")) {
        fotos_handle_thumb(cfd, uri + 11);
    } else if (fotos_starts_with(uri, "/api/exif/")) {
        fotos_handle_exif(cfd, uri + 10);
    } else if (fotos_starts_with(uri, "/api/file/")) {
        int as_dl = (qmark && fotos_starts_with(qmark, "dl=1"));
        fotos_handle_file(cfd, uri + 10, as_dl, 1);
    } else if (str_equal(uri, "/api/zip") && qmark && fotos_starts_with(qmark, "f=")) {
        fotos_handle_zip(cfd, qmark + 2);
    } else if (fotos_starts_with(uri, "/DCIM/")) {
        fotos_handle_file(cfd, uri + 6, 0, 1);
    } else {
        fotos_send_hdr(cfd, "404 Not Found", "text/plain", 9, NULL);
        fotos_sock_send(cfd, "Not Found", 9);
    }
}

static void fotos_fmt_ipv4(const uint8_t ip[4], char *out, int cap) {
    out[0] = 0;
    for (int i = 0; i < 4; i++) {
        char nb[8];
        if (i > 0) str_cat(out, ".", cap);
        fotos_u32_str(ip[i], nb);
        str_cat(out, nb, cap);
    }
}

static void fotos_server_loop(uint16_t port) {
#ifdef HOST_PREVIEW
    int lfd = socket(AF_INET, SOCK_STREAM, 0);
    if (lfd < 0) return;
    int one = 1;
    setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons(port);
    sa.sin_addr.s_addr = INADDR_ANY;
    if (bind(lfd, (struct sockaddr *)&sa, sizeof(sa)) < 0 || listen(lfd, 16) < 0) {
        close(lfd);
        return;
    }
    fotos_save_stat_file();
    for (;;) {
        struct sockaddr_in ca;
        socklen_t clen = sizeof(ca);
        int cfd = accept(lfd, (struct sockaddr *)&ca, &clen);
        if (cfd < 0) continue;
        struct timeval tv = { 5, 0 };
        setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        struct timeval stv = { 15, 0 };
        setsockopt(cfd, SOL_SOCKET, SO_SNDTIMEO, &stv, sizeof(stv));
        char pip[24];
        fotos_fmt_ipv4((const uint8_t *)&ca.sin_addr.s_addr, pip, sizeof(pip));
        fotos_handle_client(cfd, pip);
        close(cfd);
    }
#else
    /* Exact BusyBox httpd daemon semantics for NX2000 snapshot-hibernation compatibility:
     * - Launched standalone from autoexec.sh AFTER wlan.sh brings up 192.168.0.1
     * - Binds ONLY 192.168.0.1:80 (never touches 127.0.0.1:80)
     * - Ephemeral scan arena freed immediately after EVERY /api/photos + 0 files left in /tmp
     * - Sleeps silently in pure blocking accept() (~310KB RAM idle, ZERO timers/wakeups!) */
    for (;;) {
        struct { uint16_t family; uint16_t port; uint32_t addr; uint8_t pad[8]; } sa;
        long lfd = sc3(SYS_SOCKET, 2 /* AF_INET */, SOCK_STREAM, 0);
        if (lfd < 0) { msleep(1000); continue; }
        int one = 1;
        {
            register long r7 __asm__("r7") = 294;
            register long r0 __asm__("r0") = lfd;
            register long r1 __asm__("r1") = 1; /* SOL_SOCKET */
            register long r2 __asm__("r2") = 2; /* SO_REUSEADDR */
            register long r3 __asm__("r3") = (long)&one;
            register long r4 __asm__("r4") = 4;
            __asm__ volatile("svc #0" : "+r"(r0) : "r"(r1),"r"(r2),"r"(r3),"r"(r4),"r"(r7) : "memory");
        }
        memset(&sa, 0, sizeof(sa));
        sa.family = 2; /* AF_INET */
        sa.port = (uint16_t)(((port & 0xFFu) << 8) | (port >> 8));
        sa.addr = 0x0100A8C0u; /* 192.168.0.1 in network byte order */
        if (sc3(SYS_BIND, lfd, (long)&sa, 16) != 0 || sc2(SYS_LISTEN, lfd, 16) != 0) {
            sc1(SYS_CLOSE, lfd);
            msleep(2000);
            continue;
        }
        fotos_save_stat_file();
        for (;;) {
            uint8_t ca[16];
            uint32_t clen = 16;
            long cfd = sc3(SYS_ACCEPT, lfd, (long)ca, (long)&clen);
            if (cfd < 0) {
                if (cfd == -4 || cfd == -11) continue; /* EINTR / EAGAIN */
                sc1(SYS_CLOSE, lfd);
                msleep(500);
                break;
            }
            struct { long sec, usec; } rtv = { 2, 0 }, stv = { 3, 0 };
            {
                register long r7 __asm__("r7") = 294;
                register long r0 __asm__("r0") = cfd;
                register long r1 __asm__("r1") = 1;
                register long r2 __asm__("r2") = 20;
                register long r3 __asm__("r3") = (long)&rtv;
                register long r4 __asm__("r4") = 8;
                __asm__ volatile("svc #0" : "+r"(r0) : "r"(r1),"r"(r2),"r"(r3),"r"(r4),"r"(r7) : "memory");
            }
            {
                register long r7 __asm__("r7") = 294;
                register long r0 __asm__("r0") = cfd;
                register long r1 __asm__("r1") = 1;
                register long r2 __asm__("r2") = 21;
                register long r3 __asm__("r3") = (long)&stv;
                register long r4 __asm__("r4") = 8;
                __asm__ volatile("svc #0" : "+r"(r0) : "r"(r1),"r"(r2),"r"(r3),"r"(r4),"r"(r7) : "memory");
            }
            char pip[24];
            fotos_fmt_ipv4(ca + 4, pip, sizeof(pip));
            fotos_handle_client((int)cfd, pip);
            sc1(SYS_CLOSE, cfd);
        }
    }
#endif
}

#endif /* !FOTOS_UI_ONLY */

#endif
