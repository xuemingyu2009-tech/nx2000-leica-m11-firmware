/* Leica M11-P Cold-Minimal World Map & ATGM336H GPS/BeiDou Location Page (PAGE_GPS)
 * Reads live NMEA & ESP32 sleep/link telemetry pushed to /tmp/m11_gps.txt. */

#ifndef LEICA_GPS_H
#define LEICA_GPS_H

#include "mfilm_worldmap.h"
#include "mfilm_atlas.h"

typedef struct {
    int      link;          /* 1 = ESP32-S3 actively connected via Telnet */
    int      sleeping;      /* 1 = ESP32-S3 is in Light Sleep (turn dial to wake) */
    int      sleep_pending; /* >0 countdown while SLEEP command queued to /tmp/m11_esp_cmd */
    int      search_pulse;  /* 1 = user just tapped SEARCH button (brief visual confirmation) */
    int      fix;           /* 0 = searching/no fix, 1 = valid GPS/BeiDou fix */
    int32_t  lat_e5;        /* signed degrees * 100000 (+N / -S) */
    int32_t  lon_e5;        /* signed degrees * 100000 (+E / -W) */
    int32_t  alt_m;         /* altitude in meters */
    int      sats;          /* total satellites used in 3D fix ($GNGGA) */
    int      vis_sats;      /* total visible GPS + BeiDou satellites */
    int      gps_used;      /* GPS satellites used in fix ($GPGSA) */
    int      bd_used;       /* BeiDou satellites used in fix ($BDGSA) */
    int      gps_sig;       /* GPS satellites with real RF signal SNR > 0 ($GPGSV) */
    int      bd_sig;        /* BeiDou satellites with real RF signal SNR > 0 ($BDGSV) */
    int      gps_vis;       /* GPS visible satellites in almanac ($GPGSV) */
    int      bd_vis;        /* BeiDou visible satellites in almanac ($BDGSV) */
    uint32_t rx_cnt;        /* NMEA sentences received by ESP32 */
    uint32_t esp_up_sec;    /* Total ESP32-S3 powered-on uptime (seconds, includes Light Sleep) */
    uint32_t esp_slp_sec;   /* Cumulative ESP32-S3 Light Sleep duration (seconds) */
    char     utc_time[12];  /* "HH:MM:SS" */
    char     utc_date[12];  /* "YYYY-MM-DD" */
} GpsState;

static GpsState g_gps;
static int      g_esp_sleep_toast = 0; /* >0 while showing transient sleep prompt banner */
static uint32_t g_gps_utc_epoch = 0;      /* Synced UTC Unix epoch (seconds) from satellite */
static uint32_t g_gps_utc_sync_ms = 0;    /* monotonic_ms() when g_gps_utc_epoch was anchored */
static uint32_t g_gps_last_raw_epoch = 0; /* Last raw NMEA epoch so cached duty-sleep doesn't freeze clock */
static int32_t  g_gps_last_lat_e5 = 0;    /* Last valid fix lat for timezone lookup */
static int32_t  g_gps_last_lon_e5 = 0;    /* Last valid fix lon for timezone lookup */
static int      g_phone_tz_valid = 0;     /* 1 when phone synced exact timezone offset (minutes) */
static int      g_phone_tz_min = 0;       /* Signed UTC offset in minutes from phone (e.g. +480) */
static uint32_t g_phone_last_epoch = 0;   /* Last phone-synced UTC epoch */
static uint32_t g_esp_up_base = 0;        /* Anchored ESP32 uptime (seconds) */
static uint32_t g_esp_up_sync_ms = 0;     /* monotonic_ms() when g_esp_up_base was anchored */
static uint32_t g_esp_up_raw = 0;         /* Last raw UP= from ESP32 */
static uint32_t g_esp_slp_base = 0;       /* Anchored ESP32 sleep seconds */
static int      g_esp_up_valid = 0;       /* 1 once ESP32 has reported UP= */
static int      g_gps_zoom_mode = 1;         /* 0=World, 1=Country Auto-Fit, 2=Custom/Street Zoom */
static int32_t  g_gps_span_e5 = 2400;        /* Custom zoom viewport height in 1e-5 deg (500=550m .. 2500000=25deg) */
static int32_t  g_gps_pan_lon_e5 = 0;        /* User 1-finger pan offset from live GPS fix */
static int32_t  g_gps_pan_lat_e5 = 0;
static int32_t  g_gps_cur_vlat_e5 = 2400000; /* Last rendered viewport lat span (for smooth pinch & pan) */
static int32_t  g_gps_cur_vlon_e5 = 6400000;
static uint8_t  g_wmap_bits[WMAP_RAW_LEN];
static int      g_wmap_ready = 0;
static int16_t  g_atlas_vx[1200];
static int16_t  g_atlas_vy[1200];
static int16_t  g_atlas_sx[1200];
static int16_t  g_atlas_sy[1200];

/* Fixed-point cos(deg) * 1024 for deg = 0..90 (true aspect-ratio projection with zero FPU) */
static const uint16_t ATLAS_COS_Q10[91] = {
    1024,1024,1023,1023,1022,1020,1018,1016,1014,1011,
    1008,1005,1002, 998, 994, 989, 984, 979, 974, 968,
     962, 956, 949, 943, 935, 928, 920, 912, 904, 896,
     887, 878, 868, 859, 849, 839, 828, 818, 807, 796,
     784, 773, 761, 749, 737, 724, 711, 698, 685, 672,
     658, 644, 630, 616, 602, 587, 573, 558, 543, 527,
     512, 496, 481, 465, 449, 433, 416, 400, 384, 367,
     350, 333, 316, 299, 282, 265, 248, 230, 213, 195,
     178, 160, 142, 125, 107,  89,  71,  54,  36,  18, 18
};

static int32_t atlas_sdiv(int32_t num, int32_t den) {
    if (den == 0) return 0;
    if (den < 0) { num = -num; den = -den; }
    if (num >= 0) return (int32_t)udiv32((uint32_t)num, (uint32_t)den, NULL);
    return -(int32_t)udiv32((uint32_t)(-num), (uint32_t)den, NULL);
}

static int atlas_decode_shape(const AtlasShape *sh, int16_t *ox, int16_t *oy, int cap) {
    int n = (int)sh->n_pts;
    if (n <= 0 || n > cap) return 0;
    uint32_t off = sh->data_off;
    if (off + 4u > ATLAS_VDATA_LEN) return 0;
    const uint8_t *p = ATLAS_VDATA + off;
    int32_t x = (int16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
    int32_t y = (int16_t)((uint16_t)p[2] | ((uint16_t)p[3] << 8));
    p += 4;
    ox[0] = (int16_t)x;
    oy[0] = (int16_t)y;
    for (int i = 1; i < n; i++) {
        int8_t b = (int8_t)(*p++);
        if (b == -128) {
            int16_t dx = (int16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
            int16_t dy = (int16_t)((uint16_t)p[2] | ((uint16_t)p[3] << 8));
            p += 4;
            x += dx;
            y += dy;
        } else {
            int8_t dy = (int8_t)(*p++);
            x += b;
            y += dy;
        }
        ox[i] = (int16_t)x;
        oy[i] = (int16_t)y;
    }
    return n;
}

static int atlas_point_in_poly(int32_t px, int32_t py, const int16_t *vx, const int16_t *vy, int n) {
    int inside = 0;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        int32_t y1 = vy[i], y2 = vy[j];
        if ((y1 > py) != (y2 > py)) {
            int32_t x1 = vx[i], x2 = vx[j];
            int32_t ix = x1 + atlas_sdiv((x2 - x1) * (py - y1), y2 - y1);
            if (px < ix) inside = !inside;
        }
    }
    return inside;
}

/* Locate country & primary polygon containing (lon_c2, lat_c2); coastal fallback within 1.5 deg */
static int atlas_find_country(int32_t lon_c2, int32_t lat_c2, int *out_poly) {
    *out_poly = -1;
    for (int i = 0; i < ATLAS_POLY_COUNT; i++) {
        const AtlasShape *sh = &ATLAS_POLYS[i];
        if (lon_c2 < sh->min_lon || lon_c2 > sh->max_lon || lat_c2 < sh->min_lat || lat_c2 > sh->max_lat) continue;
        int n = atlas_decode_shape(sh, g_atlas_vx, g_atlas_vy, 1200);
        if (n >= 3 && atlas_point_in_poly(lon_c2, lat_c2, g_atlas_vx, g_atlas_vy, n)) {
            *out_poly = i;
            return (int)sh->country_id;
        }
    }
    /* Coastal fallback: nearest polygon bbox within 1.5 deg (150 c2 units) */
    int best_cid = -1, best_pi = -1;
    int32_t best_d2 = 150 * 150;
    for (int i = 0; i < ATLAS_POLY_COUNT; i++) {
        const AtlasShape *sh = &ATLAS_POLYS[i];
        int32_t dx = (lon_c2 < sh->min_lon) ? (sh->min_lon - lon_c2) : ((lon_c2 > sh->max_lon) ? (lon_c2 - sh->max_lon) : 0);
        int32_t dy = (lat_c2 < sh->min_lat) ? (sh->min_lat - lat_c2) : ((lat_c2 > sh->max_lat) ? (lat_c2 - sh->max_lat) : 0);
        if (dx > 150 || dy > 150) continue;
        int32_t d2 = dx * dx + dy * dy;
        if (d2 < best_d2) {
            best_d2 = d2;
            best_cid = (int)sh->country_id;
            best_pi = i;
        }
    }
    *out_poly = best_pi;
    return best_cid;
}

/* Cohen-Sutherland clipped 1px line inside [x_min..x_max, y_min..y_max] */
static int atlas_outcode(int32_t x, int32_t y, int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    int c = 0;
    if (x < x0) c |= 1; else if (x > x1) c |= 2;
    if (y < y0) c |= 4; else if (y > y1) c |= 8;
    return c;
}

static void atlas_draw_line_clip(int32_t ax, int32_t ay, int32_t bx, int32_t by,
                                 int32_t cx0, int32_t cy0, int32_t cx1, int32_t cy1, uint32_t col) {
    int c0 = atlas_outcode(ax, ay, cx0, cy0, cx1, cy1);
    int c1 = atlas_outcode(bx, by, cx0, cy0, cx1, cy1);
    for (int iter = 0; iter < 12; iter++) {
        if ((c0 | c1) == 0) break;
        if (c0 & c1) return;
        int co = c0 ? c0 : c1;
        int32_t nx = 0, ny = 0;
        if (co & 8)      { nx = ax + atlas_sdiv((bx - ax) * (cy1 - ay), by - ay); ny = cy1; }
        else if (co & 4) { nx = ax + atlas_sdiv((bx - ax) * (cy0 - ay), by - ay); ny = cy0; }
        else if (co & 2) { ny = ay + atlas_sdiv((by - ay) * (cx1 - ax), bx - ax); nx = cx1; }
        else             { ny = ay + atlas_sdiv((by - ay) * (cx0 - ax), bx - ax); nx = cx0; }
        if (co == c0) { ax = nx; ay = ny; c0 = atlas_outcode(ax, ay, cx0, cy0, cx1, cy1); }
        else          { bx = nx; by = ny; c1 = atlas_outcode(bx, by, cx0, cy0, cx1, cy1); }
    }
    if (c0 | c1) return;
    int dx = (bx >= ax) ? (bx - ax) : (ax - bx);
    int dy = (by >= ay) ? (by - ay) : (ay - by);
    int sx = (ax < bx) ? 1 : -1;
    int sy = (ay < by) ? 1 : -1;
    int err = dx - dy;
    while (1) {
        if (ax >= cx0 && ax <= cx1 && ay >= cy0 && ay <= cy1) canvas[ay][ax] = col;
        if (ax == bx && ay == by) break;
        int e2 = err << 1;
        if (e2 > -dy) { err -= dy; ax += sx; }
        if (e2 <  dx) { err += dx; ay += sy; }
    }
}

/* Even-odd scanline polygon fill clipped strictly inside [MX0..MX0+WMAP_W-1, MY0..MY0+WMAP_H-1] */
static void atlas_fill_poly_clip(const int16_t *sx, const int16_t *sy, int n,
                                 int MX0, int MY0, int W, int H, uint32_t col) {
    if (n < 3) return;
    int y_min = MY0 + H - 1, y_max = MY0;
    for (int i = 0; i < n; i++) {
        if (sy[i] < y_min) y_min = sy[i];
        if (sy[i] > y_max) y_max = sy[i];
    }
    if (y_min < MY0) y_min = MY0;
    if (y_max > MY0 + H - 1) y_max = MY0 + H - 1;
    if (y_min > y_max) return;

    int32_t xs[96];
    for (int y = y_min; y <= y_max; y++) {
        int nx = 0;
        for (int i = 0, j = n - 1; i < n && nx < 96; j = i++) {
            int32_t y1 = sy[i], y2 = sy[j];
            if ((y1 <= y && y2 > y) || (y2 <= y && y1 > y)) {
                int32_t x1 = sx[i], x2 = sx[j];
                xs[nx++] = x1 + atlas_sdiv((x2 - x1) * (y - y1), y2 - y1);
            }
        }
        /* Insertion sort small crossing array */
        for (int a = 1; a < nx; a++) {
            int32_t key = xs[a];
            int b = a - 1;
            while (b >= 0 && xs[b] > key) { xs[b + 1] = xs[b]; b--; }
            xs[b + 1] = key;
        }
        uint32_t *row = canvas[y];
        for (int k = 0; k + 1 < nx; k += 2) {
            int32_t x0 = xs[k], x1 = xs[k + 1];
            if (x1 < MX0 || x0 > MX0 + W - 1) continue;
            if (x0 < MX0) x0 = MX0;
            if (x1 > MX0 + W - 1) x1 = MX0 + W - 1;
            for (int32_t x = x0; x <= x1; x++) row[x] = col;
        }
    }
}

static void atlas_project_pts_e5(const int16_t *vx, const int16_t *vy, int n,
                                 int32_t vlon0_e5, int32_t vlon_span_e5,
                                 int32_t vlat1_e5, int32_t vlat_span_e5,
                                 int MX0, int MY0, int W, int H, int16_t *sx, int16_t *sy) {
    int shift = (vlon_span_e5 > 2000000 || vlat_span_e5 > 2000000) ? 4 : 0;
    int32_t vlon_s = vlon_span_e5 >> shift; if (vlon_s < 1) vlon_s = 1;
    int32_t vlat_s = vlat_span_e5 >> shift; if (vlat_s < 1) vlat_s = 1;
    for (int i = 0; i < n; i++) {
        int32_t dlon = ((int32_t)vx[i] * 1000 - vlon0_e5) >> shift;
        int32_t dlat = (vlat1_e5 - (int32_t)vy[i] * 1000) >> shift;
        if (dlon > 2500000) dlon = 2500000; else if (dlon < -2500000) dlon = -2500000;
        if (dlat > 2500000) dlat = 2500000; else if (dlat < -2500000) dlat = -2500000;
        int32_t px = MX0 + atlas_sdiv(dlon * (W - 1), vlon_s);
        int32_t py = MY0 + atlas_sdiv(dlat * (H - 1), vlat_s);
        if (px < -16000) px = -16000; else if (px > 16000) px = 16000;
        if (py < -16000) py = -16000; else if (py > 16000) py = 16000;
        sx[i] = (int16_t)px;
        sy[i] = (int16_t)py;
    }
}

#include "leica_map_tiles.h"

static void gps_map_set_span(int32_t new_span_e5) {
    if (new_span_e5 < 500) new_span_e5 = 500;         /* ~550m tall (ultra-detailed street/alley) */
    if (new_span_e5 > 2500000) new_span_e5 = 2500000; /* 25 deg tall (multi-province) */
    g_gps_span_e5 = new_span_e5;
    g_gps_zoom_mode = 2;
}

static void gps_map_zoom_step(int zoom_in) {
    int32_t base = (g_gps_zoom_mode == 2) ? g_gps_span_e5 : g_gps_cur_vlat_e5;
    if (base < 500) base = 500;
    if (zoom_in) {
        if (g_gps_zoom_mode == 0) {
            g_gps_zoom_mode = 1;
            g_gps_pan_lon_e5 = 0; g_gps_pan_lat_e5 = 0;
        } else {
            int32_t ns = (base > 400000) ? (base / 3) : (base / 2);
            gps_map_set_span(ns);
        }
    } else {
        if (g_gps_zoom_mode == 2) {
            int32_t ns = base * 2;
            if (ns >= 2400000) {
                g_gps_zoom_mode = 1;
                g_gps_pan_lon_e5 = 0; g_gps_pan_lat_e5 = 0;
            } else {
                gps_map_set_span(ns);
            }
        } else if (g_gps_zoom_mode == 1) {
            g_gps_zoom_mode = 0;
            g_gps_pan_lon_e5 = 0; g_gps_pan_lat_e5 = 0;
        }
    }
}

static int gps_is_leap(int y) {
    uint32_t r4 = 0, r100 = 0, r400 = 0;
    udiv32((uint32_t)y, 4u, &r4);
    udiv32((uint32_t)y, 100u, &r100);
    udiv32((uint32_t)y, 400u, &r400);
    return (r4 == 0u && r100 != 0u) || (r400 == 0u);
}

static int gps_mdays(int y, int mo) {
    static const uint8_t md[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (mo < 1 || mo > 12) return 30;
    return (mo == 2 && gps_is_leap(y)) ? 29 : (int)md[mo - 1];
}

static int gps_parse_2d(const char *p) {
    if (p[0] < '0' || p[0] > '9' || p[1] < '0' || p[1] > '9') return -1;
    return (p[0] - '0') * 10 + (p[1] - '0');
}

/* Convert UTC YYYY-MM-DD + HH:MM:SS (2024..2099) to uint32_t Unix epoch (zero 64-bit div) */
static uint32_t gps_parse_utc_epoch(const char *date_s, const char *time_s) {
    if (str_len(date_s) < 10 || str_len(time_s) < 8) return 0u;
    if ((date_s[4] != '-' && date_s[4] != ':') || (date_s[7] != '-' && date_s[7] != ':')) return 0u;
    if (time_s[2] != ':' || time_s[5] != ':') return 0u;
    int yh = gps_parse_2d(date_s + 0), yl = gps_parse_2d(date_s + 2);
    int mo = gps_parse_2d(date_s + 5), d  = gps_parse_2d(date_s + 8);
    int h  = gps_parse_2d(time_s + 0), mi = gps_parse_2d(time_s + 3), s = gps_parse_2d(time_s + 6);
    if (yh < 0 || yl < 0 || mo < 1 || mo > 12 || d < 1 || h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 59) return 0u;
    int y = yh * 100 + yl;
    if (y < 2024 || y > 2099 || d > gps_mdays(y, mo)) return 0u;

    /* Days since 2000-01-01 (Unix epoch 946684800) */
    uint32_t days = 0u;
    for (int yy = 2000; yy < y; yy++) days += gps_is_leap(yy) ? 366u : 365u;
    for (int mm = 1; mm < mo; mm++) days += (uint32_t)gps_mdays(y, mm);
    days += (uint32_t)(d - 1);
    return 946684800u + days * 86400u + (uint32_t)h * 3600u + (uint32_t)mi * 60u + (uint32_t)s;
}

static void gps_epoch_to_ymdhms(uint32_t epoch, int *oy, int *omo, int *od, int *oh, int *omi, int *os) {
    if (epoch < 946684800u) epoch = 946684800u;
    uint32_t sec2000 = epoch - 946684800u;
    uint32_t rem = 0u;
    uint32_t days = udiv32(sec2000, 86400u, &rem);
    int y = 2000;
    while (y < 2099) {
        uint32_t yd = gps_is_leap(y) ? 366u : 365u;
        if (days < yd) break;
        days -= yd;
        y++;
    }
    int mo = 1;
    while (mo <= 12) {
        uint32_t md = (uint32_t)gps_mdays(y, mo);
        if (days < md) break;
        days -= md;
        mo++;
    }
    uint32_t r2 = 0u, r3 = 0u;
    int h = (int)udiv32(rem, 3600u, &r2);
    int mi = (int)udiv32(r2, 60u, &r3);
    *oy = y; *omo = mo; *od = (int)days + 1;
    *oh = h; *omi = mi; *os = (int)r3;
}

static void gps_fmt_2d(char *p, int v) {
    uint32_t rem = 0u;
    uint32_t hi = udiv32((uint32_t)(v < 0 ? 0 : v), 10u, &rem);
    p[0] = (char)('0' + (hi % 10u));
    p[1] = (char)('0' + rem);
}

/* Format epoch into 20-byte EXIF string "YYYY:MM:DD HH:MM:SS" */
static void gps_format_exif_dt(uint32_t epoch, char out[20]) {
    int y = 2026, mo = 1, d = 1, h = 0, mi = 0, s = 0;
    gps_epoch_to_ymdhms(epoch, &y, &mo, &d, &h, &mi, &s);
    uint32_t ylo = 0u;
    uint32_t yhi = udiv32((uint32_t)y, 100u, &ylo);
    gps_fmt_2d(out + 0, (int)yhi);
    gps_fmt_2d(out + 2, (int)ylo);
    out[4] = ':'; gps_fmt_2d(out + 5, mo);
    out[7] = ':'; gps_fmt_2d(out + 8, d);
    out[10] = ' '; gps_fmt_2d(out + 11, h);
    out[13] = ':'; gps_fmt_2d(out + 14, mi);
    out[16] = ':'; gps_fmt_2d(out + 17, s);
    out[19] = 0;
}

/* Auto timezone offset in hours: UTC+8 across all of China, longitude/15 elsewhere */
static int gps_tz_hours(int32_t lat_e5, int32_t lon_e5) {
    if (lat_e5 == 0 && lon_e5 == 0) return 8;
    if (lat_e5 >= 1800000 && lat_e5 <= 5400000 && lon_e5 >= 7300000 && lon_e5 <= 13500000) return 8;
    if (lon_e5 >= 0) return (int)udiv32((uint32_t)lon_e5 + 750000u, 1500000u, NULL);
    return -(int)udiv32((uint32_t)(-lon_e5) + 750000u, 1500000u, NULL);
}

static uint32_t gps_current_utc_epoch(void) {
    if (g_gps_utc_epoch == 0u) return 0u;
#ifndef HOST_PREVIEW
    uint32_t elapsed_ms = monotonic_ms() - g_gps_utc_sync_ms;
    return g_gps_utc_epoch + udiv32(elapsed_ms, 1000u, NULL);
#else
    return g_gps_utc_epoch;
#endif
}

static uint32_t gps_live_esp_uptime_sec(void) {
    if (!g_esp_up_valid) return g_gps.esp_up_sec;
#ifndef HOST_PREVIEW
    uint32_t elapsed_s = udiv32(monotonic_ms() - g_esp_up_sync_ms, 1000u, NULL);
    return g_esp_up_base + elapsed_s;
#else
    return g_esp_up_base;
#endif
}

static uint32_t gps_live_esp_sleep_sec(void) {
    if (!g_esp_up_valid) return g_gps.esp_slp_sec;
#ifndef HOST_PREVIEW
    if (g_gps.sleeping) {
        uint32_t elapsed_s = udiv32(monotonic_ms() - g_esp_up_sync_ms, 1000u, NULL);
        return g_esp_slp_base + elapsed_s;
    }
#endif
    return g_esp_slp_base;
}

/* Format duration seconds as "HH:MM:SS" (or "Xd HH:MM:SS" when >= 24h) using pure udiv32 */
static void gps_fmt_hms(uint32_t sec, char *out, int cap) {
    uint32_t rem = 0u, r2 = 0u, r3 = 0u;
    uint32_t days = udiv32(sec, 86400u, &rem);
    uint32_t h = udiv32(rem, 3600u, &r2);
    uint32_t m = udiv32(r2, 60u, &r3);
    char tmp[24];
    tmp[0] = 0;
    if (days > 0u) {
        char db[12];
        int_to_str((int)days, db);
        str_copy(tmp, db, sizeof(tmp));
        str_cat(tmp, "d ", sizeof(tmp));
    }
    char hms[10];
    gps_fmt_2d(hms + 0, (int)h);
    hms[2] = ':';
    gps_fmt_2d(hms + 3, (int)m);
    hms[5] = ':';
    gps_fmt_2d(hms + 6, (int)r3);
    hms[8] = 0;
    str_cat(tmp, hms, sizeof(tmp));
    str_copy(out, tmp, cap);
}

static void wmap_ensure_decoded(void) {
    if (g_wmap_ready) return;
    int i = 0, out = 0;
    while (i < WMAP_RLE_LEN && out < WMAP_RAW_LEN) {
        uint8_t b = WMAP_RLE[i++];
        if (b >= 128u) {
            int run = 257 - (int)b;
            uint8_t v = (i < WMAP_RLE_LEN) ? WMAP_RLE[i++] : 0;
            if (out + run > WMAP_RAW_LEN) run = WMAP_RAW_LEN - out;
            while (run-- > 0) g_wmap_bits[out++] = v;
        } else {
            int lit = (int)b + 1;
            if (out + lit > WMAP_RAW_LEN) lit = WMAP_RAW_LEN - out;
            while (lit-- > 0 && i < WMAP_RLE_LEN) g_wmap_bits[out++] = WMAP_RLE[i++];
        }
    }
    while (out < WMAP_RAW_LEN) g_wmap_bits[out++] = 0;
    g_wmap_ready = 1;
}

static inline int wmap_is_land(int x, int y) {
    if (x < 0 || x >= WMAP_W || y < 0 || y >= WMAP_H) return 0;
    int idx = y * WMAP_W + x;
    return (g_wmap_bits[idx >> 3] >> (idx & 7)) & 1;
}

static int32_t gps_parse_e5(const char *s) {
    int neg = 0;
    if (*s == '-') { neg = 1; s++; }
    else if (*s == '+') s++;
    int32_t whole = 0;
    while (*s >= '0' && *s <= '9') { whole = whole * 10 + (*s - '0'); s++; }
    int32_t frac = 0, fdig = 0;
    if (*s == '.') {
        s++;
        while (*s >= '0' && *s <= '9' && fdig < 5) {
            frac = frac * 10 + (*s - '0');
            fdig++;
            s++;
        }
    }
    while (fdig < 5) { frac *= 10; fdig++; }
    int32_t res = whole * 100000 + frac;
    return neg ? -res : res;
}

static int32_t gps_parse_int(const char *s) {
    int neg = 0;
    if (*s == '-') { neg = 1; s++; }
    int32_t v = 0;
    while (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; }
    return neg ? -v : v;
}

/* Format signed e5 coordinate into e.g. "31.2304 N" (zero FPU, pure integer) */
static void gps_fmt_coord(int32_t e5, char pos_ch, char neg_ch, char *out, int cap) {
    char hemi = (e5 < 0) ? neg_ch : pos_ch;
    uint32_t a = (uint32_t)(e5 < 0 ? -e5 : e5);
    uint32_t whole = udiv32(a, 100000u, NULL);
    uint32_t rem = a - whole * 100000u;
    uint32_t frac4 = udiv32(rem + 5u, 10u, NULL); /* 4 decimal places rounded */
    if (frac4 >= 10000u) { whole++; frac4 -= 10000u; }

    char nb[16];
    int_to_str((int)whole, nb);
    str_copy(out, nb, cap);
    str_cat(out, ".", cap);
    char fbuf[8];
    fbuf[0] = (char)('0' + udiv32(frac4, 1000u, NULL) % 10u);
    fbuf[1] = (char)('0' + udiv32(frac4, 100u, NULL) % 10u);
    fbuf[2] = (char)('0' + udiv32(frac4, 10u, NULL) % 10u);
    fbuf[3] = (char)('0' + (frac4 % 10u));
    fbuf[4] = ' ';
    fbuf[5] = hemi;
    fbuf[6] = 0;
    str_cat(out, fbuf, cap);
}

/* Queue manual Light Sleep command to ESP32-S3 via RAM file polled over Telnet */
static void gps_request_esp_sleep(void) {
#ifndef HOST_PREVIEW
    long fd = sc3(SYS_OPEN, (long)"/tmp/m11_esp_cmd", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        write_all((int)fd, "M11_CMD_GO_SLEEP\n", 17);
        sc1(SYS_CLOSE, fd);
    }
#endif
    g_gps.sleep_pending = 8; /* Hold pending state for up to ~12s while ESP32 (2.5s locked poll) confirms SLEEP=1 */
    g_gps.sleeping = 1;
    g_gps.link = 0;
    g_esp_sleep_toast = 1;
}

/* Queue ATGM336H GPS+BDS dual-mode hot-start satellite search command to ESP32-S3 */
static void gps_request_search(void) {
#ifndef HOST_PREVIEW
    long fd = sc3(SYS_OPEN, (long)"/tmp/m11_esp_cmd", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        write_all((int)fd, "M11_CMD_GPS_SEARCH\n", 19);
        sc1(SYS_CLOSE, fd);
    }
#endif
    g_gps.search_pulse = 1;
}

/* Non-blocking fast RAM file read (/tmp/m11_gps.txt from ESP32-S3 + /tmp/m11_phone_geo.txt fallback from Phone) */
static int gps_poll_file(void) {
#ifdef HOST_PREVIEW
    return 0;
#else
    GpsState ng;
    memset(&ng, 0, sizeof(ng));
    ng.search_pulse = g_gps.search_pulse;
    int seen_up = 0;
    int has_esp_file = 0;

    long fd = sc3(SYS_OPEN, (long)"/tmp/m11_gps.txt", O_RDONLY, 0);
    if (fd >= 0) {
        char buf[448];
        long n = sc3(SYS_READ, fd, (long)buf, (long)(sizeof(buf) - 1));
        sc1(SYS_CLOSE, fd);
        if (n > 0) {
            has_esp_file = 1;
            buf[n] = 0;
            for (int i = 0; i < (int)n; i++) {
                if (i == 0 || buf[i - 1] == '\n' || buf[i - 1] == '\r') {
                    int eq = i;
                    while (eq < (int)n && buf[eq] != '=' && buf[eq] != '\n') eq++;
                    if (eq >= (int)n || buf[eq] != '=') continue;
                    int end = eq + 1;
                    while (end < (int)n && buf[end] != '\n' && buf[end] != '\r') end++;
                    char val[24];
                    int vl = end - (eq + 1);
                    if (vl >= (int)sizeof(val)) vl = (int)sizeof(val) - 1;
                    for (int k = 0; k < vl; k++) val[k] = buf[eq + 1 + k];
                    val[vl] = 0;
                    int kl = eq - i;
                    if (kl == 4 && buf[i]=='L' && buf[i+1]=='I' && buf[i+2]=='N' && buf[i+3]=='K') ng.link = gps_parse_int(val) ? 1 : 0;
                    else if (kl == 5 && buf[i]=='S' && buf[i+1]=='L' && buf[i+2]=='E' && buf[i+3]=='E' && buf[i+4]=='P') ng.sleeping = gps_parse_int(val) ? 1 : 0;
                    else if (kl == 2 && buf[i]=='U' && buf[i+1]=='P') { ng.esp_up_sec = (uint32_t)gps_parse_int(val); seen_up = 1; }
                    else if (kl == 3 && buf[i]=='S' && buf[i+1]=='L' && buf[i+2]=='P') ng.esp_slp_sec = (uint32_t)gps_parse_int(val);
                    else if (kl == 3 && buf[i]=='F' && buf[i+1]=='I' && buf[i+2]=='X') ng.fix = gps_parse_int(val) ? 1 : 0;
                    else if (kl == 3 && buf[i]=='L' && buf[i+1]=='A' && buf[i+2]=='T') ng.lat_e5 = gps_parse_e5(val);
                    else if (kl == 3 && buf[i]=='L' && buf[i+1]=='O' && buf[i+2]=='N') ng.lon_e5 = gps_parse_e5(val);
                    else if (kl == 3 && buf[i]=='A' && buf[i+1]=='L' && buf[i+2]=='T') ng.alt_m = gps_parse_int(val);
                    else if (kl == 4 && buf[i]=='S' && buf[i+1]=='A' && buf[i+2]=='T') ng.sats = gps_parse_int(val);
                    else if (kl == 3 && buf[i]=='V' && buf[i+1]=='I' && buf[i+2]=='S') ng.vis_sats = gps_parse_int(val);
                    else if (kl == 4 && buf[i]=='G' && buf[i+1]=='U' && buf[i+2]=='S' && buf[i+3]=='E') ng.gps_used = gps_parse_int(val);
                    else if (kl == 4 && buf[i]=='B' && buf[i+1]=='U' && buf[i+2]=='S' && buf[i+3]=='E') ng.bd_used = gps_parse_int(val);
                    else if (kl == 4 && buf[i]=='G' && buf[i+1]=='S' && buf[i+2]=='I' && buf[i+3]=='G') ng.gps_sig = gps_parse_int(val);
                    else if (kl == 4 && buf[i]=='B' && buf[i+1]=='S' && buf[i+2]=='I' && buf[i+3]=='G') ng.bd_sig = gps_parse_int(val);
                    else if (kl == 4 && buf[i]=='G' && buf[i+1]=='V' && buf[i+2]=='I' && buf[i+3]=='S') ng.gps_vis = gps_parse_int(val);
                    else if (kl == 4 && buf[i]=='B' && buf[i+1]=='V' && buf[i+2]=='I' && buf[i+3]=='S') ng.bd_vis = gps_parse_int(val);
                    else if (kl == 2 && buf[i]=='R' && buf[i+1]=='X') ng.rx_cnt = (uint32_t)gps_parse_int(val);
                    else if (kl == 4 && buf[i]=='T' && buf[i+1]=='I' && buf[i+2]=='M') str_copy(ng.utc_time, val, sizeof(ng.utc_time));
                    else if (kl == 4 && buf[i]=='D' && buf[i+1]=='A' && buf[i+2]=='T') str_copy(ng.utc_date, val, sizeof(ng.utc_date));
                }
            }
        }
    }

    /* Check phone-pushed timestamp & GPS (/tmp/m11_phone_geo.txt from Leica FOTOS /api/sync_geo) */
    int has_phone_file = 0;
    uint32_t ph_ep = 0;
    int32_t ph_lat_e5 = 0, ph_lon_e5 = 0, ph_alt_m = 0;
    int ph_tz_seen = 0, ph_tz_min = 0;
    long pfd = sc3(SYS_OPEN, (long)"/tmp/m11_phone_geo.txt", O_RDONLY, 0);
    if (pfd >= 0) {
        char pbuf[256];
        long pn = sc3(SYS_READ, pfd, (long)pbuf, (long)(sizeof(pbuf) - 1));
        sc1(SYS_CLOSE, pfd);
        if (pn > 0) {
            has_phone_file = 1;
            pbuf[pn] = 0;
            for (int i = 0; i < (int)pn; i++) {
                if (i == 0 || pbuf[i - 1] == '\n' || pbuf[i - 1] == '\r') {
                    int eq = i;
                    while (eq < (int)pn && pbuf[eq] != '=' && pbuf[eq] != '\n') eq++;
                    if (eq >= (int)pn || pbuf[eq] != '=') continue;
                    int end = eq + 1;
                    while (end < (int)pn && pbuf[end] != '\n' && pbuf[end] != '\r') end++;
                    char val[24];
                    int vl = end - (eq + 1);
                    if (vl >= (int)sizeof(val)) vl = (int)sizeof(val) - 1;
                    for (int k = 0; k < vl; k++) val[k] = pbuf[eq + 1 + k];
                    val[vl] = 0;
                    int kl = eq - i;
                    if (kl == 5 && pbuf[i]=='E' && pbuf[i+1]=='P' && pbuf[i+2]=='O' && pbuf[i+3]=='C' && pbuf[i+4]=='H') {
                        uint32_t v = 0;
                        for (int k = 0; val[k] >= '0' && val[k] <= '9'; k++) v = v * 10u + (uint32_t)(val[k] - '0');
                        ph_ep = v;
                    } else if (kl == 6 && pbuf[i]=='T' && pbuf[i+1]=='Z' && pbuf[i+2]=='_' && pbuf[i+3]=='M' && pbuf[i+4]=='I' && pbuf[i+5]=='N') {
                        ph_tz_min = gps_parse_int(val);
                        ph_tz_seen = 1;
                    } else if (kl == 3 && pbuf[i]=='L' && pbuf[i+1]=='A' && pbuf[i+2]=='T') ph_lat_e5 = gps_parse_e5(val);
                    else if (kl == 3 && pbuf[i]=='L' && pbuf[i+1]=='O' && pbuf[i+2]=='N') ph_lon_e5 = gps_parse_e5(val);
                    else if (kl == 3 && pbuf[i]=='A' && pbuf[i+1]=='L' && pbuf[i+2]=='T') ph_alt_m = gps_parse_int(val);
                }
            }
        }
    }
    if (!has_esp_file && !has_phone_file) return 0;

    if (ph_tz_seen && ph_tz_min >= -720 && ph_tz_min <= 840) {
        g_phone_tz_valid = 1;
        g_phone_tz_min = ph_tz_min;
    }
    if (ph_ep >= 1704067200u && ph_ep != g_phone_last_epoch) {
        g_phone_last_epoch = ph_ep;
        g_gps_utc_epoch = ph_ep;
        g_gps_utc_sync_ms = monotonic_ms();
    }
    /* When ESP32 doesn't hold a live hardware fix, seamlessly use phone GPS for EXIF & World Map */
    if (!ng.fix && (ph_lat_e5 != 0 || ph_lon_e5 != 0)) {
        ng.fix = 1;
        ng.lat_e5 = ph_lat_e5;
        ng.lon_e5 = ph_lon_e5;
        ng.alt_m = ph_alt_m;
    }
    /* Preserve pending sleep display briefly until ESP32 confirms SLEEP=1 */
    if (g_gps.sleep_pending > 0) {
        if (ng.sleeping) {
            ng.sleep_pending = 0;
        } else {
            ng.sleep_pending = g_gps.sleep_pending - 1;
            if (ng.sleep_pending > 0) {
                ng.sleeping = 1;
                ng.link = 0;
            }
        }
    }
    if (ng.sleeping && !g_gps.sleeping) g_esp_sleep_toast = 1;
    if (!ng.sleeping && ng.link) g_esp_sleep_toast = 0;

    /* Anchor monotonic satellite clock whenever a fresh UTC second arrives (keeps ticking during 4-min GPS standby!) */
    uint32_t raw_ep = gps_parse_utc_epoch(ng.utc_date, ng.utc_time);
    if (raw_ep >= 1704067200u && raw_ep != g_gps_last_raw_epoch) {
        g_gps_last_raw_epoch = raw_ep;
        g_gps_utc_epoch = raw_ep;
        g_gps_utc_sync_ms = monotonic_ms();
    }
    if (ng.fix && (ng.lat_e5 != 0 || ng.lon_e5 != 0)) {
        g_gps_last_lat_e5 = ng.lat_e5;
        g_gps_last_lon_e5 = ng.lon_e5;
    }
    if (seen_up && (!g_esp_up_valid || ng.esp_up_sec != g_esp_up_raw || ng.sleeping != g_gps.sleeping)) {
        g_esp_up_raw = ng.esp_up_sec;
        g_esp_up_base = ng.esp_up_sec;
        g_esp_slp_base = ng.esp_slp_sec;
        g_esp_up_sync_ms = monotonic_ms();
        g_esp_up_valid = 1;
    }

    int state_chg = (ng.link != g_gps.link || ng.sleeping != g_gps.sleeping ||
                     ng.fix != g_gps.fix || ng.lat_e5 != g_gps.lat_e5 || ng.lon_e5 != g_gps.lon_e5 ||
                     ng.sats != g_gps.sats || ng.vis_sats != g_gps.vis_sats ||
                     ng.gps_used != g_gps.gps_used || ng.bd_used != g_gps.bd_used ||
                     ng.gps_sig != g_gps.gps_sig || ng.bd_sig != g_gps.bd_sig ||
                     ng.gps_vis != g_gps.gps_vis || ng.bd_vis != g_gps.bd_vis ||
                     ng.alt_m != g_gps.alt_m || (!ng.fix && ng.rx_cnt != g_gps.rx_cnt));
    int up_chg = (ng.esp_up_sec != g_gps.esp_up_sec || ng.esp_slp_sec != g_gps.esp_slp_sec);
    g_gps = ng;
    return (state_chg ? 1 : 0) | (up_chg ? 2 : 0);
#endif
}

static int gps_link_state(void) {
    if (g_gps.sleeping) return 3; /* ESP32 Light Sleep */
    if (g_gps.fix) return 2;      /* Valid GPS/BeiDou fix */
    if (g_gps.link || g_gps.rx_cnt > 0) return 1; /* ESP32 connected / searching */
    return 0;                     /* Offline */
}

static void draw_gps_on_icon(int cx, int cy, uint32_t col) {
    /* Crisp lit Leica GPS location pin (no slash) when satellite fix is active */
    stroke_circle(cx, cy - 3, 6, 2, col);
    draw_line_aa(cx - 5, cy + 1, cx, cy + 10, 18, col);
    draw_line_aa(cx + 5, cy + 1, cx, cy + 10, 18, col);
    fill_circle(cx, cy - 3, 2, C_GREEN);
}

static void draw_esp_sleep_toast(void) {
    if (!g_esp_sleep_toast) return;
    fill_round_rect(128, 412, 544, 50, 10, 0xFF12161Du, C_AMBER, 2);
    fill_circle(154, 437, 5, C_AMBER);
    draw_text_center_v(412, 437, "ESP32 SLEEPING  -  TURN DIAL TO WAKE", 2, C_WHITE);
}

/* Partial-update helper: redraw ONLY the top-right ESP32 uptime pill inside the GPS map canvas */
static void draw_gps_uptime_pill(void) {
    uint32_t live_up = gps_live_esp_uptime_sec();
    if (g_esp_up_valid || live_up > 0u) {
        char up_hms[24], up_pill[32];
        gps_fmt_hms(live_up, up_hms, sizeof(up_hms));
        str_copy(up_pill, "ESP ", sizeof(up_pill));
        str_cat(up_pill, up_hms, sizeof(up_pill));
        int uw = text_width(up_pill, 1) + 20;
        if (uw < 112) uw = 112;
        int ux = 40 + WMAP_W - 13 - uw;
        fill_round_rect(ux, 72, uw, 24, 6, 0xFF10151Cu, g_gps.sleeping ? C_AMBER : 0xFF2D3844u, 1);
        draw_text_center_v(ux + (uw >> 1), 84, up_pill, 1, g_gps.sleeping ? C_AMBER : C_GRAY);
    }
}

static void render_gps_screen(const CamState *st) {
    wmap_ensure_decoded();
    fill_rect(0, 0, LW, LH, C_BLACK);
    draw_top_header(st, "GPS LOCATION", 1);

    /* Top-bar [ SEARCH ] button (x=404..528, y=6..42) to trigger ATGM336H GPS+BDS search */
    uint32_t sb_bg   = g_gps.search_pulse ? C_SLATE : C_TILE_BG;
    uint32_t sb_edge = g_gps.search_pulse ? C_GREEN : (g_gps.sleeping ? C_DIM : C_SLATE_EDGE);
    uint32_t sb_fg   = g_gps.search_pulse ? C_GREEN : (g_gps.sleeping ? C_DIM : C_WHITE);
    fill_round_rect(404, 6, 124, 36, 8, sb_bg, sb_edge, 1);
    draw_text_center_v(466, 24, g_gps.search_pulse ? "SEARCHING" : "SEARCH", 2, sb_fg);

    /* Top-bar compact fix status badge (right-aligned cleanly left of 100% battery) */
    char badge[24], nb[12];
    if (g_gps.sleeping) {
        draw_text_right(638, 19, "SLEEPING", 1, C_AMBER);
    } else if (g_gps.fix) {
        str_copy(badge, "FIX ", sizeof(badge));
        int_to_str(g_gps.sats, nb);
        str_cat(badge, nb, sizeof(badge));
        str_cat(badge, " SAT", sizeof(badge));
        draw_text_right(638, 19, badge, 1, C_GREEN);
    } else if (g_gps.link || g_gps.rx_cnt > 0) {
        str_copy(badge, "SEARCH ", sizeof(badge));
        int_to_str(g_gps.vis_sats, nb);
        str_cat(badge, nb, sizeof(badge));
        draw_text_right(638, 19, badge, 1, C_GRAY);
    } else {
        draw_text_right(638, 19, "OFFLINE", 1, C_DIM);
    }

    /* 1. Main Cold Leica Map Card (x=31..769, y=60..346, 738x286) */
    fill_round_rect(31, 60, 738, 286, 12, 0xFF0C0F14u, 0xFF232A33u, 1);

    const int MX0 = 40, MY0 = 68;
    const uint32_t C_GRID       = 0xFF131921u;
    const uint32_t C_EQUATOR    = 0xFF1D2530u;
    const uint32_t C_LAND       = 0xFF283440u;
    const uint32_t C_COAST      = 0xFF4B5F71u;
    const uint32_t C_NEIGH_LAND = 0xFF171D26u;
    const uint32_t C_NEIGH_EDGE = 0xFF313E4Cu;
    const uint32_t C_NEIGH_ADM1 = 0xFF212A35u;
    const uint32_t C_ACT_LAND   = 0xFF293542u;
    const uint32_t C_ACT_ADM1   = 0xFF62788Eu;
    const uint32_t C_ACT_EDGE   = 0xFF8AA1B8u;

    int has_coord = (g_gps.fix || (g_gps.sleeping && (g_gps.lat_e5 != 0 || g_gps.lon_e5 != 0)));
    int active_cid = -1, active_pi = -1;
    int32_t lon_c2 = atlas_sdiv(g_gps.lon_e5, 1000);
    int32_t lat_c2 = atlas_sdiv(g_gps.lat_e5, 1000);
    if (has_coord) {
        active_cid = atlas_find_country(lon_c2, lat_c2, &active_pi);
    }
    int zoomed = (has_coord && g_gps_zoom_mode != 0 && (active_cid >= 0 || g_gps_zoom_mode == 2));
    int custom_zoom = (zoomed && g_gps_zoom_mode == 2);
    int pack_mask = 0;

    int32_t vlon0_e5 = -18000000, vlon1_e5 = 18000000;
    int32_t vlat0_e5 = WMAP_LAT_MIN * 100000, vlat1_e5 = WMAP_LAT_MAX * 100000;
    int32_t vlon_span_e5 = 36000000, vlat_span_e5 = (WMAP_LAT_MAX - WMAP_LAT_MIN) * 100000;

    if (zoomed) {
        int32_t cx_e5 = g_gps.lon_e5 + (custom_zoom ? g_gps_pan_lon_e5 : 0);
        int32_t cy_e5 = g_gps.lat_e5 + (custom_zoom ? g_gps_pan_lat_e5 : 0);
        if (cy_e5 > 8200000) cy_e5 = 8200000;
        if (cy_e5 < -7800000) cy_e5 = -7800000;
        int32_t w_e5 = 1000, h_e5 = g_gps_span_e5;

        if (!custom_zoom && active_cid >= 0 && active_pi >= 0) {
            /* Compute smart country bbox: iteratively merge nearby polygons of same country within 4.5 deg */
            const AtlasCountry *ac = &ATLAS_COUNTRIES[active_cid];
            const AtlasShape *p0 = &ATLAS_POLYS[active_pi];
            int32_t bx0 = p0->min_lon, bx1 = p0->max_lon, by0 = p0->min_lat, by1 = p0->max_lat;
            for (int pass = 0; pass < 3; pass++) {
                for (int k = 0; k < (int)ac->poly_count; k++) {
                    const AtlasShape *ps = &ATLAS_POLYS[ac->poly_start + k];
                    if (ps->max_lon >= bx0 - 450 && ps->min_lon <= bx1 + 450 &&
                        ps->max_lat >= by0 - 450 && ps->min_lat <= by1 + 450) {
                        if (ps->min_lon < bx0) bx0 = ps->min_lon;
                        if (ps->max_lon > bx1) bx1 = ps->max_lon;
                        if (ps->min_lat < by0) by0 = ps->min_lat;
                        if (ps->max_lat > by1) by1 = ps->max_lat;
                    }
                }
            }
            if (bx1 - bx0 > 6800) { bx0 = lon_c2 - 3400; bx1 = lon_c2 + 3400; }
            if (by1 - by0 > 4600) { by0 = lat_c2 - 2300; by1 = lat_c2 + 2300; }

            cx_e5 = ((bx0 + bx1) >> 1) * 1000;
            cy_e5 = ((by0 + by1) >> 1) * 1000;
            int32_t w_c2 = bx1 - bx0;
            int32_t h_c2 = by1 - by0;
            if (w_c2 < 600) w_c2 = 600;
            if (h_c2 < 400) h_c2 = 400;
            w_c2 += (w_c2 * 16) / 100;
            h_c2 += (h_c2 * 16) / 100;
            w_e5 = w_c2 * 1000;
            h_e5 = h_c2 * 1000;
        }

        /* Enforce true geographic proportion using cos(center_lat) inside 720x270 viewport (zero FPU, overflow-safe) */
        int clat_deg = (int)udiv32((uint32_t)(cy_e5 < 0 ? -cy_e5 : cy_e5), 100000u, NULL);
        if (clat_deg > 85) clat_deg = 85;
        int32_t cos_q10 = (int32_t)ATLAS_COS_Q10[clat_deg];
        /* req_w = h_e5 * (720/270) * (1024/cos_q10) = (h_e5 * 2731) / cos_q10; scale cleanly when h_e5 is large */
        int32_t req_w;
        if (h_e5 > 500000) {
            req_w = atlas_sdiv((h_e5 >> 4) * (WMAP_W * 1024 / WMAP_H), cos_q10) << 4;
        } else {
            req_w = atlas_sdiv(h_e5 * (WMAP_W * 1024 / WMAP_H), cos_q10);
        }
        if (custom_zoom || w_e5 < req_w) {
            w_e5 = req_w;
        } else {
            if (w_e5 > 500000) {
                h_e5 = atlas_sdiv((w_e5 >> 4) * cos_q10, WMAP_W * 1024 / WMAP_H) << 4;
            } else {
                h_e5 = atlas_sdiv(w_e5 * cos_q10, WMAP_W * 1024 / WMAP_H);
            }
        }
        vlon0_e5 = cx_e5 - (w_e5 >> 1);
        vlon1_e5 = cx_e5 + (w_e5 >> 1);
        vlat0_e5 = cy_e5 - (h_e5 >> 1);
        vlat1_e5 = cy_e5 + (h_e5 >> 1);
        if (vlat1_e5 > 8500000) { int32_t d = vlat1_e5 - 8500000; vlat1_e5 -= d; vlat0_e5 -= d; }
        if (vlat0_e5 < -8000000) { int32_t d = -8000000 - vlat0_e5; vlat0_e5 += d; vlat1_e5 += d; }

        vlon_span_e5 = (vlon1_e5 > vlon0_e5) ? (vlon1_e5 - vlon0_e5) : 100;
        vlat_span_e5 = (vlat1_e5 > vlat0_e5) ? (vlat1_e5 - vlat0_e5) : 100;
        g_gps_cur_vlat_e5 = vlat_span_e5;
        g_gps_cur_vlon_e5 = vlon_span_e5;

        int32_t vlon0_c2 = atlas_sdiv(vlon0_e5, 1000) - 2;
        int32_t vlon1_c2 = atlas_sdiv(vlon1_e5, 1000) + 2;
        int32_t vlat0_c2 = atlas_sdiv(vlat0_e5, 1000) - 2;
        int32_t vlat1_c2 = atlas_sdiv(vlat1_e5, 1000) + 2;

        /* 1a. Auto-spaced lat/lon graticule */
        int32_t gstep_e5 = (vlat_span_e5 <= 4000) ? 1000 :
                           ((vlat_span_e5 <= 20000) ? 5000 :
                           ((vlat_span_e5 <= 120000) ? 25000 :
                           ((vlat_span_e5 <= 700000) ? 200000 :
                           ((vlat_span_e5 <= 2200000) ? 500000 : 1000000))));
        int gshift = (vlon_span_e5 > 2000000 || vlat_span_e5 > 2000000) ? 4 : 0;
        int32_t vlon_gs = vlon_span_e5 >> gshift; if (vlon_gs < 1) vlon_gs = 1;
        int32_t vlat_gs = vlat_span_e5 >> gshift; if (vlat_gs < 1) vlat_gs = 1;

        int32_t glat = atlas_sdiv(vlat0_e5, gstep_e5) * gstep_e5;
        for (; glat <= vlat1_e5; glat += gstep_e5) {
            if (glat < vlat0_e5) continue;
            int gy = MY0 + (int)atlas_sdiv(((vlat1_e5 - glat) >> gshift) * (WMAP_H - 1), vlat_gs);
            if (gy >= MY0 && gy < MY0 + WMAP_H) fill_rect(MX0, gy, WMAP_W, 1, glat == 0 ? C_EQUATOR : C_GRID);
        }
        int32_t glon = atlas_sdiv(vlon0_e5, gstep_e5) * gstep_e5;
        for (; glon <= vlon1_e5; glon += gstep_e5) {
            if (glon < vlon0_e5) continue;
            int gx = MX0 + (int)atlas_sdiv(((glon - vlon0_e5) >> gshift) * (WMAP_W - 1), vlon_gs);
            if (gx >= MX0 && gx < MX0 + WMAP_W) fill_rect(gx, MY0, 1, WMAP_H, glon == 0 ? C_EQUATOR : C_GRID);
        }

        /* 1b. Land polygon fill (at tight street zoom inside active country, fill slate smoothly so coarse 50m coastline doesn't notch streets) */
        int street_clean_bg = (vlat_span_e5 < 25000 && active_cid >= 0);
        if (street_clean_bg) {
            fill_rect(MX0, MY0, WMAP_W, WMAP_H, 0xFF1A222Bu);
            /* Re-draw subtle street graticule over dark slate */
            for (glat = atlas_sdiv(vlat0_e5, gstep_e5) * gstep_e5; glat <= vlat1_e5; glat += gstep_e5) {
                if (glat < vlat0_e5) continue;
                int gy = MY0 + (int)atlas_sdiv(((vlat1_e5 - glat) >> gshift) * (WMAP_H - 1), vlat_gs);
                if (gy >= MY0 && gy < MY0 + WMAP_H) fill_rect(MX0, gy, WMAP_W, 1, 0xFF1F2833u);
            }
            for (glon = atlas_sdiv(vlon0_e5, gstep_e5) * gstep_e5; glon <= vlon1_e5; glon += gstep_e5) {
                if (glon < vlon0_e5) continue;
                int gx = MX0 + (int)atlas_sdiv(((glon - vlon0_e5) >> gshift) * (WMAP_W - 1), vlon_gs);
                if (gx >= MX0 && gx < MX0 + WMAP_W) fill_rect(gx, MY0, 1, WMAP_H, 0xFF1F2833u);
            }
        } else {
            for (int pass = 0; pass < 2; pass++) {
                for (int i = 0; i < ATLAS_POLY_COUNT; i++) {
                    const AtlasShape *sh = &ATLAS_POLYS[i];
                    int is_act = ((int)sh->country_id == active_cid);
                    if (is_act != pass) continue;
                    if (sh->max_lon < vlon0_c2 || sh->min_lon > vlon1_c2 || sh->max_lat < vlat0_c2 || sh->min_lat > vlat1_c2) continue;
                    int n = atlas_decode_shape(sh, g_atlas_vx, g_atlas_vy, 1200);
                    if (n < 3) continue;
                    atlas_project_pts_e5(g_atlas_vx, g_atlas_vy, n, vlon0_e5, vlon_span_e5, vlat1_e5, vlat_span_e5,
                                         MX0, MY0, WMAP_W, WMAP_H, g_atlas_sx, g_atlas_sy);
                    atlas_fill_poly_clip(g_atlas_sx, g_atlas_sy, n, MX0, MY0, WMAP_W, WMAP_H,
                                         is_act ? C_ACT_LAND : C_NEIGH_LAND);
                }
            }
        }

        /* 1b+. Stream SD-card Offline Vector Tile Packs (/mnt/mmc/MAPS .m11m: global highways/water + street-level OSM!) */
        pack_mask = m11_render_map_packs(vlon0_e5, vlon1_e5, vlat0_e5, vlat1_e5, MX0, MY0, WMAP_W, WMAP_H);

        /* Fallback to built-in China 10m layers if SD card has no /MAPS .m11m packs installed yet */
        if (pack_mask == 0 && active_cid == ATLAS_CHN_CID &&
            vlon1_c2 >= 7300 && vlon0_c2 <= 13550 && vlat1_c2 >= 1800 && vlat0_c2 <= 5400) {
            for (int i = 0; i < ATLAS_CHN_LAKE_COUNT; i++) {
                const AtlasShape *sh = &ATLAS_CHN_LAKES[i];
                if (sh->max_lon < vlon0_c2 || sh->min_lon > vlon1_c2 || sh->max_lat < vlat0_c2 || sh->min_lat > vlat1_c2) continue;
                int n = atlas_decode_shape(sh, g_atlas_vx, g_atlas_vy, 1200);
                if (n < 3) continue;
                atlas_project_pts_e5(g_atlas_vx, g_atlas_vy, n, vlon0_e5, vlon_span_e5, vlat1_e5, vlat_span_e5,
                                     MX0, MY0, WMAP_W, WMAP_H, g_atlas_sx, g_atlas_sy);
                atlas_fill_poly_clip(g_atlas_sx, g_atlas_sy, n, MX0, MY0, WMAP_W, WMAP_H, 0xFF15344Cu);
            }
            for (int tier = 0; tier < 2; tier++) {
                uint32_t rcol = tier ? 0xFF3A82B5u : 0xFF245274u;
                for (int i = 0; i < ATLAS_CHN_RIVER_COUNT; i++) {
                    const AtlasShape *sh = &ATLAS_CHN_RIVERS[i];
                    if ((int)sh->country_id != tier) continue;
                    if (sh->max_lon < vlon0_c2 || sh->min_lon > vlon1_c2 || sh->max_lat < vlat0_c2 || sh->min_lat > vlat1_c2) continue;
                    int n = atlas_decode_shape(sh, g_atlas_vx, g_atlas_vy, 1200);
                    if (n < 2) continue;
                    atlas_project_pts_e5(g_atlas_vx, g_atlas_vy, n, vlon0_e5, vlon_span_e5, vlat1_e5, vlat_span_e5,
                                         MX0, MY0, WMAP_W, WMAP_H, g_atlas_sx, g_atlas_sy);
                    for (int k = 0; k + 1 < n; k++) {
                        atlas_draw_line_clip(g_atlas_sx[k], g_atlas_sy[k], g_atlas_sx[k + 1], g_atlas_sy[k + 1],
                                             MX0, MY0, MX0 + WMAP_W - 1, MY0 + WMAP_H - 1, rcol);
                    }
                }
            }
            for (int tier = 0; tier < 2; tier++) {
                uint32_t hcol = tier ? 0xFF8A724Bu : 0xFF4D4233u;
                for (int i = 0; i < ATLAS_CHN_ROAD_COUNT; i++) {
                    const AtlasShape *sh = &ATLAS_CHN_ROADS[i];
                    if ((int)sh->country_id != tier) continue;
                    if (sh->max_lon < vlon0_c2 || sh->min_lon > vlon1_c2 || sh->max_lat < vlat0_c2 || sh->min_lat > vlat1_c2) continue;
                    int n = atlas_decode_shape(sh, g_atlas_vx, g_atlas_vy, 1200);
                    if (n < 2) continue;
                    atlas_project_pts_e5(g_atlas_vx, g_atlas_vy, n, vlon0_e5, vlon_span_e5, vlat1_e5, vlat_span_e5,
                                         MX0, MY0, WMAP_W, WMAP_H, g_atlas_sx, g_atlas_sy);
                    for (int k = 0; k + 1 < n; k++) {
                        atlas_draw_line_clip(g_atlas_sx[k], g_atlas_sy[k], g_atlas_sx[k + 1], g_atlas_sy[k + 1],
                                             MX0, MY0, MX0 + WMAP_W - 1, MY0 + WMAP_H - 1, hcol);
                    }
                }
            }
        }

        /* 1c. State / province borders & national coastlines (skipped at tight street zoom so 1.6m streets stay clean) */
        if (!street_clean_bg) {
            for (int pass = 0; pass < 2; pass++) {
                for (int i = 0; i < ATLAS_ADM1_COUNT; i++) {
                    const AtlasShape *sh = &ATLAS_ADM1[i];
                    int is_act = ((int)sh->country_id == active_cid);
                    if (is_act != pass) continue;
                    if (sh->max_lon < vlon0_c2 || sh->min_lon > vlon1_c2 || sh->max_lat < vlat0_c2 || sh->min_lat > vlat1_c2) continue;
                    int n = atlas_decode_shape(sh, g_atlas_vx, g_atlas_vy, 1200);
                    if (n < 2) continue;
                    atlas_project_pts_e5(g_atlas_vx, g_atlas_vy, n, vlon0_e5, vlon_span_e5, vlat1_e5, vlat_span_e5,
                                         MX0, MY0, WMAP_W, WMAP_H, g_atlas_sx, g_atlas_sy);
                    uint32_t col = is_act ? C_ACT_ADM1 : C_NEIGH_ADM1;
                    for (int k = 0; k + 1 < n; k++) {
                        atlas_draw_line_clip(g_atlas_sx[k], g_atlas_sy[k], g_atlas_sx[k + 1], g_atlas_sy[k + 1],
                                             MX0, MY0, MX0 + WMAP_W - 1, MY0 + WMAP_H - 1, col);
                    }
                }
            }
            for (int pass = 0; pass < 2; pass++) {
                for (int i = 0; i < ATLAS_POLY_COUNT; i++) {
                    const AtlasShape *sh = &ATLAS_POLYS[i];
                    int is_act = ((int)sh->country_id == active_cid);
                    if (is_act != pass) continue;
                    if (sh->max_lon < vlon0_c2 || sh->min_lon > vlon1_c2 || sh->max_lat < vlat0_c2 || sh->min_lat > vlat1_c2) continue;
                    int n = atlas_decode_shape(sh, g_atlas_vx, g_atlas_vy, 1200);
                    if (n < 3) continue;
                    atlas_project_pts_e5(g_atlas_vx, g_atlas_vy, n, vlon0_e5, vlon_span_e5, vlat1_e5, vlat_span_e5,
                                         MX0, MY0, WMAP_W, WMAP_H, g_atlas_sx, g_atlas_sy);
                    uint32_t col = is_act ? C_ACT_EDGE : C_NEIGH_EDGE;
                    for (int k = 0; k < n; k++) {
                        int kn = (k + 1 < n) ? (k + 1) : 0;
                        atlas_draw_line_clip(g_atlas_sx[k], g_atlas_sy[k], g_atlas_sx[kn], g_atlas_sy[kn],
                                             MX0, MY0, MX0 + WMAP_W - 1, MY0 + WMAP_H - 1, col);
                    }
                }
            }
        }
    } else {
        /* World Map Overview (when searching or toggled to WORLD) */
        static const int g_lats[4] = { 60, 30, 0, -30 };
        for (int i = 0; i < 4; i++) {
            int gy = MY0 + ((WMAP_LAT_MAX - g_lats[i]) * (WMAP_H - 1)) / (WMAP_LAT_MAX - WMAP_LAT_MIN);
            fill_rect(MX0, gy, WMAP_W, 1, g_lats[i] == 0 ? C_EQUATOR : C_GRID);
        }
        static const int g_lons[5] = { -120, -60, 0, 60, 120 };
        for (int i = 0; i < 5; i++) {
            int gx = MX0 + ((g_lons[i] + 180) * (WMAP_W - 1)) / 360;
            fill_rect(gx, MY0, 1, WMAP_H, g_lons[i] == 0 ? C_EQUATOR : C_GRID);
        }
        for (int y = 0; y < WMAP_H; y++) {
            uint32_t *drow = &canvas[MY0 + y][MX0];
            for (int x = 0; x < WMAP_W; x++) {
                if (!wmap_is_land(x, y)) continue;
                int edge = (!wmap_is_land(x - 1, y) || !wmap_is_land(x + 1, y) ||
                            !wmap_is_land(x, y - 1) || !wmap_is_land(x, y + 1));
                drow[x] = edge ? C_COAST : C_LAND;
            }
        }
    }

    /* Constellation & Country HUD pill inside top-left of map */
    char sat_hud[64];
    int g_act = g_gps.fix ? g_gps.gps_used : g_gps.gps_sig;
    int b_act = g_gps.fix ? g_gps.bd_used  : g_gps.bd_sig;
    sat_hud[0] = 0;
    if (zoomed && active_cid >= 0) {
        str_copy(sat_hud, ATLAS_COUNTRIES[active_cid].name, sizeof(sat_hud));
        if (pack_mask & 2) str_cat(sat_hud, " STREET", sizeof(sat_hud));
        str_cat(sat_hud, "  |  ", sizeof(sat_hud));
    }
    str_cat(sat_hud, "GPS ", sizeof(sat_hud));
    int_to_str(g_act, nb); str_cat(sat_hud, nb, sizeof(sat_hud));
    str_cat(sat_hud, "/", sizeof(sat_hud));
    int_to_str(g_gps.gps_vis, nb); str_cat(sat_hud, nb, sizeof(sat_hud));
    str_cat(sat_hud, "  BDS ", sizeof(sat_hud));
    int_to_str(b_act, nb); str_cat(sat_hud, nb, sizeof(sat_hud));
    str_cat(sat_hud, "/", sizeof(sat_hud));
    int_to_str(g_gps.bd_vis, nb); str_cat(sat_hud, nb, sizeof(sat_hud));
    int hud_w = text_width(sat_hud, 1) + 26;
    fill_round_rect(44, 72, hud_w, 24, 6, 0xFF10151Cu, 0xFF2D3844u, 1);
    fill_circle(55, 84, 3, g_gps.fix && !g_gps.sleeping ? C_GREEN : (g_gps.sleeping ? C_AMBER : ((g_act + b_act) > 0 ? C_WHITE : C_DIM)));
    draw_text_center_v(44 + ((hud_w + 10) >> 1), 84, sat_hud, 1, g_gps.fix && !g_gps.sleeping ? C_WHITE : C_GRAY);

    /* Symmetric top-right ESP32 uptime pill inside map canvas */
    draw_gps_uptime_pill();

    /* Bottom-left Leica metric scale bar when zoomed */
    if (zoomed) {
        m11_draw_scale_bar(44, MY0 + WMAP_H - 32, vlat_span_e5, WMAP_H);
    }

    /* Bottom-right interactive zoom controls when fixed: [ ◎ ] [ - ] [ + ] [ STREET / COUNTRY / WORLD ] */
    if (has_coord) {
        int zy = MY0 + WMAP_H - 32;
        const char *zlbl = (g_gps_zoom_mode == 0) ? "COUNTRY" : ((g_gps_zoom_mode == 1) ? "STREET" : "WORLD");
        int zw = 78;
        int zx = MX0 + WMAP_W - 10 - zw; /* 672..750 */
        fill_round_rect(zx, zy, zw, 26, 6, 0xFF10151Cu, 0xFF3E4C5Au, 1);
        draw_text_center_v(zx + (zw >> 1), zy + 13, zlbl, 1, C_WHITE);

        /* [ + ] zoom in (632..666) */
        int can_in = !(g_gps_zoom_mode == 2 && g_gps_span_e5 <= 500);
        fill_round_rect(632, zy, 34, 26, 6, 0xFF10151Cu, can_in ? 0xFF3E4C5Au : 0xFF222A33u, 1);
        draw_text_center_v(649, zy + 13, "+", 2, can_in ? C_WHITE : C_DIM);

        /* [ - ] zoom out (592..626) */
        int can_out = (g_gps_zoom_mode != 0);
        fill_round_rect(592, zy, 34, 26, 6, 0xFF10151Cu, can_out ? 0xFF3E4C5Au : 0xFF222A33u, 1);
        draw_text_center_v(609, zy + 13, "-", 2, can_out ? C_WHITE : C_DIM);

        /* [ ◎ ] recenter when panned away from GPS fix (552..586) */
        if (custom_zoom && (g_gps_pan_lon_e5 != 0 || g_gps_pan_lat_e5 != 0)) {
            fill_round_rect(552, zy, 34, 26, 6, 0xFF10151Cu, C_AMBER, 1);
            stroke_circle(569, zy + 13, 6, 1, C_WHITE);
            fill_circle(569, zy + 13, 2, C_RED);
        }
    }

    /* Plot live GPS/BeiDou position marker at exact 1e-5 deg precision! */
    if (has_coord) {
        int px = MX0 + (WMAP_W >> 1), py = MY0 + (WMAP_H >> 1);
        int pin_visible = 1;
        if (zoomed) {
            int pshift = (vlon_span_e5 > 2000000 || vlat_span_e5 > 2000000) ? 4 : 0;
            int32_t vlon_ps = vlon_span_e5 >> pshift; if (vlon_ps < 1) vlon_ps = 1;
            int32_t vlat_ps = vlat_span_e5 >> pshift; if (vlat_ps < 1) vlat_ps = 1;
            int32_t dl = (g_gps.lon_e5 - vlon0_e5) >> pshift;
            int32_t da = (vlat1_e5 - g_gps.lat_e5) >> pshift;
            if (dl < -2500000 || dl > 2500000 || da < -2500000 || da > 2500000) {
                pin_visible = 0;
            } else {
                px = MX0 + (int)atlas_sdiv(dl * (WMAP_W - 1), vlon_ps);
                py = MY0 + (int)atlas_sdiv(da * (WMAP_H - 1), vlat_ps);
                if (px < MX0 + 4 || px > MX0 + WMAP_W - 4 || py < MY0 + 4 || py > MY0 + WMAP_H - 4) pin_visible = 0;
            }
        } else {
            int32_t lon_c = g_gps.lon_e5;
            int32_t lat_c = g_gps.lat_e5;
            if (lon_c < -18000000) lon_c = -18000000;
            if (lon_c >  18000000) lon_c =  18000000;
            if (lat_c >  WMAP_LAT_MAX * 100000) lat_c = WMAP_LAT_MAX * 100000;
            if (lat_c <  WMAP_LAT_MIN * 100000) lat_c = WMAP_LAT_MIN * 100000;
            int32_t lon_k = (lon_c + 18000000) / 1000;
            int32_t lat_k = (WMAP_LAT_MAX * 100000 - lat_c) / 1000;
            px = MX0 + (int)udiv32((uint32_t)lon_k * (uint32_t)(WMAP_W - 1), 36000u, NULL);
            py = MY0 + (int)udiv32((uint32_t)lat_k * (uint32_t)(WMAP_H - 1), (uint32_t)((WMAP_LAT_MAX - WMAP_LAT_MIN) * 100), NULL);
        }

        if (pin_visible) {
            fill_rect(MX0, py, WMAP_W, 1, 0xFF324252u);
            fill_rect(px, MY0, 1, WMAP_H, 0xFF324252u);

        stroke_circle(px, py, 16, 1, C_SLATE_EDGE);
        fill_circle(px, py, 7, 0xFF0C0F14u);
        stroke_circle(px, py, 7, 2, g_gps.sleeping ? C_AMBER : C_WHITE);
        fill_circle(px, py, 4, g_gps.sleeping ? C_AMBER : C_RED);

        if (!g_gps.sleeping) {
            char tag[32], tlat[16], tlon[16];
            gps_fmt_coord(g_gps.lat_e5, 'N', 'S', tlat, sizeof(tlat));
            gps_fmt_coord(g_gps.lon_e5, 'E', 'W', tlon, sizeof(tlon));
            str_copy(tag, tlat, sizeof(tag));
            str_cat(tag, "  ", sizeof(tag));
            str_cat(tag, tlon, sizeof(tag));
            int tw = text_width(tag, 1) + 20;
            int tx = (px + 22 + tw <= MX0 + WMAP_W - 6) ? (px + 22) : (px - 22 - tw);
            int ty = (py - 12 >= MY0 + 34 && py + 12 <= MY0 + WMAP_H - 36) ? (py - 12) :
                     ((py < MY0 + 50) ? (py + 18) : (py - 36));
            fill_round_rect(tx, ty, tw, 24, 6, 0xFF10151Cu, 0xFF3E4C5Au, 1);
            draw_text_center_v(tx + (tw >> 1), ty + 12, tag, 1, C_WHITE);
        }
        }
    }

    if (g_gps.sleeping) {
        fill_round_rect(186, 174, 428, 62, 10, 0xFF10151Cu, C_AMBER, 2);
        draw_text_center(400, 188, "ESP32 SLEEPING", 2, C_AMBER);
        draw_text_center(400, 216, "TURN 8421 SHUTTER DIAL TO WAKE GPS", 1, C_WHITE);
    } else if (!g_gps.fix) {
        fill_round_rect(184, 174, 432, 62, 10, 0xFF10151Cu, 0xFF303A46u, 1);
        draw_text_center(400, 188,
            (g_gps.link || g_gps.rx_cnt > 0) ? "SEARCHING GPS + BEIDOU" : "WAITING FOR ESP32 GPS",
            2, C_WHITE);
        char sub[64];
        if (g_gps.link || g_gps.rx_cnt > 0) {
            str_copy(sub, "SIG G:", sizeof(sub));
            int_to_str(g_gps.gps_sig, nb); str_cat(sub, nb, sizeof(sub));
            str_cat(sub, "/", sizeof(sub));
            int_to_str(g_gps.gps_vis, nb); str_cat(sub, nb, sizeof(sub));
            str_cat(sub, " B:", sizeof(sub));
            int_to_str(g_gps.bd_sig, nb); str_cat(sub, nb, sizeof(sub));
            str_cat(sub, "/", sizeof(sub));
            int_to_str(g_gps.bd_vis, nb); str_cat(sub, nb, sizeof(sub));
            if (g_gps.gps_sig + g_gps.bd_sig < 4) {
                str_cat(sub, "  (NEED SKY)", sizeof(sub));
            } else {
                str_cat(sub, "  RX ", sizeof(sub));
                int_to_str((int)(g_gps.rx_cnt > 99999u ? 99999u : g_gps.rx_cnt), nb);
                str_cat(sub, nb, sizeof(sub));
            }
        } else {
            str_copy(sub, "CONNECT ESP32 TO NX2000-ESP32 WI-FI", sizeof(sub));
        }
        draw_text_center(400, 216, sub, 1, C_GRAY);
    }

    /* 2. Bottom 4-Tile Cold Monochrome Telemetry Strip (x=31..769, y=358..456) */
    char v_lat[20], v_lon[20], v_alt[20], v_sat[24];
    if (has_coord) {
        gps_fmt_coord(g_gps.lat_e5, 'N', 'S', v_lat, sizeof(v_lat));
        gps_fmt_coord(g_gps.lon_e5, 'E', 'W', v_lon, sizeof(v_lon));
        int_to_str(g_gps.alt_m, nb);
        str_copy(v_alt, nb, sizeof(v_alt));
        str_cat(v_alt, " m", sizeof(v_alt));
    } else {
        str_copy(v_lat, "--", sizeof(v_lat));
        str_copy(v_lon, "--", sizeof(v_lon));
        str_copy(v_alt, "--", sizeof(v_alt));
    }
    if (g_gps.sleeping) {
        str_copy(v_sat, "SLEEP", sizeof(v_sat));
    } else if (g_gps.fix) {
        str_copy(v_sat, "G:", sizeof(v_sat));
        int_to_str(g_gps.gps_used, nb); str_cat(v_sat, nb, sizeof(v_sat));
        str_cat(v_sat, "  B:", sizeof(v_sat));
        int_to_str(g_gps.bd_used, nb); str_cat(v_sat, nb, sizeof(v_sat));
    } else {
        str_copy(v_sat, "G:", sizeof(v_sat));
        int_to_str(g_gps.gps_sig, nb); str_cat(v_sat, nb, sizeof(v_sat));
        str_cat(v_sat, "  B:", sizeof(v_sat));
        int_to_str(g_gps.bd_sig, nb); str_cat(v_sat, nb, sizeof(v_sat));
    }

    const char *titles[4] = { "LATITUDE", "LONGITUDE", "ALTITUDE",
                              g_gps.sleeping ? "ESP32" : (g_gps.utc_time[0] ? g_gps.utc_time : "GPS / BDS") };
    const char *vals[4]   = { v_lat, v_lon, v_alt, v_sat };
    for (int i = 0; i < 4; i++) {
        int tx = 31 + i * 187;
        int tw = 177;
        uint32_t ec = (i == 3 && g_gps.sleeping) ? C_AMBER : C_TILE_EDGE;
        fill_round_rect(tx, 358, tw, 98, 10, C_TILE_BG, ec, 1);
        draw_text_center(tx + (tw >> 1), 378, titles[i], 1, C_DIM);
        uint32_t vc = C_WHITE;
        if (i == 3 && g_gps.sleeping) vc = C_AMBER;
        else if (i == 3 && g_gps.fix) vc = C_GREEN;
        draw_text_center_v(tx + (tw >> 1), 422, vals[i], 2, vc);
    }
}

#endif /* LEICA_GPS_H */
