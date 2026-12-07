/*
 * Leica M11-P Offline Streaming Vector Tile Map Engine (.m11m v1)
 *
 * Streams multi-zoom vector tiles directly from /mnt/mmc/MAPS (.m11m packs on ExFAT/FAT32 SD card)
 * using 64-bit SYS__LLSEEK + binary-searched sorted tile index + 4-slot LRU cache + streaming fallback.
 * Pure integer math (zero FPU, zero 64-bit division, zero malloc) — runs on freestanding ARMv7 & macOS sim.
 */
#ifndef LEICA_MAP_TILES_H
#define LEICA_MAP_TILES_H

#ifndef HOST_PREVIEW
typedef unsigned long long m11_u64;
#ifndef SYS__LLSEEK
#define SYS__LLSEEK 140
#endif
#else
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
typedef uint64_t m11_u64;
#endif

enum {
    M11F_PARK        = 1,
    M11F_WATER_POLY  = 2,
    M11F_WATER_LINE  = 3,
    M11F_STREAM      = 4,
    M11F_RAIL        = 5,
    M11F_SERVICE     = 6,
    M11F_RESIDENTIAL = 7,
    M11F_TERTIARY    = 8,
    M11F_SECONDARY   = 9,
    M11F_PRIMARY     = 10,
    M11F_TRUNK       = 11,
    M11F_MOTORWAY    = 12
};

#define M11_MAX_PACKS   20
#define M11_CACHE_SLOTS 4
#define M11_CACHE_CAP   (192 * 1024)
#define M11_STREAM_BUF  32768

typedef struct {
    int      fd;
    uint32_t tile_count;
    m11_u64  index_off;
    int32_t  min_lon, max_lon, min_lat, max_lat;
} M11MapPack;

typedef struct {
    int      pack_idx;
    m11_u64  key;
    uint32_t size;
    uint32_t feat_count;
    uint32_t stamp;
    uint8_t  data[M11_CACHE_CAP];
} M11TileCacheSlot;

static M11MapPack       g_m11_packs[M11_MAX_PACKS];
static int              g_m11_pack_cnt = 0;
static int              g_m11_packs_scanned = 0;
static M11TileCacheSlot g_m11_tcache[M11_CACHE_SLOTS];
static uint32_t         g_m11_tcache_clk = 1u;
static uint8_t          g_m11_sbuf[M11_STREAM_BUF];
static int16_t          g_m11_px[1200];
static int16_t          g_m11_py[1200];

static inline uint16_t m11_rd_u16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static inline int16_t m11_rd_i16(const uint8_t *p) {
    return (int16_t)m11_rd_u16(p);
}

static inline uint32_t m11_rd_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline int32_t m11_rd_i32(const uint8_t *p) {
    return (int32_t)m11_rd_u32(p);
}

static inline m11_u64 m11_rd_u64(const uint8_t *p) {
    return (m11_u64)m11_rd_u32(p) | ((m11_u64)m11_rd_u32(p + 4) << 32);
}

static int m11_seek_read(int fd, m11_u64 off, void *buf, uint32_t len) {
#ifndef HOST_PREVIEW
    m11_u64 res = 0;
    long sr = sc6(SYS__LLSEEK, fd, (long)(uint32_t)(off >> 32), (long)(uint32_t)(off & 0xFFFFFFFFu), (long)&res, 0, 0);
    if (sr < 0) return -1;
    uint32_t got = 0;
    uint8_t *dst = (uint8_t *)buf;
    while (got < len) {
        long n = sc3(SYS_READ, fd, (long)(dst + got), (long)(len - got));
        if (n <= 0) return -1;
        got += (uint32_t)n;
    }
    return 0;
#else
    if (lseek(fd, (off_t)off, SEEK_SET) < 0) return -1;
    uint32_t got = 0;
    uint8_t *dst = (uint8_t *)buf;
    while (got < len) {
        ssize_t n = read(fd, dst + got, len - got);
        if (n <= 0) return -1;
        got += (uint32_t)n;
    }
    return 0;
#endif
}

static int m11_ends_m11m(const char *s) {
    int n = str_len(s);
    if (n < 5) return 0;
    const char *e = s + n - 5;
    return (e[0] == '.' &&
            (e[1] == 'm' || e[1] == 'M') &&
            e[2] == '1' && e[3] == '1' &&
            (e[4] == 'm' || e[4] == 'M'));
}

static void m11_try_open_pack(const char *fullpath) {
    if (g_m11_pack_cnt >= M11_MAX_PACKS) return;
#ifndef HOST_PREVIEW
    int fd = (int)sc3(SYS_OPEN, (long)fullpath, O_RDONLY | O_CLOEXEC, 0);
#else
    int fd = open(fullpath, O_RDONLY);
#endif
    if (fd < 0) return;
    uint8_t hdr[48];
    if (m11_seek_read(fd, 0, hdr, 48) != 0 ||
        hdr[0] != 'M' || hdr[1] != '1' || hdr[2] != '1' || hdr[3] != 'M' ||
        m11_rd_u16(hdr + 4) != 1u) {
#ifndef HOST_PREVIEW
        sc1(SYS_CLOSE, fd);
#else
        close(fd);
#endif
        return;
    }
    M11MapPack *pk = &g_m11_packs[g_m11_pack_cnt++];
    pk->fd         = fd;
    pk->tile_count = m11_rd_u32(hdr + 8);
    pk->index_off  = m11_rd_u64(hdr + 16);
    pk->min_lon    = m11_rd_i32(hdr + 24);
    pk->max_lon    = m11_rd_i32(hdr + 28);
    pk->min_lat    = m11_rd_i32(hdr + 32);
    pk->max_lat    = m11_rd_i32(hdr + 36);
}

static void m11_maps_init(void) {
    if (g_m11_packs_scanned) return;
    g_m11_packs_scanned = 1;
    for (int i = 0; i < M11_CACHE_SLOTS; i++) g_m11_tcache[i].pack_idx = -1;

#ifndef HOST_PREVIEW
    const char *dirp = "/mnt/mmc/MAPS";
    long dfd = sc3(SYS_OPEN, (long)dirp, O_RDONLY, 0);
    if (dfd < 0) return;
    uint8_t dbuf[2048];
    while (1) {
        long n = sc3(SYS_GETDENTS64, dfd, (long)dbuf, sizeof(dbuf));
        if (n <= 0) break;
        int off = 0;
        while (off < (int)n) {
            uint16_t reclen = *(uint16_t *)(dbuf + off + 16);
            if (reclen < 20) break;
            const char *name = (const char *)(dbuf + off + 19);
            if (name[0] != '.' && m11_ends_m11m(name)) {
                char full[128];
                str_copy(full, dirp, sizeof(full));
                str_cat(full, "/", sizeof(full));
                str_cat(full, name, sizeof(full));
                m11_try_open_pack(full);
            }
            off += reclen;
        }
    }
    sc1(SYS_CLOSE, dfd);
#else
    const char *dirs[2] = {
        "./sdcard_m11_b/MAPS",
        "/Volumes/no name/MAPS"
    };
    for (int di = 0; di < 2 && g_m11_pack_cnt == 0; di++) {
        DIR *dp = opendir(dirs[di]);
        if (!dp) continue;
        struct dirent *de;
        while ((de = readdir(dp)) != NULL) {
            if (de->d_name[0] != '.' && m11_ends_m11m(de->d_name)) {
                char full[256];
                str_copy(full, dirs[di], sizeof(full));
                str_cat(full, "/", sizeof(full));
                str_cat(full, de->d_name, sizeof(full));
                m11_try_open_pack(full);
            }
        }
        closedir(dp);
    }
#endif
}

/* Binary search sorted TileIndexEntry[tile_count] on disk (24 bytes/entry) */
static int m11_find_tile(const M11MapPack *pk, m11_u64 key, m11_u64 *out_off, uint32_t *out_sz, uint32_t *out_cnt) {
    if (pk->tile_count == 0u) return 0;
    uint32_t lo = 0u, hi = pk->tile_count - 1u;
    uint8_t rec[24];
    while (lo <= hi) {
        uint32_t mid = lo + ((hi - lo) >> 1);
        m11_u64 eoff = pk->index_off + (m11_u64)mid * 24u;
        if (m11_seek_read(pk->fd, eoff, rec, 24) != 0) return 0;
        m11_u64 k = m11_rd_u64(rec);
        if (k == key) {
            *out_off = m11_rd_u64(rec + 8);
            *out_sz  = m11_rd_u32(rec + 16);
            *out_cnt = m11_rd_u32(rec + 20);
            return 1;
        }
        if (k < key) {
            if (mid == 0xFFFFFFFFu) break;
            lo = mid + 1u;
        } else {
            if (mid == 0u) break;
            hi = mid - 1u;
        }
    }
    return 0;
}

static void m11_draw_thick_clip(int x0, int y0, int x1, int y1, int thick,
                                int xmin, int ymin, int xmax, int ymax, uint32_t col) {
    atlas_draw_line_clip(x0, y0, x1, y1, xmin, ymin, xmax, ymax, col);
    if (thick >= 2) {
        int adx = x1 - x0; if (adx < 0) adx = -adx;
        int ady = y1 - y0; if (ady < 0) ady = -ady;
        if (adx >= ady) {
            atlas_draw_line_clip(x0, y0 + 1, x1, y1 + 1, xmin, ymin, xmax, ymax, col);
            if (thick >= 3) atlas_draw_line_clip(x0, y0 - 1, x1, y1 - 1, xmin, ymin, xmax, ymax, col);
        } else {
            atlas_draw_line_clip(x0 + 1, y0, x1 + 1, y1, xmin, ymin, xmax, ymax, col);
            if (thick >= 3) atlas_draw_line_clip(x0 - 1, y0, x1 - 1, y1, xmin, ymin, xmax, ymax, col);
        }
    }
}

/* Style each feature kind based on current viewport latitude span (smooth Leica LOD) */
static int m11_style_feature(uint8_t kind, int lvl, int32_t vlat_span_e5, uint32_t *out_col, int *out_thick) {
    int tight = (vlat_span_e5 <= 3500);   /* <= 3.8 km tall: ultra-crisp street/alley zoom */
    int street = (vlat_span_e5 <= 10000); /* <= 11 km tall: district/neighborhood zoom */
    int city = (vlat_span_e5 <= 120000);  /* <= 130 km tall: metro/city zoom */

    switch (kind) {
        case M11F_PARK:
            if (lvl == 0) return 0;
            *out_col = tight ? 0xFF1A2A24u : 0xFF16241Fu;
            *out_thick = 1;
            return 1;
        case M11F_WATER_POLY:
            *out_col = 0xFF15364Fu;
            *out_thick = 1;
            return 1;
        case M11F_WATER_LINE:
            *out_col = tight ? 0xFF4CA8E6u : (city ? 0xFF3E8EC4u : 0xFF367BAEu);
            *out_thick = tight ? 2 : 1;
            return 1;
        case M11F_STREAM:
            if (lvl == 2 && !street) return 0;
            *out_col = tight ? 0xFF2F6E9Bu : 0xFF255476u;
            *out_thick = 1;
            return 1;
        case M11F_RAIL:
            if (!street) return 0;
            *out_col = 0xFF43505Eu;
            *out_thick = 1;
            return 1;
        case M11F_SERVICE:
            if (vlat_span_e5 > 6500) return 0; /* Only show alleys/service ways when <= 7 km tall */
            *out_col = tight ? 0xFF445261u : 0xFF34404Cu;
            *out_thick = 1;
            return 1;
        case M11F_RESIDENTIAL:
            if (vlat_span_e5 > 18000) return 0; /* Residential streets appear under 20 km tall */
            *out_col = tight ? 0xFF7B8E9Fu : (street ? 0xFF5D6E7Fu : 0xFF475563u);
            *out_thick = 1;
            return 1;
        case M11F_TERTIARY:
            if (vlat_span_e5 > 75000) return 0;
            *out_col = tight ? 0xFF9AB0C4u : (street ? 0xFF7E93A8u : 0xFF58697Au);
            *out_thick = tight ? 2 : 1;
            return 1;
        case M11F_SECONDARY:
            if (lvl == 0 && vlat_span_e5 > 1200000) return 0;
            *out_col = tight ? 0xFFB8CADCu : (street ? 0xFF9CB0C4u : (city ? 0xFF728496u : 0xFF4D4233u));
            *out_thick = street ? 2 : 1;
            return 1;
        case M11F_PRIMARY:
            *out_col = tight ? 0xFFD4E0ECu : (street ? 0xFFC0D0DFu : (city ? 0xFF99A9B8u : 0xFF6B5B42u));
            *out_thick = street ? 2 : 1;
            return 1;
        case M11F_TRUNK:
            *out_col = tight ? 0xFFD4B074u : (city ? 0xFFB89660u : 0xFF846D48u);
            *out_thick = tight ? 3 : (city ? 2 : 1);
            return 1;
        case M11F_MOTORWAY:
            *out_col = tight ? 0xFFE6BE78u : (city ? 0xFFD2AA68u : 0xFF9E8254u);
            *out_thick = tight ? 3 : (city ? 2 : 1);
            return 1;
        default:
            return 0;
    }
}

/* Render a single decoded feature record into the clipped map viewport */
static void m11_render_feature(uint8_t kind, uint8_t flags, int n_pts,
                               const uint8_t *pts_stream, int stream_len,
                               int32_t tile_lon0, int32_t tile_lat0, int32_t step_e5,
                               int lvl, int32_t vlon0, int32_t vlon_span, int32_t vlat1, int32_t vlat_span,
                               int mx0, int my0, int mw, int mh) {
    uint32_t col = 0;
    int thick = 1;
    if (!m11_style_feature(kind, lvl, vlat_span, &col, &thick)) return;
    if (n_pts < 2 || stream_len < 4) return;
    if (n_pts > 1190) n_pts = 1190;

    int shift = (vlon_span > 2000000 || vlat_span > 2000000) ? 4 : 0;
    int32_t vlon_s = (vlon_span >> shift); if (vlon_s < 1) vlon_s = 1;
    int32_t vlat_s = (vlat_span >> shift); if (vlat_s < 1) vlat_s = 1;

    int lx = (int)m11_rd_u16(pts_stream);
    int ly = (int)m11_rd_u16(pts_stream + 2);
    int off = 4;

    int32_t lon0 = tile_lon0 + ((lx * step_e5) >> 12);
    int32_t lat0 = tile_lat0 + ((ly * step_e5) >> 12);
    int32_t dl0 = (lon0 - vlon0) >> shift; if (dl0 > 2500000) dl0 = 2500000; else if (dl0 < -2500000) dl0 = -2500000;
    int32_t da0 = (vlat1 - lat0) >> shift; if (da0 > 2500000) da0 = 2500000; else if (da0 < -2500000) da0 = -2500000;
    int32_t sx0 = mx0 + atlas_sdiv(dl0 * (mw - 1), vlon_s);
    int32_t sy0 = my0 + atlas_sdiv(da0 * (mh - 1), vlat_s);
    if (sx0 < -16000) sx0 = -16000; else if (sx0 > 16000) sx0 = 16000;
    if (sy0 < -16000) sy0 = -16000; else if (sy0 > 16000) sy0 = 16000;
    g_m11_px[0] = (int16_t)sx0;
    g_m11_py[0] = (int16_t)sy0;

    int out_n = 1;
    for (int i = 1; i < n_pts && off < stream_len; i++) {
        int8_t dx8 = (int8_t)pts_stream[off++];
        if (dx8 == -128) {
            if (off + 4 > stream_len) break;
            lx += (int)m11_rd_i16(pts_stream + off);
            ly += (int)m11_rd_i16(pts_stream + off + 2);
            off += 4;
        } else {
            if (off >= stream_len) break;
            int8_t dy8 = (int8_t)pts_stream[off++];
            lx += (int)dx8;
            ly += (int)dy8;
        }
        int32_t lon = tile_lon0 + ((lx * step_e5) >> 12);
        int32_t lat = tile_lat0 + ((ly * step_e5) >> 12);
        int32_t dl = (lon - vlon0) >> shift; if (dl > 2500000) dl = 2500000; else if (dl < -2500000) dl = -2500000;
        int32_t da = (vlat1 - lat) >> shift; if (da > 2500000) da = 2500000; else if (da < -2500000) da = -2500000;
        int32_t sx = mx0 + atlas_sdiv(dl * (mw - 1), vlon_s);
        int32_t sy = my0 + atlas_sdiv(da * (mh - 1), vlat_s);
        if (sx < -16000) sx = -16000; else if (sx > 16000) sx = 16000;
        if (sy < -16000) sy = -16000; else if (sy > 16000) sy = 16000;
        if ((int16_t)sx != g_m11_px[out_n - 1] || (int16_t)sy != g_m11_py[out_n - 1]) {
            g_m11_px[out_n] = (int16_t)sx;
            g_m11_py[out_n] = (int16_t)sy;
            out_n++;
        }
    }

    int xmax = mx0 + mw - 1, ymax = my0 + mh - 1;
    if ((flags & 1u) && out_n >= 3) {
        atlas_fill_poly_clip(g_m11_px, g_m11_py, out_n, mx0, my0, mw, mh, col);
        if (kind == M11F_WATER_POLY) {
            for (int k = 0; k < out_n; k++) {
                int kn = (k + 1 < out_n) ? (k + 1) : 0;
                atlas_draw_line_clip(g_m11_px[k], g_m11_py[k], g_m11_px[kn], g_m11_py[kn],
                                     mx0, my0, xmax, ymax, 0xFF2B638Du);
            }
        }
    } else if (out_n >= 2) {
        for (int k = 0; k + 1 < out_n; k++) {
            m11_draw_thick_clip(g_m11_px[k], g_m11_py[k], g_m11_px[k + 1], g_m11_py[k + 1],
                                thick, mx0, my0, xmax, ymax, col);
        }
    }
}

/* Parse & render an in-memory tile payload buffer */
static void m11_render_tile_buf(const uint8_t *buf, uint32_t sz,
                                int32_t tile_lon0, int32_t tile_lat0, int32_t step_e5,
                                int lvl, int32_t vlon0, int32_t vlon_span, int32_t vlat1, int32_t vlat_span,
                                int mx0, int my0, int mw, int mh) {
    uint32_t p = 0u;
    while (p + 8u <= sz) {
        uint8_t kind  = buf[p];
        uint8_t flags = buf[p + 1];
        uint16_t npts = m11_rd_u16(buf + p + 2);
        uint32_t q = p + 8u; /* skip header(4) + x0,y0(4) */
        for (uint16_t i = 1u; i < npts && q < sz; i++) {
            int8_t dx = (int8_t)buf[q++];
            q += (dx == -128) ? 4u : 1u;
        }
        if (q > sz) break;
        m11_render_feature(kind, flags, (int)npts, buf + p + 4u, (int)(q - (p + 4u)),
                           tile_lon0, tile_lat0, step_e5, lvl,
                           vlon0, vlon_span, vlat1, vlat_span, mx0, my0, mw, mh);
        p = q;
    }
}

/* Streaming fallback for ultra-dense downtown tiles larger than M11_CACHE_CAP */
static void m11_render_tile_stream(int fd, m11_u64 file_off, uint32_t sz,
                                   int32_t tile_lon0, int32_t tile_lat0, int32_t step_e5,
                                   int lvl, int32_t vlon0, int32_t vlon_span, int32_t vlat1, int32_t vlat_span,
                                   int mx0, int my0, int mw, int mh) {
    uint32_t file_pos = 0u;
    uint32_t buf_len = 0u;
    uint32_t buf_pos = 0u;

    while (file_pos < sz || buf_pos < buf_len) {
        if (buf_len - buf_pos < 8192u && file_pos < sz) {
            uint32_t rem = buf_len - buf_pos;
            if (rem > 0u && buf_pos > 0u) {
                for (uint32_t i = 0u; i < rem; i++) g_m11_sbuf[i] = g_m11_sbuf[buf_pos + i];
            }
            buf_pos = 0u;
            buf_len = rem;
            uint32_t want = M11_STREAM_BUF - buf_len;
            if (want > sz - file_pos) want = sz - file_pos;
            if (want > 0u) {
                if (m11_seek_read(fd, file_off + file_pos, g_m11_sbuf + buf_len, want) != 0) break;
                buf_len += want;
                file_pos += want;
            }
        }
        if (buf_pos + 8u > buf_len) break;
        uint8_t kind  = g_m11_sbuf[buf_pos];
        uint8_t flags = g_m11_sbuf[buf_pos + 1];
        uint16_t npts = m11_rd_u16(g_m11_sbuf + buf_pos + 2);
        uint32_t q = buf_pos + 8u;
        int complete = 1;
        for (uint16_t i = 1u; i < npts; i++) {
            if (q >= buf_len) { complete = 0; break; }
            int8_t dx = (int8_t)g_m11_sbuf[q++];
            uint32_t need = (dx == -128) ? 4u : 1u;
            if (q + need > buf_len) { complete = 0; break; }
            q += need;
        }
        if (!complete) break;
        m11_render_feature(kind, flags, (int)npts, g_m11_sbuf + buf_pos + 4u, (int)(q - (buf_pos + 4u)),
                           tile_lon0, tile_lat0, step_e5, lvl,
                           vlon0, vlon_span, vlat1, vlat_span, mx0, my0, mw, mh);
        buf_pos = q;
    }
}

/* Render all tiles from matching /mnt/mmc/MAPS .m11m packs intersecting the current viewport!
 * Returns bitmask: bit0 = rendered LVL0/1 regional/city tiles, bit1 = rendered LVL2 street tiles */
static int m11_render_map_packs(int32_t vlon0_e5, int32_t vlon1_e5, int32_t vlat0_e5, int32_t vlat1_e5,
                                int mx0, int my0, int mw, int mh) {
    m11_maps_init();
    if (g_m11_pack_cnt <= 0) return 0;

    int32_t vlon_span = vlon1_e5 - vlon0_e5; if (vlon_span < 10) vlon_span = 10;
    int32_t vlat_span = vlat1_e5 - vlat0_e5; if (vlat_span < 10) vlat_span = 10;

    /* Select target LOD level(s) cleanly */
    int want_lvl = (vlat_span < 24000) ? 2 : ((vlat_span < 320000) ? 1 : 0);
    int rendered_mask = 0;

    /* Try desired level first; if no detailed street/city pack covers this area, fall back to coarser level! */
    for (int lvl = want_lvl; lvl >= 0; lvl--) {
        if (lvl < want_lvl && (rendered_mask != 0)) break;

        int32_t step_e5 = (lvl == 2) ? 6250 : ((lvl == 1) ? 50000 : 400000);
        int max_tx = (lvl == 2) ? 5759 : ((lvl == 1) ? 719 : 89);
        int max_ty = (lvl == 2) ? 2879 : ((lvl == 1) ? 359 : 44);

        int32_t flon0 = vlon0_e5 + 18000000; if (flon0 < 0) flon0 = 0;
        int32_t flon1 = vlon1_e5 + 18000000; if (flon1 < 0) flon1 = 0;
        int32_t flat0 = vlat0_e5 +  9000000; if (flat0 < 0) flat0 = 0;
        int32_t flat1 = vlat1_e5 +  9000000; if (flat1 < 0) flat1 = 0;

        int tx0 = (int)udiv32((uint32_t)flon0, (uint32_t)step_e5, NULL);
        int tx1 = (int)udiv32((uint32_t)flon1, (uint32_t)step_e5, NULL);
        int ty0 = (int)udiv32((uint32_t)flat0, (uint32_t)step_e5, NULL);
        int ty1 = (int)udiv32((uint32_t)flat1, (uint32_t)step_e5, NULL);
        if (tx0 > max_tx) tx0 = max_tx; if (tx1 > max_tx) tx1 = max_tx;
        if (ty0 > max_ty) ty0 = max_ty; if (ty1 > max_ty) ty1 = max_ty;

        /* Safety cap on tile grid count (LVL 0 tiles are tiny ~0.6KB, allow full country views up to 360 cells) */
        int max_cells = (lvl == 0) ? 360 : 140;
        if ((tx1 - tx0 + 1) * (ty1 - ty0 + 1) > max_cells) continue;

        for (int pi = 0; pi < g_m11_pack_cnt; pi++) {
            const M11MapPack *pk = &g_m11_packs[pi];
            if (pk->max_lon < vlon0_e5 || pk->min_lon > vlon1_e5 ||
                pk->max_lat < vlat0_e5 || pk->min_lat > vlat1_e5) continue;

            for (int ty = ty0; ty <= ty1; ty++) {
                int32_t tile_lat0 = -9000000 + ty * step_e5;
                for (int tx = tx0; tx <= tx1; tx++) {
                    int32_t tile_lon0 = -18000000 + tx * step_e5;
                    m11_u64 key = ((m11_u64)(uint32_t)lvl << 32) | ((m11_u64)(uint32_t)ty << 16) | (m11_u64)(uint32_t)tx;

                    /* Check 4-slot LRU cache first */
                    int hit = -1;
                    for (int ci = 0; ci < M11_CACHE_SLOTS; ci++) {
                        if (g_m11_tcache[ci].pack_idx == pi && g_m11_tcache[ci].key == key) {
                            hit = ci;
                            break;
                        }
                    }
                    if (hit >= 0) {
                        g_m11_tcache[hit].stamp = ++g_m11_tcache_clk;
                        m11_render_tile_buf(g_m11_tcache[hit].data, g_m11_tcache[hit].size,
                                            tile_lon0, tile_lat0, step_e5, lvl,
                                            vlon0_e5, vlon_span, vlat1_e5, vlat_span, mx0, my0, mw, mh);
                        rendered_mask |= (lvl == 2) ? 2 : 1;
                        continue;
                    }

                    m11_u64 toff = 0;
                    uint32_t tsz = 0, tcnt = 0;
                    if (!m11_find_tile(pk, key, &toff, &tsz, &tcnt) || tsz == 0u) continue;

                    if (tsz <= M11_CACHE_CAP) {
                        int evict = 0;
                        uint32_t best_st = 0xFFFFFFFFu;
                        for (int ci = 0; ci < M11_CACHE_SLOTS; ci++) {
                            if (g_m11_tcache[ci].pack_idx < 0) { evict = ci; break; }
                            if (g_m11_tcache[ci].stamp < best_st) { best_st = g_m11_tcache[ci].stamp; evict = ci; }
                        }
                        if (m11_seek_read(pk->fd, toff, g_m11_tcache[evict].data, tsz) == 0) {
                            g_m11_tcache[evict].pack_idx = pi;
                            g_m11_tcache[evict].key = key;
                            g_m11_tcache[evict].size = tsz;
                            g_m11_tcache[evict].feat_count = tcnt;
                            g_m11_tcache[evict].stamp = ++g_m11_tcache_clk;
                            m11_render_tile_buf(g_m11_tcache[evict].data, tsz,
                                                tile_lon0, tile_lat0, step_e5, lvl,
                                                vlon0_e5, vlon_span, vlat1_e5, vlat_span, mx0, my0, mw, mh);
                            rendered_mask |= (lvl == 2) ? 2 : 1;
                        }
                    } else {
                        m11_render_tile_stream(pk->fd, toff, tsz,
                                               tile_lon0, tile_lat0, step_e5, lvl,
                                               vlon0_e5, vlon_span, vlat1_e5, vlat_span, mx0, my0, mw, mh);
                        rendered_mask |= (lvl == 2) ? 2 : 1;
                    }
                }
            }
        }
    }
    return rendered_mask;
}

/* Crisp Leica metric scale bar in bottom-left of zoomed map (pure integer, zero FPU, overflow-safe) */
static void m11_draw_scale_bar(int x0, int y0, int32_t vlat_span_e5, int mh) {
    /* 1 deg latitude = 111,320 meters -> total viewport height meters = vlat_span_e5 * 1.1132 */
    uint32_t vh_m = (vlat_span_e5 > 2000000)
                    ? (udiv32((uint32_t)vlat_span_e5, 1000u, NULL) * 1113u)
                    : udiv32((uint32_t)vlat_span_e5 * 1113u, 1000u, NULL);
    if (vh_m < 20u) vh_m = 20u;
    /* Ground meters per 100 screen pixels (square aspect enforced via cos(lat)) */
    uint32_t m_per_100 = (vh_m > 20000000u)
                         ? (udiv32(vh_m, (uint32_t)mh, NULL) * 100u)
                         : udiv32(vh_m * 100u, (uint32_t)mh, NULL);

    static const uint32_t ticks[14] = {
        100u, 200u, 500u, 1000u, 2000u, 5000u, 10000u, 20000u,
        50000u, 100000u, 200000u, 500000u, 1000000u, 2000000u
    };
    static const char *labels[14] = {
        "100 m", "200 m", "500 m", "1 km", "2 km", "5 km", "10 km", "20 km",
        "50 km", "100 km", "200 km", "500 km", "1000 km", "2000 km"
    };
    int best = 0;
    for (int i = 0; i < 14; i++) {
        if (ticks[i] <= m_per_100) best = i;
    }
    int bar_w = (int)udiv32(ticks[best] * 100u, m_per_100 > 0u ? m_per_100 : 1u, NULL);
    if (bar_w < 36) bar_w = 36;
    if (bar_w > 110) bar_w = 110;

    int pw = bar_w + 18;
    int lbl_w = text_width(labels[best], 1) + 18;
    if (pw < lbl_w) pw = lbl_w;
    fill_round_rect(x0, y0, pw, 26, 6, 0xFF10151Cu, 0xFF2D3844u, 1);
    draw_text_center_v(x0 + (pw >> 1), y0 + 9, labels[best], 1, C_WHITE);
    int bx = x0 + ((pw - bar_w) >> 1);
    fill_rect(bx, y0 + 20, bar_w, 2, C_WHITE);
    fill_rect(bx, y0 + 16, 2, 6, C_WHITE);
    fill_rect(bx + bar_w - 2, y0 + 16, 2, 6, C_WHITE);
}

#endif /* LEICA_MAP_TILES_H */
