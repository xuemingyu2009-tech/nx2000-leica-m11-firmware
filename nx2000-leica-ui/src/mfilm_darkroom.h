/* Freestanding In-Camera M-Film Darkroom Engine for Samsung NX2000 (ARMv7 -nostdlib)
 * - Fast 1/4-scale (2x2 IDCT) Baseline JPEG decoder (supports 4:2:2 NX2000, 4:2:0, 4:4:4 + DRI/RST)
 * - Authentic M-Film per-stock color science (per-channel curves, crossovers, base fog,
 *   saturation, selective color matrix, B&W channel mixes, highlight halation, organic film grain)
 * - Pure-integer 4:2:0 Baseline JPEG encoder (zero FPU, zero libc, zero heap leaks) */

#ifndef MFILM_DARKROOM_H
#define MFILM_DARKROOM_H

/* Exact M-Film look parameters (fixed-point integer, 1000 = 1.0) matching M-Film films.py */
typedef struct {
    int16_t ev;            /* exposure offset * 1000 (-500..+500) */
    int16_t sat;           /* saturation * 1000 (0..1600) */
    int16_t cont[3];       /* per-channel contrast slope * 1000 (140..260; 180=neutral) */
    int16_t pivot[3];      /* per-channel midpoint shift * 1000 (-300..+300) */
    uint8_t blk[3];        /* base fog black floor (0..25) */
    uint8_t wht[3];        /* highlight paper white ceiling (215..255) */
    int16_t mat[9];        /* subtle 3x3 colour crossover matrix * 1000 (row-major) */
    uint8_t is_mono;       /* 1 = monochrome channel mix */
    uint8_t mono[3];       /* R,G,B weights summing to 100 */
    uint8_t hal_str;       /* halation glow strength (0..100) */
    uint8_t hal_thr;       /* highlight threshold (200..250) */
    uint8_t hal_rgb[3];    /* halation tint RGB (0..255) */
    uint8_t grain_amp;     /* midtone grain amplitude (0..48) */
} MFilmLook;

static const MFilmLook MFILM_LOOKS[17] = {
    /* 0: Standard (Off) */
    { 0, 1000, {180,180,180}, {0,0,0}, {0,0,0}, {255,255,255},
      {1000,0,0, 0,1000,0, 0,0,1000}, 0, {30,59,11}, 0, 245, {255,70,16}, 0 },
    /* 1: Kodak Portra 400 (warm skin, soft green->yellow, lifted creamy shadows, clean highlights) */
    { 150, 880, {166,170,162}, {-65,0,48}, {8,7,7}, {250,248,243},
      {1025,18,-8, -8,992,16, 0,18,975}, 0, {0,0,0}, 10, 238, {255,140,80}, 14 },
    /* 2: Kodak Gold 200 (warm golden tones, sunny retro without yellow-clipping overcast skies) */
    { 100, 1100, {184,180,172}, {-110,-18,85}, {9,7,5}, {251,246,232},
      {1050,24,-14, 8,995,-4, -14,16,950}, 0, {0,0,0}, 8, 240, {255,150,80}, 16 },
    /* 3: Kodak Ektar 100 (punchy reds & blues, crisp contrast, ultra-fine grain) */
    { 0, 1260, {195,192,188}, {-40,0,40}, {6,5,6}, {250,248,244},
      {1060,-20,-10, -15,1010,5, 10,-20,1050}, 0, {0,0,0}, 6, 242, {255,120,60}, 9 },
    /* 4: Fujicolor Superia 400 (signature Fuji green shadows, cool-cyan foliage) */
    { 80, 1060, {180,184,178}, {40,-85,0}, {6,10,9}, {246,249,245},
      {975,15,10, 20,1025,15, 0,30,985}, 0, {0,0,0}, 10, 238, {255,160,125}, 20 },
    /* 5: Fujifilm Pro 400H (airy cyan-mint pastels, low contrast, lifted highlights) */
    { 180, 860, {158,162,158}, {30,-60,-40}, {10,13,12}, {246,249,248},
      {965,25,10, 15,1015,20, 10,35,985}, 0, {0,0,0}, 8, 240, {255,150,110}, 12 },
    /* 6: Kodak Portra 800 (warm portraits, richer shadows, noticeable organic grain, clean cream whites) */
    { 130, 1040, {176,178,170}, {-85,-10,60}, {10,8,7}, {250,247,240},
      {1040,20,-12, -5,995,10, -8,16,965}, 0, {0,0,0}, 14, 236, {255,120,60}, 24 },
    /* 7: Fujichrome Velvia 50 (deep slide contrast, ultra-vivid greens/magentas) */
    { -140, 1420, {238,238,238}, {0,0,-40}, {2,2,4}, {252,252,252},
      {1050,-25,20, -20,1060,-15, 25,-15,1050}, 0, {0,0,0}, 6, 244, {255,120,70}, 7 },
    /* 8: Fujichrome Provia 100F (neutral balanced slide, clean crisp micro-contrast) */
    { -40, 1120, {205,205,205}, {0,0,-20}, {4,4,5}, {251,251,252},
      {1010,-5,-5, -5,1015,0, 5,5,1025}, 0, {0,0,0}, 6, 244, {255,130,80}, 8 },
    /* 9: Kodachrome 64 (iconic 70s magazine reds & warm yellows, deep blacks, clean ivory whites) */
    { -60, 1160, {218,212,204}, {-65,-8,52}, {4,4,3}, {250,247,238},
      {1070,14,-25, 5,992,-8, -20,10,968}, 0, {0,0,0}, 6, 242, {255,120,60}, 10 },
    /* 10: Kodak Ektachrome E100 (cool clean slide highlights, crisp blues) */
    { -40, 1140, {208,208,210}, {30,0,-60}, {4,5,7}, {248,250,254},
      {990,-10,15, -10,1010,10, 15,10,1040}, 0, {0,0,0}, 6, 244, {255,130,85}, 9 },
    /* 11: Kodak Tri-X 400 (red-weighted dramatic sky, punchy street B&W, rich grain) */
    { 0, 0, {210,210,210}, {60,60,60}, {5,5,5}, {248,248,248},
      {1000,0,0, 0,1000,0, 0,0,1000}, 1, {42,48,10}, 15, 236, {255,255,255}, 34 },
    /* 12: Ilford HP5 Plus 400 (classic forgiving documentary B&W, smooth midtones) */
    { 100, 0, {178,178,178}, {0,0,0}, {8,8,8}, {245,245,245},
      {1000,0,0, 0,1000,0, 0,0,1000}, 1, {30,60,10}, 14, 236, {255,255,255}, 26 },
    /* 13: Fujifilm Acros 100 (orthopanchromatic deep blacks, silky fine grain) */
    { -20, 0, {202,202,202}, {40,40,40}, {3,3,3}, {250,250,250},
      {1000,0,0, 0,1000,0, 0,0,1000}, 1, {36,54,10}, 8, 240, {255,255,255}, 10 },
    /* 14: Ilford Delta 3200 (pushed night B&W, heavy gritty grain, lifted shadows) */
    { 140, 0, {195,195,195}, {-40,-40,-40}, {14,14,14}, {244,244,244},
      {1000,0,0, 0,1000,0, 0,0,1000}, 1, {34,56,10}, 20, 232, {255,255,255}, 44 },
    /* 15: CineStill 800T (tungsten cool-teal shadows, physically-scaled 35mm ruby-crimson halation!) */
    { 0, 1020, {185,185,176}, {45,-15,-110}, {5,9,14}, {248,244,240},
      {970,10,15, 10,1000,25, 15,35,1065}, 0, {0,0,0}, 122, 238, {255,32,6}, 24 },
    /* 16: CineStill 400T (soft cinema contrast, cool shadows + tighter subtle cinema halation) */
    { 40, 960, {175,175,168}, {-20,0,-50}, {6,9,12}, {248,244,238},
      {1010,10,0, 5,1000,15, 5,25,1030}, 0, {0,0,0}, 70, 240, {255,44,12}, 20 }
};

/* 6 User-Installable Leica Looks slots (indices 17..22, synced from iPhone Leica FOTOS App!) */
#define MFILM_CUSTOM_SLOTS 6
#define MFILM_TOTAL_LOOKS  (17 + MFILM_CUSTOM_SLOTS)

static MFilmLook g_custom_looks[MFILM_CUSTOM_SLOTS] = {
    /* Slot 0 default: Leica Brass (BRS) — warm golden analog charm, elevated midtones */
    { 80, 1080, {192,188,180}, {-95,-20,70}, {8,6,4}, {251,246,234},
      {1055,22,-16, 10,1000,-6, -16,12,945}, 0, {0,0,0}, 10, 238, {255,155,75}, 12 },
    /* Slot 1 default: Leica Classic (CLS) — cinema contrast, subtle greenish depth */
    { -30, 960, {212,210,204}, {18,-36,24}, {4,7,6}, {248,249,244},
      {990,14,-8, 12,1020,8, -8,18,975}, 0, {0,0,0}, 8, 240, {255,140,85}, 14 },
    /* Slot 2 default: Leica Selenium (SEL) — classic warm-brownish selenium-toned B&W */
    { 20, 0, {196,196,196}, {20,20,20}, {6,5,4}, {249,246,240},
      {1035,0,0, 0,995,0, 0,0,940}, 1, {38,50,12}, 10, 238, {255,248,236}, 16 },
    { 0, 1000, {180,180,180}, {0,0,0}, {0,0,0}, {255,255,255}, {1000,0,0,0,1000,0,0,0,1000}, 0, {30,59,11}, 0, 245, {255,70,16}, 0 },
    { 0, 1000, {180,180,180}, {0,0,0}, {0,0,0}, {255,255,255}, {1000,0,0,0,1000,0,0,0,1000}, 0, {30,59,11}, 0, 245, {255,70,16}, 0 },
    { 0, 1000, {180,180,180}, {0,0,0}, {0,0,0}, {255,255,255}, {1000,0,0,0,1000,0,0,0,1000}, 0, {30,59,11}, 0, 245, {255,70,16}, 0 }
};
static uint8_t g_custom_look_used[MFILM_CUSTOM_SLOTS] = { 1, 1, 1, 0, 0, 0 };

/* ---- 1. Minimal Freestanding 1/4-Scale (2x2 Block IDCT) Baseline JPEG Decoder ---- */
typedef struct {
    uint8_t  bits[17];
    uint8_t  hval[256];
    int32_t  maxcode[18];
    int32_t  delta[18];
    uint8_t  fast_sym[256];
    uint8_t  fast_len[256];
} JDecHuff;

typedef struct {
    const uint8_t *src;
    uint32_t len, pos;
    uint32_t bitbuf;
    int      bitcnt;
    int      w, h, ncomp;
    int      dri;
    uint8_t  cid[4], hs[4], vs[4], qt_id[4], dc_id[4], ac_id[4];
    int      max_h, max_v;
    int16_t  qt[4][64];
    JDecHuff h_dc[4], h_ac[4];
    int32_t  dc_pred[4];
} JDec;

static const uint8_t MFILM_ZZ[64] = {
     0,  1,  8, 16,  9,  2,  3, 10, 17, 24, 32, 25, 18, 11,  4,  5,
    12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13,  6,  7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51,
    58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63
};

static void jdec_build_huff(JDecHuff *h) {
    memset(h->fast_len, 0, sizeof(h->fast_len));
    int code = 0, k = 0;
    for (int l = 1; l <= 16; l++) {
        h->delta[l] = k - code;
        for (int i = 0; i < h->bits[l]; i++) {
            uint8_t sym = h->hval[k++];
            if (l <= 8) {
                int sh = 8 - l;
                int base = code << sh;
                int cnt = 1 << sh;
                for (int j = 0; j < cnt; j++) {
                    h->fast_sym[base + j] = sym;
                    h->fast_len[base + j] = (uint8_t)l;
                }
            }
            code++;
        }
        h->maxcode[l] = code;
        code <<= 1;
    }
    h->maxcode[17] = 0x7FFFFFFF;
}

static inline void jdec_fill(JDec *j) {
    while (j->bitcnt <= 24) {
        uint8_t b = 0;
        if (j->pos < j->len) {
            b = j->src[j->pos++];
            if (b == 0xFFu) {
                while (j->pos < j->len && j->src[j->pos] == 0xFFu) j->pos++;
                if (j->pos < j->len) {
                    uint8_t nx = j->src[j->pos];
                    if (nx == 0x00u) {
                        j->pos++;
                    } else {
                        /* Hit a marker (e.g. RST / EOI): step back so caller sees marker */
                        j->pos--;
                        b = 0;
                    }
                }
            }
        }
        j->bitbuf |= ((uint32_t)b << (24 - j->bitcnt));
        j->bitcnt += 8;
    }
}

static inline int jdec_huff(JDec *j, const JDecHuff *h) {
    if (j->bitcnt < 16) jdec_fill(j);
    uint8_t idx = (uint8_t)(j->bitbuf >> 24);
    uint8_t fl = h->fast_len[idx];
    if (fl) {
        j->bitbuf <<= fl;
        j->bitcnt -= fl;
        return h->fast_sym[idx];
    }
    int code = 0;
    for (int l = 1; l <= 16; l++) {
        code = (code << 1) | (int)(j->bitbuf >> 31);
        j->bitbuf <<= 1;
        j->bitcnt--;
        if (code < h->maxcode[l]) return h->hval[code + h->delta[l]];
    }
    return 0;
}

static inline int jdec_receive(JDec *j, int n) {
    if (n <= 0) return 0;
    if (j->bitcnt < n) jdec_fill(j);
    int v = (int)(j->bitbuf >> (32 - n));
    j->bitbuf <<= n;
    j->bitcnt -= n;
    if (v < (1 << (n - 1))) v -= (1 << n) - 1;
    return v;
}

/* Decode one 8x8 DCT block directly into its 2x2 downsampled pixel averages (tl, tr, bl, br) */
static void jdec_block_2x2(JDec *j, int c, int16_t out2x2[4]) {
    const int16_t *qt = j->qt[j->qt_id[c]];
    int s = jdec_huff(j, &j->h_dc[j->dc_id[c]]);
    j->dc_pred[c] += jdec_receive(j, s);

    int32_t c00 = j->dc_pred[c] * qt[0];
    int32_t c01 = 0, c10 = 0, c11 = 0;

    int k = 1;
    while (k < 64) {
        int rs = jdec_huff(j, &j->h_ac[j->ac_id[c]]);
        if (rs == 0) break;
        int r = rs >> 4;
        int sz = rs & 15;
        if (sz == 0) {
            if (r == 15) { k += 16; continue; }
            break;
        }
        k += r;
        if (k >= 64) break;
        int v = jdec_receive(j, sz);
        /* Only top-left 2x2 DCT coeffs (natural indices 1, 8, 9) contribute to 2x2 downscale! */
        if (k == 1) c01 = v * qt[1];
        else if (k == 2) c10 = v * qt[8];
        else if (k == 4) c11 = v * qt[9];
        k++;
    }
    /* Exact 2x2 average of 8x8 IDCT: avg_quad = (c00 +/- 0.906*c01 +/- 0.906*c10 +/- 0.821*c11) / 8 + 128 */
    int32_t a01 = (c01 * 232) >> 8;
    int32_t a10 = (c10 * 232) >> 8;
    int32_t a11 = (c11 * 210) >> 8;
    out2x2[0] = (int16_t)(((c00 + a01 + a10 + a11 + 4) >> 3) + 128);
    out2x2[1] = (int16_t)(((c00 - a01 + a10 - a11 + 4) >> 3) + 128);
    out2x2[2] = (int16_t)(((c00 + a01 - a10 - a11 + 4) >> 3) + 128);
    out2x2[3] = (int16_t)(((c00 - a01 - a10 + a11 + 4) >> 3) + 128);
}

static inline uint8_t clamp_u8(int v) {
    return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
}

/* Decode JPEG buffer into 1/4-scale RGB888 buffer (dw = w/4, dh = h/4). Returns 0 on success. */
static int jdec_decode_quarter(const uint8_t *src, uint32_t len, uint8_t *rgb, int max_rgb, int *out_w, int *out_h) {
    if (len < 64 || src[0] != 0xFFu || src[1] != 0xD8u) return -1;
    static JDec jd;
    memset(&jd, 0, sizeof(jd));
    jd.src = src;
    jd.len = len;
    uint32_t p = 2;
    int found_sos = 0;

    while (p + 4 < len) {
        if (src[p] != 0xFFu) { p++; continue; }
        while (p < len && src[p] == 0xFFu) p++;
        if (p >= len) break;
        uint8_t m = src[p++];
        if (m == 0xD9u) break;
        if (m == 0x01u || (m >= 0xD0u && m <= 0xD7u)) continue;
        if (p + 2 > len) break;
        uint32_t seg_len = ((uint32_t)src[p] << 8) | src[p + 1];
        if (seg_len < 2 || p + seg_len > len) break;
        const uint8_t *s = src + p + 2;
        uint32_t sl = seg_len - 2;

        if (m == 0xDBu) { /* DQT */
            uint32_t o = 0;
            while (o < sl) {
                uint8_t pq = s[o] >> 4, tq = s[o] & 15;
                o++;
                if (tq >= 4) break;
                for (int i = 0; i < 64 && o < sl; i++) {
                    int val = pq ? (((int)s[o] << 8) | s[o + 1]) : (int)s[o];
                    o += pq ? 2u : 1u;
                    jd.qt[tq][MFILM_ZZ[i]] = (int16_t)val;
                }
            }
        } else if (m == 0xC4u) { /* DHT */
            uint32_t o = 0;
            while (o + 17 <= sl) {
                uint8_t tc = s[o] >> 4, th = s[o] & 15;
                o++;
                if (th >= 4) break;
                JDecHuff *h = tc ? &jd.h_ac[th] : &jd.h_dc[th];
                int tot = 0;
                for (int i = 1; i <= 16; i++) { h->bits[i] = s[o++]; tot += h->bits[i]; }
                if (tot > 256 || o + (uint32_t)tot > sl) break;
                for (int i = 0; i < tot; i++) h->hval[i] = s[o++];
                jdec_build_huff(h);
            }
        } else if (m == 0xC0u || m == 0xC1u) { /* SOF0 / SOF1 */
            if (sl < 6) return -1;
            jd.h = ((int)s[1] << 8) | s[2];
            jd.w = ((int)s[3] << 8) | s[4];
            jd.ncomp = s[5];
            if (jd.ncomp != 3 || sl < (uint32_t)(6 + jd.ncomp * 3)) return -1;
            jd.max_h = 1; jd.max_v = 1;
            for (int c = 0; c < 3; c++) {
                jd.cid[c] = s[6 + c * 3];
                jd.hs[c]  = s[7 + c * 3] >> 4;
                jd.vs[c]  = s[7 + c * 3] & 15;
                jd.qt_id[c] = s[8 + c * 3];
                if (jd.hs[c] > jd.max_h) jd.max_h = jd.hs[c];
                if (jd.vs[c] > jd.max_v) jd.max_v = jd.vs[c];
            }
        } else if (m == 0xDDu && sl >= 2) { /* DRI */
            jd.dri = ((int)s[0] << 8) | s[1];
        } else if (m == 0xDAu) { /* SOS */
            if (sl < 1 || s[0] != 3) return -1;
            for (int c = 0; c < 3; c++) {
                uint8_t id = s[1 + c * 2], td = s[2 + c * 2] >> 4, ta = s[2 + c * 2] & 15;
                for (int k = 0; k < 3; k++) {
                    if (jd.cid[k] == id) { jd.dc_id[k] = td; jd.ac_id[k] = ta; }
                }
            }
            jd.pos = p + seg_len;
            found_sos = 1;
            break;
        }
        p += seg_len;
    }
    if (!found_sos || jd.w < 16 || jd.h < 16) return -1;

    int dw = (jd.w / 4) & ~7;
    int dh = (jd.h / 4) & ~7;
    if (dw <= 0 || dh <= 0 || dw * dh * 3 > max_rgb) return -1;
    *out_w = dw;
    *out_h = dh;

    int mcu_w = jd.max_h * 8, mcu_h = jd.max_v * 8;
    int mcus_x = (jd.w + mcu_w - 1) / mcu_w;
    int mcus_y = (jd.h + mcu_h - 1) / mcu_h;
    int out_mw = jd.max_h * 2, out_mh = jd.max_v * 2;
    int mcu_cnt = 0;

    for (int my = 0; my < mcus_y; my++) {
        for (int mx = 0; mx < mcus_x; mx++) {
            if (jd.dri > 0 && mcu_cnt > 0 && (mcu_cnt % jd.dri) == 0) {
                /* Skip to RSTn marker and reset DC predictors */
                jd.bitbuf = 0; jd.bitcnt = 0;
                jd.dc_pred[0] = jd.dc_pred[1] = jd.dc_pred[2] = 0;
                while (jd.pos + 1 < jd.len) {
                    if (jd.src[jd.pos] == 0xFFu && jd.src[jd.pos + 1] >= 0xD0u && jd.src[jd.pos + 1] <= 0xD7u) {
                        jd.pos += 2;
                        break;
                    }
                    jd.pos++;
                }
            }
            mcu_cnt++;

            int16_t y_blk[4][4], cb_blk[4], cr_blk[4];
            int ycnt = jd.hs[0] * jd.vs[0];
            if (ycnt > 4) ycnt = 4;
            for (int b = 0; b < ycnt; b++) jdec_block_2x2(&jd, 0, y_blk[b]);
            for (int b = 0; b < jd.hs[1] * jd.vs[1]; b++) jdec_block_2x2(&jd, 1, cb_blk);
            for (int b = 0; b < jd.hs[2] * jd.vs[2]; b++) jdec_block_2x2(&jd, 2, cr_blk);

            int ox0 = mx * out_mw, oy0 = my * out_mh;
            for (int dy = 0; dy < out_mh; dy++) {
                int py = oy0 + dy;
                if (py >= dh) continue;
                int cy = (jd.vs[0] == 2) ? (dy >> 1) : dy;
                int by = (jd.vs[0] == 2) ? (dy >> 1) : 0;
                int sy = dy & 1;
                uint8_t *dst = &rgb[(py * dw + ox0) * 3];
                for (int dx = 0; dx < out_mw; dx++) {
                    int px = ox0 + dx;
                    if (px >= dw) continue;
                    int bx = (jd.hs[0] == 2) ? (dx >> 1) : 0;
                    int sx = dx & 1;
                    int cx = (jd.hs[0] == 2) ? (dx >> 1) : dx;
                    int Y  = y_blk[by * jd.hs[0] + bx][sy * 2 + sx];
                    int Cb = cb_blk[cy * 2 + cx] - 128;
                    int Cr = cr_blk[cy * 2 + cx] - 128;
                    int R = Y + ((359 * Cr) >> 8);
                    int G = Y - ((88 * Cb + 183 * Cr) >> 8);
                    int B = Y + ((454 * Cb) >> 8);
                    dst[dx * 3 + 0] = clamp_u8(R);
                    dst[dx * 3 + 1] = clamp_u8(G);
                    dst[dx * 3 + 2] = clamp_u8(B);
                }
            }
        }
    }
    return 0;
}

/* Exact 4x4 half-scale IDCT of an 8x8 JPEG DCT block (pure integer, 48 mults/block).
 * Produces 4x4 = 16 pixel averages (each averaging a 2x2 block of the full 8x8 IDCT). */
static void jdec_block_4x4(JDec *j, int c, int16_t out4x4[16]) {
    const int16_t *qt = j->qt[j->qt_id[c]];
    int32_t b[16];
    memset(b, 0, sizeof(b));

    int s = jdec_huff(j, &j->h_dc[j->dc_id[c]]);
    j->dc_pred[c] += jdec_receive(j, s);
    b[0] = (int32_t)j->dc_pred[c] * (int32_t)qt[0];

    int k = 1;
    while (k < 64) {
        int rs = jdec_huff(j, &j->h_ac[j->ac_id[c]]);
        if (rs == 0) break;
        int r = rs >> 4;
        int sz = rs & 15;
        if (sz == 0) {
            if (r == 15) { k += 16; continue; }
            break;
        }
        k += r;
        if (k >= 64) break;
        int v = jdec_receive(j, sz);
        int nat = MFILM_ZZ[k];
        int row = nat >> 3;
        int col = nat & 7;
        if (row < 4 && col < 4) {
            b[(row << 2) | col] = (int32_t)v * (int32_t)qt[nat];
        }
        k++;
    }

    /* Row pass (1D 4-point half-scale IDCT, scaled >> 6) */
    int32_t tmp[16];
    for (int r = 0; r < 4; r++) {
        int32_t c0 = b[r * 4 + 0], c1 = b[r * 4 + 1], c2 = b[r * 4 + 2], c3 = b[r * 4 + 3];
        int32_t e0 = 362 * c0;
        int32_t e1 = 334 * c2;
        int32_t ev0 = e0 + e1;
        int32_t ev1 = e0 - e1;
        int32_t od0 = 464 * c1 + 163 * c3;
        int32_t od1 = 192 * c1 - 393 * c3;
        tmp[r * 4 + 0] = (ev0 + od0) >> 6;
        tmp[r * 4 + 1] = (ev1 + od1) >> 6;
        tmp[r * 4 + 2] = (ev1 - od1) >> 6;
        tmp[r * 4 + 3] = (ev0 - od0) >> 6;
    }

    /* Column pass (1D 4-point half-scale IDCT, scaled >> 14 + 128) */
    for (int col = 0; col < 4; col++) {
        int32_t c0 = tmp[0 * 4 + col], c1 = tmp[1 * 4 + col], c2 = tmp[2 * 4 + col], c3 = tmp[3 * 4 + col];
        int32_t e0 = 362 * c0;
        int32_t e1 = 334 * c2;
        int32_t ev0 = e0 + e1;
        int32_t ev1 = e0 - e1;
        int32_t od0 = 464 * c1 + 163 * c3;
        int32_t od1 = 192 * c1 - 393 * c3;
        out4x4[0 * 4 + col] = (int16_t)(((ev0 + od0 + 8192) >> 14) + 128);
        out4x4[1 * 4 + col] = (int16_t)(((ev1 + od1 + 8192) >> 14) + 128);
        out4x4[2 * 4 + col] = (int16_t)(((ev1 - od1 + 8192) >> 14) + 128);
        out4x4[3 * 4 + col] = (int16_t)(((ev0 - od0 + 8192) >> 14) + 128);
    }
}

/* Decode JPEG buffer into crisp 1/2-scale RGB888 buffer (dw = w/2, dh = h/2).
 * Returns 0 on success, -2 if output exceeds max_rgb (caller may fall back to quarter). */
static int jdec_decode_half(const uint8_t *src, uint32_t len, uint8_t *rgb, int max_rgb, int *out_w, int *out_h) {
    if (len < 64 || src[0] != 0xFFu || src[1] != 0xD8u) return -1;
    static JDec jd;
    memset(&jd, 0, sizeof(jd));
    jd.src = src;
    jd.len = len;
    uint32_t p = 2;
    int found_sos = 0;

    while (p + 4 < len) {
        if (src[p] != 0xFFu) { p++; continue; }
        while (p < len && src[p] == 0xFFu) p++;
        if (p >= len) break;
        uint8_t m = src[p++];
        if (m == 0xD9u) break;
        if (m == 0x01u || (m >= 0xD0u && m <= 0xD7u)) continue;
        if (p + 2 > len) break;
        uint32_t seg_len = ((uint32_t)src[p] << 8) | src[p + 1];
        if (seg_len < 2 || p + seg_len > len) break;
        const uint8_t *s = src + p + 2;
        uint32_t sl = seg_len - 2;

        if (m == 0xDBu) {
            uint32_t o = 0;
            while (o < sl) {
                uint8_t pq = s[o] >> 4, tq = s[o] & 15;
                o++;
                if (tq >= 4) break;
                for (int i = 0; i < 64 && o < sl; i++) {
                    int val = pq ? (((int)s[o] << 8) | s[o + 1]) : (int)s[o];
                    o += pq ? 2u : 1u;
                    jd.qt[tq][MFILM_ZZ[i]] = (int16_t)val;
                }
            }
        } else if (m == 0xC4u) {
            uint32_t o = 0;
            while (o + 17 <= sl) {
                uint8_t tc = s[o] >> 4, th = s[o] & 15;
                o++;
                if (th >= 4) break;
                JDecHuff *h = tc ? &jd.h_ac[th] : &jd.h_dc[th];
                int tot = 0;
                for (int i = 1; i <= 16; i++) { h->bits[i] = s[o++]; tot += h->bits[i]; }
                if (tot > 256 || o + (uint32_t)tot > sl) break;
                for (int i = 0; i < tot; i++) h->hval[i] = s[o++];
                jdec_build_huff(h);
            }
        } else if (m == 0xC0u || m == 0xC1u) {
            if (sl < 6) return -1;
            jd.h = ((int)s[1] << 8) | s[2];
            jd.w = ((int)s[3] << 8) | s[4];
            jd.ncomp = s[5];
            if (jd.ncomp != 3 || sl < (uint32_t)(6 + jd.ncomp * 3)) return -1;
            jd.max_h = 1; jd.max_v = 1;
            for (int c = 0; c < 3; c++) {
                jd.cid[c] = s[6 + c * 3];
                jd.hs[c]  = s[7 + c * 3] >> 4;
                jd.vs[c]  = s[7 + c * 3] & 15;
                jd.qt_id[c] = s[8 + c * 3];
                if (jd.hs[c] > jd.max_h) jd.max_h = jd.hs[c];
                if (jd.vs[c] > jd.max_v) jd.max_v = jd.vs[c];
            }
        } else if (m == 0xDDu && sl >= 2) {
            jd.dri = ((int)s[0] << 8) | s[1];
        } else if (m == 0xDAu) {
            if (sl < 1 || s[0] != 3) return -1;
            for (int c = 0; c < 3; c++) {
                uint8_t id = s[1 + c * 2], td = s[2 + c * 2] >> 4, ta = s[2 + c * 2] & 15;
                for (int k = 0; k < 3; k++) {
                    if (jd.cid[k] == id) { jd.dc_id[k] = td; jd.ac_id[k] = ta; }
                }
            }
            jd.pos = p + seg_len;
            found_sos = 1;
            break;
        }
        p += seg_len;
    }
    if (!found_sos || jd.w < 16 || jd.h < 16) return -1;

    int dw = (jd.w / 2) & ~3;
    int dh = (jd.h / 2) & ~3;
    if (dw <= 0 || dh <= 0) return -1;
    if (dw * dh * 3 > max_rgb) return -2;
    *out_w = dw;
    *out_h = dh;

    int mcu_w = jd.max_h * 8, mcu_h = jd.max_v * 8;
    int mcus_x = (jd.w + mcu_w - 1) / mcu_w;
    int mcus_y = (jd.h + mcu_h - 1) / mcu_h;
    int out_mw = jd.max_h * 4, out_mh = jd.max_v * 4;
    int mcu_cnt = 0;

    for (int my = 0; my < mcus_y; my++) {
        for (int mx = 0; mx < mcus_x; mx++) {
            if (jd.dri > 0 && mcu_cnt > 0 && (mcu_cnt % jd.dri) == 0) {
                jd.bitbuf = 0; jd.bitcnt = 0;
                jd.dc_pred[0] = jd.dc_pred[1] = jd.dc_pred[2] = 0;
                while (jd.pos + 1 < jd.len) {
                    if (jd.src[jd.pos] == 0xFFu && jd.src[jd.pos + 1] >= 0xD0u && jd.src[jd.pos + 1] <= 0xD7u) {
                        jd.pos += 2;
                        break;
                    }
                    jd.pos++;
                }
            }
            mcu_cnt++;

            int16_t y_blk[4][16], cb_blk[16], cr_blk[16];
            int ycnt = jd.hs[0] * jd.vs[0];
            if (ycnt > 4) ycnt = 4;
            for (int b = 0; b < ycnt; b++) jdec_block_4x4(&jd, 0, y_blk[b]);
            for (int b = 0; b < jd.hs[1] * jd.vs[1]; b++) jdec_block_4x4(&jd, 1, cb_blk);
            for (int b = 0; b < jd.hs[2] * jd.vs[2]; b++) jdec_block_4x4(&jd, 2, cr_blk);

            int ox0 = mx * out_mw, oy0 = my * out_mh;
            for (int dy = 0; dy < out_mh; dy++) {
                int py = oy0 + dy;
                if (py >= dh) continue;
                int by = (jd.vs[0] == 2) ? (dy >> 2) : 0;
                int sy = dy & 3;
                int cy = (jd.vs[0] == 2) ? (dy >> 1) : dy;
                uint8_t *dst = &rgb[(py * dw + ox0) * 3];
                for (int dx = 0; dx < out_mw; dx++) {
                    int px = ox0 + dx;
                    if (px >= dw) continue;
                    int bx = (jd.hs[0] == 2) ? (dx >> 2) : 0;
                    int sx = dx & 3;
                    int cx = (jd.hs[0] == 2) ? (dx >> 1) : dx;
                    int Y  = y_blk[by * jd.hs[0] + bx][(sy << 2) | sx];
                    int Cb = cb_blk[(cy << 2) | cx] - 128;
                    int Cr = cr_blk[(cy << 2) | cx] - 128;
                    int R = Y + ((359 * Cr) >> 8);
                    int G = Y - ((88 * Cb + 183 * Cr) >> 8);
                    int B = Y + ((454 * Cb) >> 8);
                    dst[dx * 3 + 0] = clamp_u8(R);
                    dst[dx * 3 + 1] = clamp_u8(G);
                    dst[dx * 3 + 2] = clamp_u8(B);
                }
            }
        }
    }
    return 0;
}

/* ---- 2. M-Film Color Science + Highlight Halation + Organic Film Grain ---- */
static uint32_t mfilm_xorshift(uint32_t *st) {
    uint32_t x = *st;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *st = x;
    return x;
}

/* Build 256-entry per-channel film S-curve + crossover + base fog LUT (pure integer) */
static void mfilm_build_luts(const MFilmLook *lk, uint8_t lut[3][256]) {
    for (int ch = 0; ch < 3; ch++) {
        int slope = lk->cont[ch];       /* ~160..240 (180 = linear-ish) */
        int piv   = lk->pivot[ch];      /* negative = warmer/brighter channel */
        int ev    = lk->ev;
        int blk   = lk->blk[ch];
        int wht   = lk->wht[ch];
        for (int i = 0; i < 256; i++) {
            /* Map [0..255] -> centered t in [-1000..+1000] with EV + channel pivot */
            int x = (i * 1000) / 255;
            /* Apply exposure & channel crossover shift (brightens/darkens midtones smoothly) */
            int shift = (ev - piv) / 5; /* ~ -80..+80 on 0..1000 scale */
            int xs = x + (shift * (1000 - x) * x) / 250000;
            if (xs < 0) xs = 0;
            if (xs > 1000) xs = 1000;
            /* Smooth S-curve controlled by contrast slope (180 = gentle, 238 = Velvia slide) */
            int d = xs - 500; /* -500..+500 */
            int k = (slope - 165) * 4; /* curve steepness */
            /* Cubic film toe & shoulder: y = xs + k * d * (250000 - d*d) / 1.25e8 */
            int d2 = (d * d) / 1000; /* 0..250 */
            int s_add = (k * d * (250 - d2)) / 250000;
            int y = xs + s_add;
            /* Soft film shoulder roll-off above 820 so highlights stay creamy */
            if (y > 820) y = 820 + ((y - 820) * 180) / (180 + (y - 820) / 2);
            if (y < 0) y = 0;
            if (y > 1000) y = 1000;
            int out = blk + ((wht - blk) * y) / 1000;
            lut[ch][i] = clamp_u8(out);
        }
    }
}

/* User-configurable Darkroom multipliers (set from PAGE_FILM_SET, 100 = default 1.0x) */
static int g_mfilm_grain_pct = 100;
static int g_mfilm_hal_pct   = 100;

/* Fast O(1)-per-pixel separable box blur pass on 8-bit map (pure integer) */
static void mfilm_box_blur(uint8_t *src, uint8_t *tmp, int w, int h, int rad) {
    if (rad <= 0 || w <= 1 || h <= 1) return;
    /* Horizontal pass: src -> tmp */
    for (int y = 0; y < h; y++) {
        const uint8_t *srow = &src[y * w];
        uint8_t *trow = &tmp[y * w];
        int acc = 0, cnt = 0;
        for (int k = 0; k <= rad && k < w; k++) { acc += srow[k]; cnt++; }
        for (int x = 0; x < w; x++) {
            trow[x] = (uint8_t)(acc / cnt);
            int nx = x + rad + 1;
            if (nx < w) { acc += srow[nx]; cnt++; }
            int ox = x - rad;
            if (ox >= 0) { acc -= srow[ox]; cnt--; }
        }
    }
    /* Vertical pass: tmp -> src */
    for (int x = 0; x < w; x++) {
        int acc = 0, cnt = 0;
        for (int k = 0; k <= rad && k < h; k++) { acc += tmp[k * w + x]; cnt++; }
        for (int y = 0; y < h; y++) {
            src[y * w + x] = (uint8_t)(acc / cnt);
            int ny = y + rad + 1;
            if (ny < h) { acc += tmp[ny * w + x]; cnt++; }
            int oy = y - rad;
            if (oy >= 0) { acc -= tmp[oy * w + x]; cnt--; }
        }
    }
}

/* Apply M-Film colour science, 2-tier physically-modeled film halation, and organic grain */
static void mfilm_apply_look_rgb(uint8_t *rgb, int w, int h, int stock_idx,
                                 void (*cb)(int stage, int pct)) {
    if (stock_idx <= 0 || stock_idx >= MFILM_TOTAL_LOOKS) return;
    const MFilmLook *lk = (stock_idx >= 17)
                          ? (g_custom_look_used[stock_idx - 17] ? &g_custom_looks[stock_idx - 17] : &MFILM_LOOKS[0])
                          : &MFILM_LOOKS[stock_idx];
    uint8_t lut[3][256];
    mfilm_build_luts(lk, lut);

    /* Stage 1 (Developer): Physically-modeled 35mm film base halation (~125um base bounce on 36mm frame)
     *   - Quadratic highlight energy above hal_thr so ONLY genuinely clipped light sources glow (no wall/curtain bleed)
     *   - hal_in : tight hot scarlet rim hugging clipped cores (~0.5% frame width, ~12-16px @ 2736px)
     *   - hal_out: smooth deep ruby-crimson outer scatter (~1.1-1.5% frame width, ~30-40px @ 2736px)
     * Composited AFTER the film tone curve (screen-blended) so dark shadows ignite with genuine
     * CineStill 800T ruby halation while clipped white light cores remain crisp pure white! */
    if (cb) cb(1, 35);
    static uint8_t hal_in[360 * 240];
    static uint8_t hal_out[360 * 240];
    static uint8_t hal_tmp[360 * 240];
    int eff_hal_str = (lk->hal_str * g_mfilm_hal_pct) / 100;
    int hshift = (w > 1440 || h > 960) ? 3 : 2;
    int hw = w >> hshift, hh = h >> hshift;
    int hal_ready = 0;

    if (eff_hal_str > 0 && hw > 1 && hh > 1 && hw * hh <= (int)sizeof(hal_in)) {
        int thr = lk->hal_thr;
        int cell = 1 << hshift;
        int step = (cell >= 8) ? 2 : 1; /* 16-sample pool per cell so crisp point lights are never missed */
        int denom = 256 - thr;
        if (denom < 1) denom = 1;
        for (int y = 0; y < hh; y++) {
            int y0 = y << hshift;
            for (int x = 0; x < hw; x++) {
                int x0 = x << hshift;
                int max_pk = 0;
                for (int sy = 0; sy < cell; sy += step) {
                    const uint8_t *row = &rgb[(y0 + sy) * w * 3];
                    for (int sx = 0; sx < cell; sx += step) {
                        const uint8_t *p = &row[(x0 + sx) * 3];
                        int r = p[0], g = p[1], b = p[2];
                        int mx = (r > g) ? ((r > b) ? r : b) : ((g > b) ? g : b);
                        int lum = (r * 77 + g * 150 + b * 29) >> 8;
                        /* Weight luminance strongly so saturated colored objects never glow — only clipped lights! */
                        int pk = (mx + lum * 2) / 3;
                        if (pk > max_pk) max_pk = pk;
                    }
                }
                int ex = max_pk - thr;
                uint8_t val = 0;
                if (ex > 0) {
                    int lin = (ex * 255) / denom;
                    if (lin > 255) lin = 255;
                    val = (uint8_t)((lin * lin) >> 8); /* Quadratic energy: crisp clipped lights only */
                }
                hal_in[y * hw + x] = val;
                hal_out[y * hw + x] = val;
            }
        }
        /* Tight inner crimson-scarlet rim (1 pass r=1 from raw mask -> ~10-12px crisp rim @ 2736px) */
        mfilm_box_blur(hal_in, hal_tmp, hw, hh, 1);

        /* Soft outer deep-ruby emulsion scatter (2 passes r=2 from raw mask -> ~28-32px max radius @ 2736px) */
        mfilm_box_blur(hal_out, hal_tmp, hw, hh, 2);
        mfilm_box_blur(hal_out, hal_tmp, hw, hh, 2);
        hal_ready = 1;
    }

    /* Stage 2 (Stop Bath): 3x3 Color Matrix + Saturation + LUT + Post-LUT Screen-Blended Halation + Organic Grain */
    if (cb) cb(2, 60);
    uint32_t rng = 0x9E3779B9u ^ (uint32_t)(stock_idx * 2654435761u);
    int gamp = (lk->grain_amp * g_mfilm_grain_pct) / 100;
    int sat  = lk->sat;
    int hr_in = lk->hal_rgb[0], hg_in = lk->hal_rgb[1], hb_in = lk->hal_rgb[2];
    int hr_out = hr_in, hg_out = hg_in >> 2, hb_out = hb_in >> 1;
    int cell_mask = (1 << hshift) - 1;

    for (int y = 0; y < h; y++) {
        uint8_t *p = &rgb[y * w * 3];
        int hy0 = y >> hshift;
        int hy1 = (hy0 + 1 < hh) ? (hy0 + 1) : (hh - 1);
        int fy = (y & cell_mask) << (8 - hshift);
        int ify = 256 - fy;
        const uint8_t *hi_r0 = hal_ready ? &hal_in[hy0 * hw] : NULL;
        const uint8_t *hi_r1 = hal_ready ? &hal_in[hy1 * hw] : NULL;
        const uint8_t *ho_r0 = hal_ready ? &hal_out[hy0 * hw] : NULL;
        const uint8_t *ho_r1 = hal_ready ? &hal_out[hy1 * hw] : NULL;

        for (int x = 0; x < w; x++, p += 3) {
            int r = p[0], g = p[1], b = p[2];
            if (lk->is_mono) {
                int lum = (r * lk->mono[0] + g * lk->mono[1] + b * lk->mono[2]) / 100;
                int v = lut[0][clamp_u8(lum)];
                if (hal_ready) {
                    int hx0 = x >> hshift;
                    int hx1 = (hx0 + 1 < hw) ? (hx0 + 1) : (hw - 1);
                    int fx = (x & cell_mask) << (8 - hshift);
                    int ifx = 256 - fx;
                    int go = (((ho_r0[hx0] * ifx + ho_r0[hx1] * fx) >> 8) * ify +
                              ((ho_r1[hx0] * ifx + ho_r1[hx1] * fx) >> 8) * fy) >> 8;
                    int glow = (go * eff_hal_str) >> 8;
                    if (glow > 0) v = clamp_u8(v + (((255 - v) * glow) >> 8));
                }
                if (gamp > 0) {
                    int n = (int)(mfilm_xorshift(&rng) & 255u) - 128;
                    int mid = 256 - ((v > 128 ? v - 128 : 128 - v) << 1);
                    v = clamp_u8(v + ((n * gamp * (mid + 80)) >> 15));
                }
                p[0] = p[1] = p[2] = (uint8_t)v;
            } else {
                /* 3x3 subtle film dye crossover matrix */
                int mr = (lk->mat[0] * r + lk->mat[1] * g + lk->mat[2] * b) / 1000;
                int mg = (lk->mat[3] * r + lk->mat[4] * g + lk->mat[5] * b) / 1000;
                int mb = (lk->mat[6] * r + lk->mat[7] * g + lk->mat[8] * b) / 1000;
                /* Saturation in luma space */
                if (sat != 1000) {
                    int lum = (mr * 77 + mg * 150 + mb * 29) >> 8;
                    mr = lum + ((mr - lum) * sat) / 1000;
                    mg = lum + ((mg - lum) * sat) / 1000;
                    mb = lum + ((mb - lum) * sat) / 1000;
                }
                /* Per-channel S-curve + base fog + paper white */
                r = lut[0][clamp_u8(mr)];
                g = lut[1][clamp_u8(mg)];
                b = lut[2][clamp_u8(mb)];

                /* 2-Tier Bilinear Screen-Blended Film Halation (inner scarlet rim + outer deep ruby aura) */
                if (hal_ready) {
                    int hx0 = x >> hshift;
                    int hx1 = (hx0 + 1 < hw) ? (hx0 + 1) : (hw - 1);
                    int fx = (x & cell_mask) << (8 - hshift);
                    int ifx = 256 - fx;
                    int gi = (((hi_r0[hx0] * ifx + hi_r0[hx1] * fx) >> 8) * ify +
                              ((hi_r1[hx0] * ifx + hi_r1[hx1] * fx) >> 8) * fy) >> 8;
                    int go = (((ho_r0[hx0] * ifx + ho_r0[hx1] * fx) >> 8) * ify +
                              ((ho_r1[hx0] * ifx + ho_r1[hx1] * fx) >> 8) * fy) >> 8;
                    if (gi > 1 || go > 1) {
                        int si = (gi * eff_hal_str) >> 7; if (si > 255) si = 255;
                        int so = (go * eff_hal_str) >> 7; if (so > 255) so = 255;
                        int gr = ((si * hr_in) >> 8) + ((so * hr_out) >> 8);
                        int gg = ((si * hg_in) >> 8) + ((so * hg_out) >> 8);
                        int gb = ((si * hb_in) >> 8) + ((so * hb_out) >> 8);
                        if (gr > 255) gr = 255;
                        if (gg > 255) gg = 255;
                        if (gb > 255) gb = 255;
                        /* Screen blend: blooms vividly into dark shadows while preserving crisp white light cores;
                         * on cinema red-halation stocks only, gently suppress blue flare in darker pixels so cool LEDs
                         * glow scarlet-orange instead of magenta, while NEVER yellowing bright overcast daylight skies! */
                        if (eff_hal_str >= 60 && hr_in > (hb_in << 2) && r < 205 && g < 205 && b < 210) {
                            b -= (b * gr) >> 9;
                            if (b < 0) b = 0;
                        }
                        r = r + (((255 - r) * gr) >> 8);
                        g = g + (((255 - g) * gg) >> 8);
                        b = b + (((255 - b) * gb) >> 8);
                    }
                }

                /* Midtone-weighted luminance film grain */
                if (gamp > 0) {
                    int lum = (r * 77 + g * 150 + b * 29) >> 8;
                    int n = (int)(mfilm_xorshift(&rng) & 255u) - 128;
                    int mid = 256 - ((lum > 128 ? lum - 128 : 128 - lum) << 1);
                    int gn = (n * gamp * (mid + 80)) >> 15;
                    r = clamp_u8(r + gn);
                    g = clamp_u8(g + gn);
                    b = clamp_u8(b + gn);
                }
                p[0] = (uint8_t)r;
                p[1] = (uint8_t)g;
                p[2] = (uint8_t)b;
            }
        }
    }
}

/* Fast in-place 2x2 box-filter downscale (for Print Size = Small: 1368x912 -> 684x456) */
static void mfilm_downscale_half_rgb(uint8_t *rgb, int *pw, int *ph) {
    int w = *pw, h = *ph;
    int nw = w >> 1, nh = h >> 1;
    if (nw < 16 || nh < 16) return;
    for (int y = 0; y < nh; y++) {
        const uint8_t *r0 = &rgb[(y * 2) * w * 3];
        const uint8_t *r1 = &rgb[(y * 2 + 1) * w * 3];
        uint8_t *dst = &rgb[y * nw * 3];
        for (int x = 0; x < nw; x++) {
            const uint8_t *p00 = &r0[(x * 2) * 3];
            const uint8_t *p10 = &r0[(x * 2 + 1) * 3];
            const uint8_t *p01 = &r1[(x * 2) * 3];
            const uint8_t *p11 = &r1[(x * 2 + 1) * 3];
            dst[x * 3 + 0] = (uint8_t)((p00[0] + p10[0] + p01[0] + p11[0] + 2) >> 2);
            dst[x * 3 + 1] = (uint8_t)((p00[1] + p10[1] + p01[1] + p11[1] + 2) >> 2);
            dst[x * 3 + 2] = (uint8_t)((p00[2] + p10[2] + p01[2] + p11[2] + 2) >> 2);
        }
    }
    *pw = nw;
    *ph = nh;
}

/* Extract EXIF ASCII date ("YYYY:MM:DD ") from JPEG header -> "'YY MM DD" (fallback: CLOCK_REALTIME) */
static void mfilm_extract_exif_date(const uint8_t *jbuf, uint32_t jlen, char out[10]) {
    uint32_t lim = (jlen > 12288u) ? 12288u : jlen;
    for (uint32_t i = 0; i + 11u <= lim; i++) {
        if ((jbuf[i] == '2' || jbuf[i] == '1') &&
            jbuf[i+1] >= '0' && jbuf[i+1] <= '9' &&
            jbuf[i+2] >= '0' && jbuf[i+2] <= '9' &&
            jbuf[i+3] >= '0' && jbuf[i+3] <= '9' &&
            jbuf[i+4] == ':' &&
            jbuf[i+5] >= '0' && jbuf[i+5] <= '1' &&
            jbuf[i+6] >= '0' && jbuf[i+6] <= '9' &&
            jbuf[i+7] == ':' &&
            jbuf[i+8] >= '0' && jbuf[i+8] <= '3' &&
            jbuf[i+9] >= '0' && jbuf[i+9] <= '9' &&
            jbuf[i+10] == ' ') {
            out[0] = '\'';
            out[1] = (char)jbuf[i+2];
            out[2] = (char)jbuf[i+3];
            out[3] = ' ';
            out[4] = (char)jbuf[i+5];
            out[5] = (char)jbuf[i+6];
            out[6] = ' ';
            out[7] = (char)jbuf[i+8];
            out[8] = (char)jbuf[i+9];
            out[9] = 0;
            return;
        }
    }
    /* Fallback: CLOCK_REALTIME -> civil YYYY-MM-DD (Howard Hinnant integer algorithm) */
    int yy = 26, mm = 12, dd = 2;
#ifndef HOST_PREVIEW
    struct { long sec; long nsec; } ts = {0, 0};
    if (sc2(SYS_CLOCK_GETTIME, 0, (long)&ts) == 0 && ts.sec > 946684800L) {
        int32_t z = (int32_t)(ts.sec / 86400L) + 719468;
        int32_t era = (z >= 0 ? z : z - 146096) / 146097;
        uint32_t doe = (uint32_t)(z - era * 146097);
        uint32_t yoe = (doe - doe/1460u + doe/36524u - doe/146096u) / 365u;
        int32_t y = (int32_t)yoe + era * 400;
        uint32_t doy = doe - (365u * yoe + yoe/4u - yoe/100u);
        uint32_t mp = (5u * doy + 2u) / 153u;
        dd = (int)(doy - (153u * mp + 2u) / 5u + 1u);
        mm = (int)(mp < 10u ? mp + 3u : mp - 9u);
        y += (mm <= 2);
        yy = y % 100;
    }
#endif
    out[0] = '\'';
    out[1] = (char)('0' + (yy / 10) % 10);
    out[2] = (char)('0' + (yy % 10));
    out[3] = ' ';
    out[4] = (char)('0' + (mm / 10) % 10);
    out[5] = (char)('0' + (mm % 10));
    out[6] = ' ';
    out[7] = (char)('0' + (dd / 10) % 10);
    out[8] = (char)('0' + (dd % 10));
    out[9] = 0;
}

/* Burn authentic 7-segment compact-camera quartz date stamp ("'26 12 02") onto bottom-right of print */
static void mfilm_stamp_date_rgb(uint8_t *rgb, int w, int h, const char *s) {
    if (!s || !s[0] || w < 160 || h < 120) return;
    /* Compact 5x7 dot-matrix LED glyphs for '0'..'9' and '\'' */
    static const uint8_t dglyph[11][7] = {
        {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, /* 0 */
        {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, /* 1 */
        {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}, /* 2 */
        {0x1F,0x02,0x04,0x06,0x01,0x11,0x0E}, /* 3 */
        {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, /* 4 */
        {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, /* 5 */
        {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, /* 6 */
        {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, /* 7 */
        {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, /* 8 */
        {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, /* 9 */
        {0x0C,0x0C,0x04,0x08,0x00,0x00,0x00}  /* ' */
    };
    int sc = h / 220;
    if (sc < 2) sc = 2;
    if (sc > 10) sc = 10;
    int slen = 0;
    while (s[slen]) slen++;
    int cw = 6 * sc;
    int tw = slen * cw - sc;
    int th = 7 * sc;
    int x0 = w - tw - (w / 22);
    int y0 = h - th - (h / 18);
    if (x0 < 8 || y0 < 8) return;

    for (int ci = 0; ci < slen; ci++) {
        char ch = s[ci];
        int gi = -1;
        if (ch >= '0' && ch <= '9') gi = ch - '0';
        else if (ch == '\'') gi = 10;
        if (gi < 0) continue;
        int gx = x0 + ci * cw;
        for (int r = 0; r < 7; r++) {
            uint8_t bits = dglyph[gi][r];
            for (int c = 0; c < 5; c++) {
                if (!(bits & (0x10u >> c))) continue;
                int px0 = gx + c * sc;
                int py0 = y0 + r * sc;
                /* Soft warm quartz-LED outer bloom + bright core */
                for (int dy = -sc / 2; dy < sc + sc / 2; dy++) {
                    int py = py0 + dy;
                    if (py < 0 || py >= h) continue;
                    for (int dx = -sc / 2; dx < sc + sc / 2; dx++) {
                        int px = px0 + dx;
                        if (px < 0 || px >= w) continue;
                        uint8_t *p = &rgb[(py * w + px) * 3];
                        int is_core = (dx >= 0 && dx < sc && dy >= 0 && dy < sc);
                        if (is_core) {
                            /* Bright vintage orange-amber LED core */
                            p[0] = clamp_u8((p[0] * 36 + 255 * 220) >> 8);
                            p[1] = clamp_u8((p[1] * 36 + 148 * 220) >> 8);
                            p[2] = clamp_u8((p[2] * 36 + 48 * 220) >> 8);
                        } else {
                            /* Soft red-orange halation halo on film emulsion */
                            p[0] = clamp_u8(p[0] + 64);
                            p[1] = clamp_u8(p[1] + 22);
                            p[2] = clamp_u8(p[2] + 4);
                        }
                    }
                }
            }
        }
    }
}

/* ---- 3. Freestanding Pure-Integer 4:2:0 Baseline JPEG Encoder (adapted from M-Film fos_jpeg.c) ---- */
static const uint8_t JENC_STD_Q[2][64] = {
    { 16,11,10,16,24,40,51,61, 12,12,14,19,26,58,60,55, 14,13,16,24,40,57,69,56,
      14,17,22,29,51,87,80,62, 18,22,37,56,68,109,103,77, 24,35,55,64,81,104,113,92,
      49,64,78,87,103,121,120,101, 72,92,95,98,112,100,103,99 },
    { 17,18,24,47,99,99,99,99, 18,21,26,66,99,99,99,99, 24,26,56,99,99,99,99,99,
      47,66,99,99,99,99,99,99, 99,99,99,99,99,99,99,99, 99,99,99,99,99,99,99,99,
      99,99,99,99,99,99,99,99, 99,99,99,99,99,99,99,99 }
};
static const uint8_t JENC_DC_BITS[2][16] = {
    {0,1,5,1,1,1,1,1,1,0,0,0,0,0,0,0},
    {0,3,1,1,1,1,1,1,1,1,1,0,0,0,0,0}
};
static const uint8_t JENC_DC_VALS[12] = {0,1,2,3,4,5,6,7,8,9,10,11};
static const uint8_t JENC_AC_BITS[2][16] = {
    {0,2,1,3,3,2,4,3,5,5,4,4,0,0,1,0x7d},
    {0,2,1,2,4,4,3,4,7,5,4,4,0,1,2,0x77}
};
static const uint8_t JENC_AC_VALS[2][162] = {
    { 0x01,0x02,0x03,0x00,0x04,0x11,0x05,0x12,0x21,0x31,0x41,0x06,0x13,0x51,0x61,0x07,
      0x22,0x71,0x14,0x32,0x81,0x91,0xa1,0x08,0x23,0x42,0xb1,0xc1,0x15,0x52,0xd1,0xf0,
      0x24,0x33,0x62,0x72,0x82,0x09,0x0a,0x16,0x17,0x18,0x19,0x1a,0x25,0x26,0x27,0x28,
      0x29,0x2a,0x34,0x35,0x36,0x37,0x38,0x39,0x3a,0x43,0x44,0x45,0x46,0x47,0x48,0x49,
      0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,0x69,
      0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x83,0x84,0x85,0x86,0x87,0x88,0x89,
      0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,
      0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,0xc4,0xc5,
      0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,0xe1,0xe2,
      0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf1,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,
      0xf9,0xfa },
    { 0x00,0x01,0x02,0x03,0x11,0x04,0x05,0x21,0x31,0x06,0x12,0x41,0x51,0x07,0x61,0x71,
      0x13,0x22,0x32,0x81,0x08,0x14,0x42,0x91,0xa1,0xb1,0xc1,0x09,0x23,0x33,0x52,0xf0,
      0x15,0x62,0x72,0xd1,0x0a,0x16,0x24,0x34,0xe1,0x25,0xf1,0x17,0x18,0x19,0x1a,0x26,
      0x27,0x28,0x29,0x2a,0x35,0x36,0x37,0x38,0x39,0x3a,0x43,0x44,0x45,0x46,0x47,0x48,
      0x49,0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,
      0x69,0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x82,0x83,0x84,0x85,0x86,0x87,
      0x88,0x89,0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,
      0xa6,0xa7,0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,
      0xc4,0xc5,0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,
      0xe2,0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,
      0xf9,0xfa }
};

typedef struct {
    int fd;
    uint8_t  buf[4096];
    int      bp;
    uint32_t bitbuf;
    int      bitcnt;
    uint8_t  qt[2][64];
    uint16_t dc_code[2][12], ac_code[2][256];
    uint8_t  dc_len[2][12],  ac_len[2][256];
    int      dc_prev[3];
} JEnc;

static void jenc_flush(JEnc *e) {
    if (e->bp > 0) {
        write_all(e->fd, e->buf, (uint32_t)e->bp);
        e->bp = 0;
    }
}
static inline void jenc_byte(JEnc *e, uint8_t b) {
    e->buf[e->bp++] = b;
    if (e->bp == (int)sizeof(e->buf)) jenc_flush(e);
}
static void jenc_bytes(JEnc *e, const void *p, int n) {
    const uint8_t *s = (const uint8_t *)p;
    for (int i = 0; i < n; i++) jenc_byte(e, s[i]);
}
static inline void jenc_bits(JEnc *e, uint32_t v, int n) {
    e->bitbuf = (e->bitbuf << n) | (v & ((1u << n) - 1u));
    e->bitcnt += n;
    while (e->bitcnt >= 8) {
        e->bitcnt -= 8;
        uint8_t b = (uint8_t)(e->bitbuf >> e->bitcnt);
        jenc_byte(e, b);
        if (b == 0xFFu) jenc_byte(e, 0x00u);
    }
}

static void jenc_build_huff(const uint8_t bits[16], const uint8_t *vals, uint16_t *codes, uint8_t *lens) {
    uint16_t code = 0;
    int k = 0;
    for (int l = 1; l <= 16; l++) {
        for (int i = 0; i < bits[l - 1]; i++) {
            uint8_t sym = vals[k++];
            codes[sym] = code++;
            lens[sym] = (uint8_t)l;
        }
        code <<= 1;
    }
}

/* Pure-integer LLM/AAN 8x8 forward DCT (fixed-point, zero FPU!) */
static void jenc_fdct(int32_t d[64]) {
    /* 1D DCT scaled by 13-bit trig constants */
    static const int32_t C1=8035, C2=7568, C3=6811, C4=5793, C5=4551, C6=3135, C7=1598;
    int32_t tmp[64];
    for (int r = 0; r < 8; r++) {
        int32_t *x = &d[r * 8];
        int32_t s0=x[0]+x[7], s1=x[1]+x[6], s2=x[2]+x[5], s3=x[3]+x[4];
        int32_t d0=x[0]-x[7], d1=x[1]-x[6], d2=x[2]-x[5], d3=x[3]-x[4];
        int32_t t0=s0+s3, t1=s1+s2, t2=s0-s3, t3=s1-s2;
        tmp[r*8+0] = ((t0 + t1) * C4 + 4096) >> 13;
        tmp[r*8+4] = ((t0 - t1) * C4 + 4096) >> 13;
        tmp[r*8+2] = (t2 * C2 + t3 * C6 + 4096) >> 13;
        tmp[r*8+6] = (t2 * C6 - t3 * C2 + 4096) >> 13;
        tmp[r*8+1] = (d0 * C1 + d1 * C3 + d2 * C5 + d3 * C7 + 4096) >> 13;
        tmp[r*8+3] = (d0 * C3 - d1 * C7 - d2 * C1 - d3 * C5 + 4096) >> 13;
        tmp[r*8+5] = (d0 * C5 - d1 * C1 + d2 * C7 + d3 * C3 + 4096) >> 13;
        tmp[r*8+7] = (d0 * C7 - d1 * C5 + d2 * C3 - d3 * C1 + 4096) >> 13;
    }
    for (int c = 0; c < 8; c++) {
        int32_t x0=tmp[0*8+c], x1=tmp[1*8+c], x2=tmp[2*8+c], x3=tmp[3*8+c];
        int32_t x4=tmp[4*8+c], x5=tmp[5*8+c], x6=tmp[6*8+c], x7=tmp[7*8+c];
        int32_t s0=x0+x7, s1=x1+x6, s2=x2+x5, s3=x3+x4;
        int32_t d0=x0-x7, d1=x1-x6, d2=x2-x5, d3=x3-x4;
        int32_t t0=s0+s3, t1=s1+s2, t2=s0-s3, t3=s1-s2;
        d[0*8+c] = ((t0 + t1) * C4 + 16384) >> 15;
        d[4*8+c] = ((t0 - t1) * C4 + 16384) >> 15;
        d[2*8+c] = (t2 * C2 + t3 * C6 + 16384) >> 15;
        d[6*8+c] = (t2 * C6 - t3 * C2 + 16384) >> 15;
        d[1*8+c] = (d0 * C1 + d1 * C3 + d2 * C5 + d3 * C7 + 16384) >> 15;
        d[3*8+c] = (d0 * C3 - d1 * C7 - d2 * C1 - d3 * C5 + 16384) >> 15;
        d[5*8+c] = (d0 * C5 - d1 * C1 + d2 * C7 + d3 * C3 + 16384) >> 15;
        d[7*8+c] = (d0 * C7 - d1 * C5 + d2 * C3 - d3 * C1 + 16384) >> 15;
    }
}

static inline int jenc_cat(int v) {
    if (v < 0) v = -v;
    int c = 0;
    while (v > 0) { c++; v >>= 1; }
    return c;
}

static void jenc_encode_block(JEnc *e, int32_t blk[64], int ci, int ti) {
    jenc_fdct(blk);
    int q[64];
    for (int i = 0; i < 64; i++) {
        int zi = MFILM_ZZ[i];
        int qv = (int)e->qt[ti][i];
        int v = blk[zi];
        q[i] = (v >= 0) ? ((v + (qv >> 1)) / qv) : -(((-v) + (qv >> 1)) / qv);
    }
    int diff = q[0] - e->dc_prev[ci];
    e->dc_prev[ci] = q[0];
    int cat = jenc_cat(diff);
    if (cat > 11) cat = 11;
    jenc_bits(e, e->dc_code[ti][cat], e->dc_len[ti][cat]);
    if (cat > 0) jenc_bits(e, (uint32_t)(diff < 0 ? diff - 1 : diff), cat);

    int last = 63;
    while (last > 0 && q[last] == 0) last--;
    for (int i = 1; i <= last; ) {
        int run = 0;
        while (i <= last && q[i] == 0) { run++; i++; }
        while (run >= 16) {
            jenc_bits(e, e->ac_code[ti][0xF0], e->ac_len[ti][0xF0]);
            run -= 16;
        }
        int v = q[i++];
        int c = jenc_cat(v);
        if (c > 10) c = 10;
        int sym = (run << 4) | c;
        jenc_bits(e, e->ac_code[ti][sym], e->ac_len[ti][sym]);
        jenc_bits(e, (uint32_t)(v < 0 ? v - 1 : v), c);
    }
    if (last < 63) jenc_bits(e, e->ac_code[ti][0x00], e->ac_len[ti][0x00]);
}

static int jenc_write_rgb_jpeg(const char *path, const uint8_t *rgb, int w, int h, int quality) {
    long fd = sc3(SYS_OPEN, (long)path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return -1;
    static JEnc je;
    memset(&je, 0, sizeof(je));
    je.fd = (int)fd;

    int qscale = (quality < 50) ? (5000 / quality) : (200 - quality * 2);
    for (int t = 0; t < 2; t++) {
        for (int i = 0; i < 64; i++) {
            int v = (JENC_STD_Q[t][MFILM_ZZ[i]] * qscale + 50) / 100;
            if (v < 1) v = 1;
            if (v > 255) v = 255;
            je.qt[t][i] = (uint8_t)v;
        }
        jenc_build_huff(JENC_DC_BITS[t], JENC_DC_VALS, je.dc_code[t], je.dc_len[t]);
        jenc_build_huff(JENC_AC_BITS[t], JENC_AC_VALS[t], je.ac_code[t], je.ac_len[t]);
    }

    /* SOI + JFIF APP0 */
    static const uint8_t hdr0[] = {
        0xFF,0xD8, 0xFF,0xE0, 0x00,0x10, 'J','F','I','F',0, 1,1, 0, 0,1, 0,1, 0,0
    };
    jenc_bytes(&je, hdr0, sizeof(hdr0));

    /* DQT (2 tables) */
    for (int t = 0; t < 2; t++) {
        uint8_t dq[5] = {0xFF, 0xDB, 0x00, 0x43, (uint8_t)t};
        jenc_bytes(&je, dq, 5);
        jenc_bytes(&je, je.qt[t], 64);
    }

    /* SOF0 (4:2:0) */
    uint8_t sof[19] = {
        0xFF,0xC0, 0x00,0x11, 8, (uint8_t)(h>>8),(uint8_t)h, (uint8_t)(w>>8),(uint8_t)w, 3,
        1, 0x22, 0,  2, 0x11, 1,  3, 0x11, 1
    };
    jenc_bytes(&je, sof, sizeof(sof));

    /* DHT (DC0, AC0, DC1, AC1) */
    for (int t = 0; t < 2; t++) {
        uint8_t hd[5] = {0xFF, 0xC4, 0x00, 31, (uint8_t)t};
        jenc_bytes(&je, hd, 5);
        jenc_bytes(&je, JENC_DC_BITS[t], 16);
        jenc_bytes(&je, JENC_DC_VALS, 12);
        uint8_t ha[5] = {0xFF, 0xC4, 0x00, 181, (uint8_t)(0x10 | t)};
        jenc_bytes(&je, ha, 5);
        jenc_bytes(&je, JENC_AC_BITS[t], 16);
        jenc_bytes(&je, JENC_AC_VALS[t], 162);
    }

    /* SOS */
    static const uint8_t sos[14] = {
        0xFF,0xDA, 0x00,0x0C, 3, 1,0x00, 2,0x11, 3,0x11, 0,63,0
    };
    jenc_bytes(&je, sos, sizeof(sos));

    /* Encode 16x16 MCUs (4:2:0) */
    for (int my = 0; my < h; my += 16) {
        for (int mx = 0; mx < w; mx += 16) {
            int32_t yb[4][64], cbb[64], crb[64];
            for (int dy = 0; dy < 16; dy++) {
                int py = (my + dy < h) ? (my + dy) : (h - 1);
                const uint8_t *row = &rgb[py * w * 3];
                for (int dx = 0; dx < 16; dx++) {
                    int px = (mx + dx < w) ? (mx + dx) : (w - 1);
                    int r = row[px * 3 + 0], g = row[px * 3 + 1], b = row[px * 3 + 2];
                    int Y = ((77 * r + 150 * g + 29 * b) >> 8) - 128;
                    int bi = ((dy >> 3) << 1) | (dx >> 3);
                    yb[bi][(dy & 7) * 8 + (dx & 7)] = Y;
                }
            }
            for (int cy = 0; cy < 8; cy++) {
                for (int cx = 0; cx < 8; cx++) {
                    int r_sum = 0, g_sum = 0, b_sum = 0;
                    for (int sy = 0; sy < 2; sy++) {
                        int py = (my + cy * 2 + sy < h) ? (my + cy * 2 + sy) : (h - 1);
                        const uint8_t *row = &rgb[py * w * 3];
                        for (int sx = 0; sx < 2; sx++) {
                            int px = (mx + cx * 2 + sx < w) ? (mx + cx * 2 + sx) : (w - 1);
                            r_sum += row[px * 3 + 0];
                            g_sum += row[px * 3 + 1];
                            b_sum += row[px * 3 + 2];
                        }
                    }
                    int r = r_sum >> 2, g = g_sum >> 2, b = b_sum >> 2;
                    cbb[cy * 8 + cx] = ((-43 * r - 85 * g + 128 * b) >> 8);
                    crb[cy * 8 + cx] = ((128 * r - 107 * g - 21 * b) >> 8);
                }
            }
            for (int bi = 0; bi < 4; bi++) jenc_encode_block(&je, yb[bi], 0, 0);
            jenc_encode_block(&je, cbb, 1, 1);
            jenc_encode_block(&je, crb, 2, 1);
        }
    }
    if (je.bitcnt > 0) jenc_bits(&je, 0x7Fu, 8 - je.bitcnt);
    jenc_byte(&je, 0xFFu);
    jenc_byte(&je, 0xD9u);
    jenc_flush(&je);
    sc1(SYS_CLOSE, fd);
    return 0;
}

#endif /* MFILM_DARKROOM_H */
