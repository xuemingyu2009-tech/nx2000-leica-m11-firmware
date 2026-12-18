/* Leica M11-P styled Film Simulation Shelf & NX2000 Hardware ISP Film Engine
 * Inspired by M-Film (HNGSeries/mfilm-canon-film-simulation), redesigned in pure
 * Leica M11-P minimalist obsidian / slate / Leica Red visual language. */

#ifndef LEICA_FILM_H
#define LEICA_FILM_H

#include "mfilm_darkroom.h"
#include "mfilm_tabs.h"
#include "mfilm_lenses.h"

enum {
    FILM_GRP_COLOUR = 0,
    FILM_GRP_SLIDE  = 1,
    FILM_GRP_BW     = 2,
    FILM_GRP_CINE   = 3,
    FILM_GRP_LOOKS  = 4,
    FILM_GRP_COUNT  = 5
};

typedef struct {
    uint8_t  group;
    uint8_t  is_bw;
    uint16_t iso_num;
    int8_t   iso_1ev;     /* 0x64 index (1=100,2=200,3=400,4=800,5=1600,6=3200), 0=keep */
    int8_t   iso_1_3ev;   /* 0x6c index (1=100,4=200,7=400,10=800,13=1600,16=3200), 0=keep */
    int8_t   pw_type;     /* 0xb8 APPPREF_EFFECT_PW_TYPE (0=Std,1=Viv,2=Port,3=Land,4=For,5=Ret,6=Cool,7=Calm,8=Classic B&W) */
    int8_t   sat;         /* -4..+4 -> 0xec + pw*4 */
    int8_t   sharp;       /* -4..+4 -> 0x11c + pw*4 */
    int8_t   cont;        /* -4..+4 -> 0x14c + pw*4 */
    int8_t   wb_type;     /* -1=keep, 0=AWB, 1=Daylight, 2=Cloudy, 6=Tungsten */
    uint32_t body_col;    /* Main canister label color (0xFFRRGGBB) */
    uint32_t band_col;    /* Top & bottom stripe color */
    uint32_t trim_col;    /* Secondary thin accent line */
    uint32_t ink_col;     /* Label typography color */
    uint32_t badge_col;   /* Accent color for tile & LiveView badge */
    const char *brand;
    const char *name;
    const char *can_line1;
    const char *can_num;
    const char *code;
    const char *process;
    const char *recipe;
    const char *desc;
} FilmStock;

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
static uint32_t g_clook_ver = 0;

#ifdef HOST_PREVIEW
#define FILM_LOOKS_CFG_PATH "/tmp/m11_looks_demo.cfg"
#else
#define FILM_LOOKS_CFG_PATH "/mnt/mmc/M11-LOOKS.CFG"
#endif
#define FILM_LOOKS_VER_PATH "/tmp/m11_looks_ver"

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

static void film_custom_looks_sync_stock(int slot);

static void film_custom_looks_load(void) {
#ifdef HOST_PREVIEW
    FILE *f = fopen(FILM_LOOKS_CFG_PATH, "rb");
    if (!f) return;
    char buf[2048];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
#else
    long fd = sc3(SYS_OPEN, (long)FILM_LOOKS_CFG_PATH, O_RDONLY, 0);
    if (fd < 0) return;
    char buf[2048];
    long n = sc3(SYS_READ, fd, (long)buf, (long)(sizeof(buf) - 1));
    sc1(SYS_CLOSE, fd);
    if (n <= 0) return;
#endif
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
                film_custom_looks_sync_stock(slot);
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
#ifdef HOST_PREVIEW
    FILE *f = fopen(FILM_LOOKS_CFG_PATH, "wb");
    if (f) { fwrite(buf, 1, (size_t)str_len(buf), f); fclose(f); }
#else
    long fd = sc3(SYS_OPEN, (long)FILM_LOOKS_CFG_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        write_all((int)fd, buf, (uint32_t)str_len(buf));
        sc1(SYS_CLOSE, fd);
    }
#endif
}

static int film_custom_looks_poll_reload(void) {
#ifdef HOST_PREVIEW
    return 0;
#else
    long fd = sc3(SYS_OPEN, (long)FILM_LOOKS_VER_PATH, O_RDONLY, 0);
    if (fd < 0) return 0;
    char b[24];
    long n = sc3(SYS_READ, fd, (long)b, (long)(sizeof(b) - 1));
    sc1(SYS_CLOSE, fd);
    if (n <= 0) return 0;
    b[n] = 0;
    uint32_t v = 0;
    for (int i = 0; b[i] >= '0' && b[i] <= '9'; i++) v = v * 10u + (uint32_t)(b[i] - '0');
    if (v != g_clook_ver) {
        g_clook_ver = v;
        film_custom_looks_load();
        return 1;
    }
    return 0;
#endif
}

static FilmStock FILM_STOCKS[MFILM_TOTAL_LOOKS] = {
    /* 0: Digital Standard (OFF) */
    {
        FILM_GRP_COLOUR, 0, 0, 0, 0,
        0, 0, 0, 0, 0,
        0xFF282D34u, 0xFFE2001Au, 0xFF8C96A0u, 0xFFF4F6F8u, 0xFF7D868Fu,
        "LEICA", "Standard (Off)", "LEICA", "STD", "OFF", "DIGITAL", "NEUTRAL ISP",
        "Neutral digital profile, film simulation off"
    },
    /* 1: Kodak Portra 400 */
    {
        FILM_GRP_COLOUR, 0, 400, 3, 7,
        2, -1, -1, -1, 1,
        0xFFECE6D8u, 0xFFE69620u, 0xFFD04A18u, 0xFF1A1C1Eu, 0xFFE69620u,
        "KODAK", "Portra 400", "PORTRA", "400", "P400", "C-41", "PORTRAIT / DAY",
        "Soft warm skin, gentle highlights"
    },
    /* 2: Kodak Gold 200 */
    {
        FILM_GRP_COLOUR, 0, 200, 2, 4,
        5, 1, -1, 0, 2,
        0xFFE4AE1Eu, 0xFFC22622u, 0xFF202226u, 0xFF181A1Cu, 0xFFE4AE1Eu,
        "KODAK", "Gold 200", "GOLD", "200", "G200", "C-41", "RETRO / WARM",
        "Golden hour warmth, all day long"
    },
    /* 3: Kodak Ektar 100 */
    {
        FILM_GRP_COLOUR, 0, 100, 1, 1,
        1, 2, 1, 1, 1,
        0xFFB41C24u, 0xFF781218u, 0xFFE6B428u, 0xFFF2C840u, 0xFFE2001Au,
        "KODAK", "Ektar 100", "EKTAR", "100", "E100", "C-41", "VIVID / DAY",
        "Punchy colour, ultra fine grain"
    },
    /* 4: Fujicolor Superia 400 */
    {
        FILM_GRP_COLOUR, 0, 400, 3, 7,
        4, 1, 0, 0, 0,
        0xFF1E7E46u, 0xFFECEFEAu, 0xFFD42428u, 0xFFF4F6F8u, 0xFF34B86Au,
        "FUJIFILM", "Superia 400", "SUPERIA", "400", "S400", "C-41", "FOREST / AWB",
        "Green shadows, everyday snaps"
    },
    /* 5: Fujifilm Pro 400H */
    {
        FILM_GRP_COLOUR, 0, 400, 3, 7,
        7, -1, -1, -2, 0,
        0xFFDCE4DCu, 0xFF2A6E4Eu, 0xFF8AA496u, 0xFF1C2822u, 0xFF68B894u,
        "FUJIFILM", "Pro 400H", "PRO", "400H", "400H", "C-41", "CALM / PASTEL",
        "Airy pastels, fourth colour layer"
    },
    /* 6: Kodak Portra 800 */
    {
        FILM_GRP_COLOUR, 0, 800, 4, 10,
        2, 1, -2, 0, 2,
        0xFFE8DFCEu, 0xFFD9641Au, 0xFFF0B430u, 0xFF1A1C1Eu, 0xFFD9641Au,
        "KODAK", "Portra 800", "PORTRA", "800", "P800", "C-41", "PORTRAIT / WARM",
        "Low light portraits, warm grain"
    },
    /* 7: Fujichrome Velvia 50 */
    {
        FILM_GRP_SLIDE, 0, 50, 1, 1,
        1, 3, 1, 2, 1,
        0xFF185834u, 0xFFCC2A6Au, 0xFFE8B428u, 0xFFF4F6F8u, 0xFFD63878u,
        "FUJIFILM", "Velvia 50", "VELVIA", "50", "V50", "E-6", "VIVID+ / HIGH",
        "Rich slide colour, dramatic landscapes"
    },
    /* 8: Fujichrome Provia 100F */
    {
        FILM_GRP_SLIDE, 0, 100, 1, 1,
        3, 1, 1, 1, 1,
        0xFF284878u, 0xFF248454u, 0xFFDCE4ECu, 0xFFF4F6F8u, 0xFF4882C8u,
        "FUJIFILM", "Provia 100F", "PROVIA", "100F", "P100", "E-6", "LANDSCAPE / DAY",
        "Neutral slide, balanced crisp colour"
    },
    /* 9: Kodachrome 64 */
    {
        FILM_GRP_SLIDE, 0, 64, 1, 1,
        5, 2, 1, 2, 1,
        0xFFE4B01Cu, 0xFFCC2024u, 0xFF1A1C20u, 0xFF16181Cu, 0xFFE4B01Cu,
        "KODAK", "Kodachrome 64", "KR", "64", "K64", "K-14", "RETRO+ / DEEP",
        "Magazine colour of the 70s, deep reds"
    },
    /* 10: Kodak Ektachrome E100 */
    {
        FILM_GRP_SLIDE, 0, 100, 1, 1,
        6, 1, 1, 1, 0,
        0xFF34567Au, 0xFFE8B824u, 0xFFECEFF4u, 0xFFF4F6F8u, 0xFF5688B8u,
        "KODAK", "Ektachrome E100", "EKTA", "E100", "E100G", "E-6", "COOL / CRISP",
        "Clean cool highlights, modern slide"
    },
    /* 11: Kodak Tri-X 400 */
    {
        FILM_GRP_BW, 1, 400, 3, 7,
        8, 0, 1, 3, 0,
        0xFF1E2024u, 0xFFE8A41Cu, 0xFFF0F2F4u, 0xFFF4F6F8u, 0xFFD0D6DCu,
        "KODAK", "Tri-X 400", "TRI-X", "400", "TX400", "B&W", "CLASSIC / +3C",
        "Punchy contrast, iconic street B&W"
    },
    /* 12: Ilford HP5 Plus 400 */
    {
        FILM_GRP_BW, 1, 400, 3, 7,
        8, 0, 0, 1, 0,
        0xFFE4E6E8u, 0xFF1E2024u, 0xFFD62428u, 0xFF141618u, 0xFFF4F6F8u,
        "ILFORD", "HP5 Plus 400", "HP5+", "400", "HP5", "B&W", "CLASSIC / +1C",
        "Wide latitude, gritty documentary"
    },
    /* 13: Fujifilm Acros 100 */
    {
        FILM_GRP_BW, 1, 100, 1, 1,
        8, 0, 2, 2, 0,
        0xFF32363Cu, 0xFF181A1Eu, 0xFFA4ACB4u, 0xFFF4F6F8u, 0xFFA4ACB4u,
        "FUJIFILM", "Acros 100", "ACROS", "100", "ACROS", "B&W", "CLASSIC / FINE",
        "Fine grain, deep velvety blacks"
    },
    /* 14: Ilford Delta 3200 */
    {
        FILM_GRP_BW, 1, 3200, 6, 16,
        8, 0, -1, 2, 0,
        0xFF282A30u, 0xFF686E76u, 0xFFE68424u, 0xFFF4F6F8u, 0xFF969EA8u,
        "ILFORD", "Delta 3200", "DELTA", "3200", "D3200", "B&W", "CLASSIC / NIGHT",
        "Pushes into the dark, moody night B&W"
    },
    /* 15: CineStill 800T */
    {
        FILM_GRP_CINE, 0, 800, 4, 10,
        6, 1, -1, 1, 6,
        0xFF1C2E48u, 0xFFD4242Cu, 0xFF42A8D8u, 0xFFF4F6F8u, 0xFF42A8D8u,
        "CINESTILL", "CineStill 800T", "CINE", "800T", "800T", "ECN-2", "COOL / 3200K",
        "Tungsten cine film, night goes blue"
    },
    /* 16: CineStill 400T */
    {
        FILM_GRP_CINE, 0, 400, 3, 7,
        5, 0, -1, -1, 1,
        0xFF2C3E44u, 0xFFE49A28u, 0xFFD43228u, 0xFFF4F6F8u, 0xFFE49A28u,
        "CINESTILL", "CineStill 400T", "CINE", "400T", "400T", "ECN-2", "RETRO / DAY",
        "M-Film cine look, cool shadows"
    },
    /* 17..22: 6 User-Installable Leica Looks (transferred from iPhone Leica FOTOS App!) */
    { FILM_GRP_LOOKS, 0, 200, 0, 0, 5, 1, 0, 0, 0, 0xFF141820u, 0xFFD49B3Au, 0xFFE2001Au, 0xFFF4F6F8u, 0xFFD49B3Au, "LEICA", g_clook_name[0], "LEICA", g_clook_code[0], g_clook_code[0], "LOOK", "LEICA LOOK", g_clook_desc[0] },
    { FILM_GRP_LOOKS, 0, 200, 0, 0, 5, 0, 0, 1, 0, 0xFF141820u, 0xFF3E8E68u, 0xFFE2001Au, 0xFFF4F6F8u, 0xFF3E8E68u, "LEICA", g_clook_name[1], "LEICA", g_clook_code[1], g_clook_code[1], "LOOK", "LEICA LOOK", g_clook_desc[1] },
    { FILM_GRP_LOOKS, 1, 400, 0, 0, 8, 0, 0, 1, 0, 0xFF141820u, 0xFF9A8B78u, 0xFFE2001Au, 0xFFF4F6F8u, 0xFF9A8B78u, "LEICA", g_clook_name[2], "LEICA", g_clook_code[2], g_clook_code[2], "LOOK", "LEICA LOOK", g_clook_desc[2] },
    { FILM_GRP_LOOKS, 0, 200, 0, 0, 0, 0, 0, 0, 0, 0xFF141820u, 0xFFE2001Au, 0xFFE2001Au, 0xFFF4F6F8u, 0xFFE2001Au, "LEICA", g_clook_name[3], "LEICA", g_clook_code[3], g_clook_code[3], "LOOK", "LEICA LOOK", g_clook_desc[3] },
    { FILM_GRP_LOOKS, 0, 200, 0, 0, 0, 0, 0, 0, 0, 0xFF141820u, 0xFFE2001Au, 0xFFE2001Au, 0xFFF4F6F8u, 0xFFE2001Au, "LEICA", g_clook_name[4], "LEICA", g_clook_code[4], g_clook_code[4], "LOOK", "LEICA LOOK", g_clook_desc[4] },
    { FILM_GRP_LOOKS, 0, 200, 0, 0, 0, 0, 0, 0, 0, 0xFF141820u, 0xFFE2001Au, 0xFFE2001Au, 0xFFF4F6F8u, 0xFFE2001Au, "LEICA", g_clook_name[5], "LEICA", g_clook_code[5], g_clook_code[5], "LOOK", "LEICA LOOK", g_clook_desc[5] }
};

#define FILM_STOCK_COUNT MFILM_TOTAL_LOOKS

static const char *const FILM_GROUP_NAMES[FILM_GRP_COUNT] = {
    "COLOUR", "SLIDE", "B&W", "CINE", "LOOKS"
};

static void film_custom_looks_sync_stock(int slot) {
    if (slot < 0 || slot >= MFILM_CUSTOM_SLOTS) return;
    FilmStock *fs = &FILM_STOCKS[17 + slot];
    fs->is_bw = g_custom_looks[slot].is_mono;
    fs->band_col = g_clook_accent[slot];
    fs->badge_col = g_clook_accent[slot];
    fs->pw_type = g_custom_looks[slot].is_mono ? 8 : 5;
}

static int g_film_active_idx = 0;   /* 0 = No unfinished roll loaded, 1..N-1 = active roll stock */
static int g_film_browse_grp = 0;   /* Active shelf tab 0..3 */
static int g_film_browse_pos = 1;   /* Selected slot within current shelf */
static int g_film_box_iso    = 0;   /* Unused (film lab is 100% independent from camera ISO) */
static int g_film_anim_off   = 0;   /* Smooth carousel slide offset (-256..+256 fixed-point slots) */
static int g_dr_last_film_idx = 1;  /* Last developed stock index for DONE screen & Prints viewer */
static int g_dr_last_roll_num = 1;  /* Last developed roll number for Prints viewer */

/* ---- Film Lab Settings (persisted to /mnt/mmc/M11-FILM.CFG) ---- */
static int g_film_grain_lvl   = 2;  /* 0=Off, 1=Subtle, 2=Normal, 3=Heavy */
static int g_film_hal_lvl     = 1;  /* 0=Off, 1=Normal, 2=Strong */
static int g_film_blind_mode  = 0;  /* 0=Allow 1s Q-View preview on film page; 1=Blind mode (Q-View Off) */
static int g_film_jpg_q       = 1;  /* Print size: 0=Small (684x456 Q85), 1=Medium (1368x912 Q90), 2=Large (2736x1824 Q95) */
static int g_film_date_stamp  = 0;  /* 1=Burn compact-camera quartz date ('YY MM DD) on developed prints */
static int g_film_saved_qv    = -1; /* -1 = untouched (never override user's native Q-View Off!) */
static int g_film_set_return  = 10; /* Return page from PAGE_FILM_SET (PAGE_FILM or PAGE_ROLL) */
static int g_film_set_row     = 0;  /* Highlighted row (0..6) in M-Film split Settings screen */

static int film_grain_pct(void) {
    static const int pct[4] = { 0, 60, 100, 155 };
    return pct[(g_film_grain_lvl >= 0 && g_film_grain_lvl < 4) ? g_film_grain_lvl : 2];
}
static int film_hal_pct(void) {
    static const int pct[3] = { 0, 100, 160 };
    return pct[(g_film_hal_lvl >= 0 && g_film_hal_lvl < 3) ? g_film_hal_lvl : 1];
}
static int film_print_jpeg_q(void) {
    static const int qs[3] = { 85, 90, 95 };
    return qs[(g_film_jpg_q >= 0 && g_film_jpg_q < 3) ? g_film_jpg_q : 1];
}

/* ---- 2-Level Developed Film Playback: Roll Shelf (PAGE_PRINTS) + Standalone Viewer (PAGE_ROLL_VIEW) ---- */
#define PRINTS_MAX          36
#define ROLL_ARCH_MAX       24
#define ROLL_THUMB_W        180
#define ROLL_THUMB_H        120

typedef struct {
    int  roll_num;         /* Roll number 1..999 (e.g. 18 for R018_xxx.JPG) */
    int  frame_count;      /* Developed frames in this roll */
    int  stock_idx;        /* 0=unknown, 1..FILM_STOCK_COUNT-1 */
    char stock_name[24];   /* e.g. "Portra 400" */
    char date_str[20];     /* e.g. "2026-12-06 14:10" */
    char lens_str[32];     /* e.g. "TTArtisan-M 35mm f/1.4" */
    char gps_str[32];      /* e.g. "31.1327 N 121.4404 E" */
    char cover_path[80];   /* Cover print path (/mnt/mmc/DCIM/100MFILM/R018_003.JPG) */
} RollArchiveEntry;

static RollArchiveEntry g_roll_arch[ROLL_ARCH_MAX];
static int     g_roll_arch_cnt  = 0;
static int     g_roll_arch_page = 0;   /* 3 roll cards per page */
static int     g_roll_return_page = 10;/* PAGE_FILM=10 or PAGE_ROLL=11 */
static uint8_t g_roll_thumb_rgb[3][ROLL_THUMB_W * ROLL_THUMB_H * 3];
static int     g_roll_thumb_w[3] = {0, 0, 0};
static int     g_roll_thumb_h[3] = {0, 0, 0};
static int     g_roll_thumb_id[3] = {-1, -1, -1}; /* cached roll_num per slot */

static char    g_prints_files[PRINTS_MAX][80];
static int     g_prints_count = 0;
static int     g_prints_idx   = 0;
static int     g_prints_loaded_idx = -1;
static int     g_prints_w = 0, g_prints_h = 0;
static int     g_prints_src_w = 0, g_prints_src_h = 0;
static uint32_t g_prints_fsize = 0;
static uint8_t g_prints_rgb[720 * 480 * 3]; /* 1.03 MB: crisp 1/2-decoded 1368x912 -> 684x456 print */

static int     g_view_roll_idx  = -1;  /* Index into g_roll_arch, or -1 */
static int     g_view_roll_num  = 0;
static int     g_view_zoom_q8   = 256; /* 256 = 1.0x .. 1024 = 4.0x */
static int     g_view_pan_x     = 0;   /* Pan offset in decoded image pixels (0 = centered) */
static int     g_view_pan_y     = 0;
static int     g_view_show_info = 0;   /* 1 = translucent Leica INFO overlay visible */

static void prints_clamp_pan(void) {
    if (g_view_zoom_q8 <= 256 || g_prints_w <= 0 || g_prints_h <= 0) {
        g_view_pan_x = 0;
        g_view_pan_y = 0;
        return;
    }
    int max_x = ((g_prints_w * (g_view_zoom_q8 - 256)) >> 9);
    int max_y = ((g_prints_h * (g_view_zoom_q8 - 256)) >> 9);
    if (g_view_pan_x < -max_x) g_view_pan_x = -max_x;
    if (g_view_pan_x >  max_x) g_view_pan_x =  max_x;
    if (g_view_pan_y < -max_y) g_view_pan_y = -max_y;
    if (g_view_pan_y >  max_y) g_view_pan_y =  max_y;
}

static void prints_reset_zoom(void) {
    g_view_zoom_q8 = 256;
    g_view_pan_x = 0;
    g_view_pan_y = 0;
}

static void prints_set_zoom(int z_q8) {
    if (z_q8 < 256) z_q8 = 256;
    if (z_q8 > 1024) z_q8 = 1024;
    g_view_zoom_q8 = z_q8;
    prints_clamp_pan();
}

/* ---- Roll Counter & Shot Log State (persisted to /mnt/mmc/M11-ROLL.CFG) ---- */
#define ROLL_MAX_FRAMES 36

static int  g_roll_num   = 1;     /* Roll number 1..999 */
static int  g_roll_exp   = 36;    /* Roll length: 12 / 24 / 36 */
static int  g_roll_count = 0;     /* Exposed frames in current roll (0..g_roll_exp) */
static char g_roll_files[ROLL_MAX_FRAMES][64];
static char g_roll_meta[ROLL_MAX_FRAMES][28];

/* ---- Darkroom Safelight Developing State (faithful M-Film fos_dark.c UI + live countdown) ---- */
enum {
    DR_IDLE    = 0,
    DR_RUNNING = 1,
    DR_DONE    = 2,
    DR_STOPPED = 3,
    DR_ERROR   = 4
};
enum {
    DR_STAGE_PREWASH = 0, /* Mixing the chemistry */
    DR_STAGE_DEV     = 1, /* Exposing the paper */
    DR_STAGE_STOP    = 2, /* Developer */
    DR_STAGE_FIX     = 3, /* Fixer - wash */
    DR_STAGE_WASH    = 4, /* Drying */
    DR_STAGE_DONE    = 5  /* Done */
};

#define DR_GHOST_W 172
#define DR_GHOST_H 108
#define DR_DRY_N   10
#define DR_DRY_W   66
#define DR_DRY_H   42

typedef struct {
    uint8_t tray_lum[DR_GHOST_W * DR_GHOST_H];       /* 172x108 luminance (255=white paper) */
    uint8_t tray_is_final;                            /* 0=faint latent image, 1=full print */
    uint8_t tray_has_img;                             /* 1 once first image decoded */
    uint8_t dry_count;                                /* 0..10 finished prints on drying line */
    uint8_t _pad;
    uint8_t dry_lum[DR_DRY_N][DR_DRY_W * DR_DRY_H];  /* newest print at index 0 */
} DarkroomPreviewBuf;

typedef struct {
    int32_t frame_idx;     /* 1..total */
    int32_t total;         /* 1..36 */
    int32_t stage;         /* DR_STAGE_* */
    int32_t pct;           /* 0..100 overall */
    int32_t status;        /* DR_IDLE / DR_RUNNING / DR_DONE / DR_STOPPED / DR_ERROR */
    int32_t ok_count;      /* frames successfully written */
    int32_t avg_ms;        /* measured ms per frame (0 = use initial estimate) */
    int32_t print_w;       /* output print width (e.g. 1368) */
    int32_t print_h;       /* output print height (e.g. 912) */
    char    out_name[32];  /* e.g. "R001_001.JPG" */
} DarkroomMsg;

static DarkroomMsg g_dr;
static DarkroomPreviewBuf *g_dr_shm = NULL;
static uint32_t g_dr_frame_t0 = 0;
static int g_dr_rem_sec   = 0; /* Live ticking countdown in seconds */
static int g_dr_dimmed    = 0; /* Dim the screen mode */
static int g_dr_ask_stop  = 0; /* "Stop developing?" confirmation sheet */
static int g_dr_demo_mode = 0; /* 1 when developing latest DCIM JPGs because roll had 0 shots */

static void fmt_3digit(int v, char out[4]) {
    if (v < 0) v = 0;
    if (v > 999) v = 999;
    out[0] = (char)('0' + (v / 100) % 10);
    out[1] = (char)('0' + (v / 10) % 10);
    out[2] = (char)('0' + v % 10);
    out[3] = 0;
}

static void fmt_2digit(int v, char out[3]) {
    if (v < 0) v = 0;
    if (v > 99) v = 99;
    out[0] = (char)('0' + (v / 10) % 10);
    out[1] = (char)('0' + v % 10);
    out[2] = 0;
}

static void roll_cfg_save(void) {
#ifdef HOST_PREVIEW
    return;
#else
    char buf[3400];
    buf[0] = 0;
    char num[16];
    str_cat(buf, "ROLL=", sizeof(buf));
    int_to_str(g_roll_num, num);
    str_cat(buf, num, sizeof(buf));
    str_cat(buf, "\nEXP=", sizeof(buf));
    int_to_str(g_roll_exp, num);
    str_cat(buf, num, sizeof(buf));
    str_cat(buf, "\nCNT=", sizeof(buf));
    int_to_str(g_roll_count, num);
    str_cat(buf, num, sizeof(buf));
    str_cat(buf, "\n", sizeof(buf));
    for (int i = 0; i < g_roll_count && i < ROLL_MAX_FRAMES; i++) {
        str_cat(buf, "F=", sizeof(buf));
        str_cat(buf, g_roll_files[i], sizeof(buf));
        str_cat(buf, "|", sizeof(buf));
        str_cat(buf, g_roll_meta[i], sizeof(buf));
        str_cat(buf, "\n", sizeof(buf));
    }
    long fd = sc3(SYS_OPEN, (long)"/mnt/mmc/M11-ROLL.CFG", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        write_all((int)fd, buf, (uint32_t)str_len(buf));
        sc1(SYS_CLOSE, fd);
    }
#endif
}

static void roll_cfg_load(void) {
    g_roll_num = 1;
    g_roll_exp = 36;
    g_roll_count = 0;
    memset(g_roll_files, 0, sizeof(g_roll_files));
    memset(g_roll_meta, 0, sizeof(g_roll_meta));
#ifndef HOST_PREVIEW
    long fd = sc3(SYS_OPEN, (long)"/mnt/mmc/M11-ROLL.CFG", O_RDONLY, 0);
    if (fd >= 0) {
        char buf[3400];
        long n = sc3(SYS_READ, fd, (long)buf, (long)(sizeof(buf) - 1));
        sc1(SYS_CLOSE, fd);
        if (n > 0) {
            buf[n] = 0;
            int p = 0;
            while (p < (int)n) {
                int ls = p;
                while (p < (int)n && buf[p] != '\n' && buf[p] != '\r') p++;
                int le = p;
                while (p < (int)n && (buf[p] == '\n' || buf[p] == '\r')) p++;
                if (le <= ls) continue;
                int len = le - ls;
                if (len > 5 && buf[ls]=='R' && buf[ls+1]=='O' && buf[ls+2]=='L' && buf[ls+3]=='L' && buf[ls+4]=='=') {
                    int v = 0;
                    for (int k = ls + 5; k < le && buf[k] >= '0' && buf[k] <= '9'; k++) v = v * 10 + (buf[k] - '0');
                    if (v >= 1 && v <= 999) g_roll_num = v;
                } else if (len > 4 && buf[ls]=='E' && buf[ls+1]=='X' && buf[ls+2]=='P' && buf[ls+3]=='=') {
                    int v = 0;
                    for (int k = ls + 4; k < le && buf[k] >= '0' && buf[k] <= '9'; k++) v = v * 10 + (buf[k] - '0');
                    if (v == 12 || v == 24 || v == 36) g_roll_exp = v;
                } else if (len > 2 && buf[ls]=='F' && buf[ls+1]=='=' && g_roll_count < ROLL_MAX_FRAMES) {
                    int sep = ls + 2;
                    while (sep < le && buf[sep] != '|') sep++;
                    int fl = sep - (ls + 2);
                    if (fl > 0) {
                        if (fl > 63) fl = 63;
                        memcpy(g_roll_files[g_roll_count], &buf[ls + 2], (uint32_t)fl);
                        g_roll_files[g_roll_count][fl] = 0;
                        int ml = (sep < le) ? (le - (sep + 1)) : 0;
                        if (ml > 27) ml = 27;
                        if (ml > 0) memcpy(g_roll_meta[g_roll_count], &buf[sep + 1], (uint32_t)ml);
                        g_roll_meta[g_roll_count][ml] = 0;
                        g_roll_count++;
                    }
                }
            }
        }
    }
#endif
    if (g_roll_count > g_roll_exp) g_roll_count = g_roll_exp;
}

static void roll_cycle_exp(void) {
    if (g_roll_count > 0) return; /* Don't shrink mid-roll */
    if (g_roll_exp == 12) g_roll_exp = 24;
    else if (g_roll_exp == 24) g_roll_exp = 36;
    else g_roll_exp = 12;
    roll_cfg_save();
}

static void roll_start_new(void) {
    if (g_roll_count > 0) {
        g_roll_num++;
        if (g_roll_num > 999) g_roll_num = 1;
    }
    g_roll_count = 0;
    memset(g_roll_files, 0, sizeof(g_roll_files));
    memset(g_roll_meta, 0, sizeof(g_roll_meta));
    roll_cfg_save();
}

static void film_cfg_save(void);

static void roll_finish_developed(int developed_film_idx) {
    g_dr_last_film_idx = (developed_film_idx > 0 && developed_film_idx < FILM_STOCK_COUNT) ? developed_film_idx : 1;
    g_dr_last_roll_num = g_roll_num;
    g_roll_num++;
    if (g_roll_num > 999) g_roll_num = 1;
    g_roll_count = 0;
    g_film_active_idx = 0; /* Roll finished -> next entry opens Film Selection screen! */
    memset(g_roll_files, 0, sizeof(g_roll_files));
    memset(g_roll_meta, 0, sizeof(g_roll_meta));
    film_cfg_save();
    roll_cfg_save();
}

static void roll_record_shot(const char *jpg_path, const CamState *st) {
    if (g_film_active_idx <= 0 || !jpg_path || !jpg_path[0]) return;
    if (g_roll_count >= g_roll_exp || g_roll_count >= ROLL_MAX_FRAMES) return;
    if (g_roll_count > 0 && str_equal(g_roll_files[g_roll_count - 1], jpg_path)) return;
    str_copy(g_roll_files[g_roll_count], jpg_path, 64);
    char meta[28];
    meta[0] = 0;
    if (st) {
        const char *ss = SHUTTER_NAMES[lookup_shutter_idx(effective_ss(st))];
        const char *iso = status_iso_value(st);
        str_cat(meta, ss, sizeof(meta));
        str_cat(meta, "  ISO ", sizeof(meta));
        str_cat(meta, iso, sizeof(meta));
    }
    str_copy(g_roll_meta[g_roll_count], meta, 28);
    g_roll_count++;
    roll_cfg_save();
}

static int film_list_group(int grp, int out_idx[16]) {
    int n = 0;
    /* Start from 1 so every card on the Film Selection screen is an authentic 35mm film stock or installed Leica Look */
    for (int i = 1; i < FILM_STOCK_COUNT && n < 16; i++) {
        if (i >= 17 && !g_custom_look_used[i - 17]) continue;
        if (FILM_STOCKS[i].group == grp) out_idx[n++] = i;
    }
    return n;
}

static int film_current_browse_idx(void) {
    int items[16];
    int n = film_list_group(g_film_browse_grp, items);
    if (n <= 0) return 1;
    if (g_film_browse_pos < 0) g_film_browse_pos = 0;
    if (g_film_browse_pos >= n) g_film_browse_pos = n - 1;
    return items[g_film_browse_pos];
}

static void film_sync_browse_to_active(void) {
    int idx = (g_film_active_idx > 0 && g_film_active_idx < FILM_STOCK_COUNT) ? g_film_active_idx : 1;
    g_film_browse_grp = FILM_STOCKS[idx].group;
    int items[16];
    int n = film_list_group(g_film_browse_grp, items);
    g_film_browse_pos = 0;
    for (int i = 0; i < n; i++) {
        if (items[i] == idx) { g_film_browse_pos = i; break; }
    }
}

static void film_cfg_save(void) {
#ifdef HOST_PREVIEW
    return;
#else
    char buf[160];
    buf[0] = 0;
    char num[16];
    str_cat(buf, "FILM=", sizeof(buf));    int_to_str(g_film_active_idx, num); str_cat(buf, num, sizeof(buf));
    str_cat(buf, "\nGRAIN=", sizeof(buf)); int_to_str(g_film_grain_lvl, num);  str_cat(buf, num, sizeof(buf));
    str_cat(buf, "\nHAL=", sizeof(buf));   int_to_str(g_film_hal_lvl, num);    str_cat(buf, num, sizeof(buf));
    str_cat(buf, "\nBLIND=", sizeof(buf)); int_to_str(g_film_blind_mode, num); str_cat(buf, num, sizeof(buf));
    str_cat(buf, "\nQUAL=", sizeof(buf));  int_to_str(g_film_jpg_q, num);      str_cat(buf, num, sizeof(buf));
    str_cat(buf, "\nDATE=", sizeof(buf));  int_to_str(g_film_date_stamp, num); str_cat(buf, num, sizeof(buf));
    if (g_film_saved_qv >= 0) {
        str_cat(buf, "\nSAVQV=", sizeof(buf)); int_to_str(g_film_saved_qv, num); str_cat(buf, num, sizeof(buf));
    }
    str_cat(buf, "\n", sizeof(buf));
    long fd = sc3(SYS_OPEN, (long)"/mnt/mmc/M11-FILM.CFG", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        sc3(SYS_WRITE, fd, (long)buf, str_len(buf));
        sc1(SYS_CLOSE, fd);
    }
#endif
}

static void film_cfg_load(void) {
    g_film_active_idx = 0;
    g_film_box_iso = 0;
    g_film_grain_lvl = 2;
    g_film_hal_lvl = 1;
    g_film_blind_mode = 0;
    g_film_jpg_q = 1;
    g_film_date_stamp = 0;
    g_film_saved_qv = -1;
#ifndef HOST_PREVIEW
    long fd = sc3(SYS_OPEN, (long)"/mnt/mmc/M11-FILM.CFG", O_RDONLY, 0);
    if (fd >= 0) {
        char buf[256];
        long n = sc3(SYS_READ, fd, (long)buf, (long)(sizeof(buf) - 1));
        sc1(SYS_CLOSE, fd);
        if (n > 0) {
            buf[n] = 0;
            for (int i = 0; i < (int)n; i++) {
                if (i == 0 || buf[i - 1] == '\n' || buf[i - 1] == '\r') {
                    int eq = i;
                    while (eq < (int)n && buf[eq] != '=' && buf[eq] != '\n') eq++;
                    if (eq >= (int)n || buf[eq] != '=') continue;
                    int v = 0, p = eq + 1;
                    while (p < (int)n && buf[p] >= '0' && buf[p] <= '9') { v = v * 10 + (buf[p] - '0'); p++; }
                    int klen = eq - i;
                    if (klen == 4 && buf[i]=='F' && buf[i+1]=='I' && buf[i+2]=='L' && buf[i+3]=='M') {
                        if (v >= 0 && v < FILM_STOCK_COUNT) g_film_active_idx = v;
                    } else if (klen == 5 && buf[i]=='G' && buf[i+1]=='R' && buf[i+2]=='A') {
                        if (v >= 0 && v < 4) g_film_grain_lvl = v;
                    } else if (klen == 3 && buf[i]=='H' && buf[i+1]=='A' && buf[i+2]=='L') {
                        if (v >= 0 && v < 3) g_film_hal_lvl = v;
                    } else if (klen == 5 && buf[i]=='B' && buf[i+1]=='L' && buf[i+2]=='I') {
                        g_film_blind_mode = v ? 1 : 0;
                    } else if (klen == 4 && buf[i]=='Q' && buf[i+1]=='U' && buf[i+2]=='A') {
                        if (v >= 0 && v < 3) g_film_jpg_q = v;
                    } else if (klen == 4 && buf[i]=='D' && buf[i+1]=='A' && buf[i+2]=='T' && buf[i+3]=='E') {
                        g_film_date_stamp = v ? 1 : 0;
                    } else if (klen == 5 && buf[i]=='S' && buf[i+1]=='A' && buf[i+2]=='V') {
                        if (v >= 0 && v < 4) g_film_saved_qv = v;
                    }
                }
            }
        }
    }
#endif
    film_sync_browse_to_active();
}

/* Shade a 0xFFRRGGBB color by fixed-point factor l256 (256 = 1.0x) plus specular add */
static inline uint32_t film_shade_col(uint32_t col, int l256, int spec) {
    int r = (int)((col >> 16) & 0xFFu);
    int g = (int)((col >> 8) & 0xFFu);
    int b = (int)(col & 0xFFu);
    r = ((r * l256) >> 8) + spec;
    g = ((g * l256) >> 8) + spec;
    b = ((b * l256) >> 8) + spec;
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

/* Minimalist Leica line-art 35mm Film Canister icon for Home Screen Tile #9 */
static void draw_film_tile_icon(int cx, int cy) {
    const FilmStock *f = &FILM_STOCKS[(g_film_active_idx >= 0 && g_film_active_idx < FILM_STOCK_COUNT) ? g_film_active_idx : 0];
    int active = (g_film_active_idx > 0);
    uint32_t fg = C_WHITE;
    uint32_t acc = active ? C_WHITE : C_DIM;

    /* Centered 35mm canister outline (left) + film leader tongue with sprockets (right) */
    int ox = cx - 20;
    int oy = cy - 22;
    /* Top spool nub */
    fill_round_rect(ox + 7, oy, 10, 5, 1, fg, fg, 0);
    /* Top cap rim */
    fill_round_rect(ox, oy + 4, 24, 5, 2, fg, fg, 0);
    /* Canister body */
    fill_round_rect(ox + 2, oy + 9, 20, 26, 1, C_TILE_BG, fg, 2);
    /* Colored film stripe inside canister */
    fill_rect(ox + 4, oy + 14, 16, 6, acc);
    if (active) fill_rect(ox + 4, oy + 23, 16, 3, C_GRAY);
    /* Bottom cap rim */
    fill_round_rect(ox, oy + 34, 24, 5, 2, fg, fg, 0);

    /* Film leader tongue sticking out to the right with 2 top & 2 bottom sprocket holes */
    int lx = ox + 24;
    int ly = oy + 12;
    fill_round_rect(lx - 1, ly, 18, 20, 2, active ? acc : C_TILE_BG, fg, 2);
    fill_rect(lx + 11, ly + 1, 7, 6, C_TILE_BG); /* Stepped leader cut */
    draw_line_aa(lx + 10, ly + 1, lx + 16, ly + 7, 16, fg);
    /* Sprocket dots */
    fill_rect(lx + 3, ly + 3, 3, 2, active ? C_BLACK : fg);
    fill_rect(lx + 3, ly + 15, 3, 2, active ? C_BLACK : fg);
    fill_rect(lx + 9, ly + 15, 3, 2, active ? C_BLACK : fg);

    /* Compact stock code + frame counter label underneath */
    char lbl[20];
    if (active) {
        str_copy(lbl, f->code, sizeof(lbl));
        if (g_roll_count > 0) {
            char nb[12];
            str_cat(lbl, " ", sizeof(lbl));
            int_to_str(g_roll_count, nb);
            str_cat(lbl, nb, sizeof(lbl));
        }
    } else {
        str_copy(lbl, "FILM", sizeof(lbl));
    }
    draw_text_center(cx, cy + 20, lbl, 1, active ? C_WHITE : C_GRAY);
}

/* Decoded real film box end-tab cache (all 16 cards cached in BSS: 16 * 40KB = 640KB, zero RLE decode during drag!) */
static uint8_t g_mfilm_tab_cache[MFILM_TAB_COUNT][MFILM_TAB_W * MFILM_TAB_H];
static uint8_t g_mfilm_tab_ready[MFILM_TAB_COUNT];

static void mfilm_decode_tab(int tab_idx) {
    if (tab_idx < 0 || tab_idx >= MFILM_TAB_COUNT) return;
    if (g_mfilm_tab_ready[tab_idx]) return;
    uint8_t *dst = g_mfilm_tab_cache[tab_idx];
    const uint8_t *src = MFILM_TAB_RLE + MFILM_TAB_OFF[tab_idx];
    uint32_t len = MFILM_TAB_LEN[tab_idx];
    uint32_t i = 0;
    int out = 0;
    const int total = MFILM_TAB_W * MFILM_TAB_H;
    while (i < len && out < total) {
        uint8_t b = src[i++];
        if (b & 0x80u) {
            int run = (int)(b & 0x7Fu) + 3;
            uint8_t c = (i < len) ? src[i++] : 0;
            if (out + run > total) run = total - out;
            while (run-- > 0) dst[out++] = c;
        } else {
            dst[out++] = b;
        }
    }
    while (out < total) dst[out++] = 0;
    g_mfilm_tab_ready[tab_idx] = 1;
}

/* Anodized obsidian Leica Look card renderer for user-installed Looks (stock_idx 17..22) */
static void draw_leica_look_card(int cx, int cy, int cw, int ch, int is_hero, int light256, int slot) {
    if (slot < 0 || slot >= MFILM_CUSTOM_SLOTS) return;
    int x0 = cx - (cw >> 1), y0 = cy - (ch >> 1);
    uint32_t acc = g_clook_accent[slot];
    uint32_t bg  = is_hero ? 0xFF141820u : 0xFF0C0F14u;
    uint32_t bd  = is_hero ? 0xFF424C58u : 0xFF242A32u;
    if (light256 < 220) {
        uint32_t r = (((acc >> 16) & 0xFFu) * (uint32_t)light256) >> 8;
        uint32_t g = (((acc >> 8)  & 0xFFu) * (uint32_t)light256) >> 8;
        uint32_t b = ((acc & 0xFFu)         * (uint32_t)light256) >> 8;
        acc = 0xFF000000u | (r << 16) | (g << 8) | b;
    }
    fill_round_rect(x0, y0, cw, ch, is_hero ? 8 : 6, bg, bd, 1);
    /* Top accent bar & Leica Red Dot */
    fill_rect(x0 + 14, y0 + ch - 20, cw - 28, 6, acc);
    fill_circle(x0 + 24, y0 + 24, is_hero ? 9 : 6, is_hero ? C_RED : 0xFF701418u);
    if (is_hero) {
        draw_text(x0 + 40, y0 + 18, "LEICA LOOK", 1, C_GRAY);
        draw_text_center_v(cx, cy - 10, g_clook_code[slot], 4, C_WHITE);
        draw_text_center_v(cx, cy + 32, g_clook_name[slot], 1, acc);
    } else {
        draw_text_center_v(cx, cy - 4, g_clook_code[slot], 3, C_GRAY);
    }
}

/* Blit real scanned 35mm film box end-tab memo card (from Film Packaging Archive) or installed Leica Look card */
static void draw_film_memo_card(int cx, int cy, int cw, int ch, int is_hero, int light256, int stock_idx) {
    if (stock_idx >= 17 && stock_idx < MFILM_TOTAL_LOOKS) {
        draw_leica_look_card(cx, cy, cw, ch, is_hero, light256, stock_idx - 17);
        return;
    }
    int tab_idx = stock_idx - 1;
    if (tab_idx < 0 || tab_idx >= MFILM_TAB_COUNT) return;
    mfilm_decode_tab(tab_idx);

    uint32_t pal[MFILM_TAB_NCOLORS];
    const uint32_t *src_pal = MFILM_TAB_PALS[tab_idx];
    if (light256 >= 256) {
        for (int i = 0; i < MFILM_TAB_NCOLORS; i++) pal[i] = src_pal[i];
    } else {
        /* Cold desaturated monochrome dimming for unselected side cards (Austere Leica M11-P look) */
        for (int i = 0; i < MFILM_TAB_NCOLORS; i++) {
            uint32_t c = src_pal[i];
            int r0 = (int)((c >> 16) & 0xFFu);
            int g0 = (int)((c >> 8)  & 0xFFu);
            int b0 = (int)(c & 0xFFu);
            int lum = (r0 * 77 + g0 * 150 + b0 * 29) >> 8;
            int r = (((r0 * 76 + lum * 180) >> 8) * light256) >> 8;
            int g = (((g0 * 76 + lum * 180) >> 8) * light256) >> 8;
            int b = (((b0 * 76 + lum * 184) >> 8) * light256) >> 8;
            if (b > 255) b = 255;
            pal[i] = 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        }
    }

    int x0 = cx - (cw >> 1);
    int y0 = cy - (ch >> 1);
    static const uint8_t r6_inset[6] = { 5, 3, 2, 1, 1, 0 };
    static const uint8_t r4_inset[4] = { 3, 2, 1, 0 };
    const uint8_t *cin = is_hero ? r6_inset : r4_inset;
    int cr = is_hero ? 6 : 4;

    const uint8_t *tab_pix = g_mfilm_tab_cache[tab_idx];
    if (cw == MFILM_TAB_W && ch == MFILM_TAB_H) {
        /* 1:1 native pixel blit for razor-sharp hero memo card */
        for (int dy = 0; dy < ch; dy++) {
            int py = y0 + dy;
            if ((uint32_t)py >= (uint32_t)LH) continue;
            int inset = 0;
            if (dy < cr) inset = cin[dy];
            else if (dy >= ch - cr) inset = cin[ch - 1 - dy];
            const uint8_t *srow = tab_pix + dy * MFILM_TAB_W;
            int dx0 = inset, dx1 = cw - inset;
            if (x0 + dx0 < 0) dx0 = -x0;
            if (x0 + dx1 > LW) dx1 = LW - x0;
            uint32_t *drow = &canvas[py][x0];
            for (int dx = dx0; dx < dx1; dx++) {
                drow[dx] = pal[srow[dx]];
            }
        }
    } else {
        /* Branchless 16.16 fixed-point scaled blit for side peeking cards & live finger drag */
        uint32_t x_step = (((uint32_t)MFILM_TAB_W << 16) - 1u) / (uint32_t)(cw > 0 ? cw : 1);
        uint32_t y_step = (((uint32_t)MFILM_TAB_H << 16) - 1u) / (uint32_t)(ch > 0 ? ch : 1);
        uint32_t sy_fp = 0;
        for (int dy = 0; dy < ch; dy++, sy_fp += y_step) {
            int py = y0 + dy;
            if ((uint32_t)py >= (uint32_t)LH) continue;
            int inset = 0;
            if (dy < cr) inset = cin[dy];
            else if (dy >= ch - cr) inset = cin[ch - 1 - dy];
            const uint8_t *srow = tab_pix + (int)(sy_fp >> 16) * MFILM_TAB_W;
            int dx0 = inset, dx1 = cw - inset;
            if (x0 + dx0 < 0) dx0 = -x0;
            if (x0 + dx1 > LW) dx1 = LW - x0;
            uint32_t *drow = &canvas[py][x0];
            uint32_t sx_fp = (uint32_t)dx0 * x_step;
            for (int dx = dx0; dx < dx1; dx++, sx_fp += x_step) {
                drow[dx] = pal[srow[sx_fp >> 16]];
            }
        }
    }
    /* Subtle 1px minimalist hairline border on active hero card so dark cards (e.g. Delta 3200) read cleanly on pure black */
    if (is_hero) {
        uint32_t ring = 0xFF343A44u;
        fill_rect(x0 + cr, y0 - 1, cw - cr * 2, 1, ring);
        fill_rect(x0 + cr, y0 + ch, cw - cr * 2, 1, ring);
        fill_rect(x0 - 1, y0 + cr, 1, ch - cr * 2, ring);
        fill_rect(x0 + cw, y0 + cr, 1, ch - cr * 2, ring);
    }
}

/* Fast card-only strip renderer (y=96..304, 208px tall) for 60fps finger drag & spring animation */
static void render_film_carousel_cards_only(void) {
    fill_rect(0, 96, LW, 208, C_BLACK);

    int items[16];
    int n = film_list_group(g_film_browse_grp, items);
    if (g_film_browse_pos < 0) g_film_browse_pos = 0;
    if (g_film_browse_pos >= n) g_film_browse_pos = n - 1;

    /* Draw side peeking memo tabs first (-2, +2, -1, +1), then center hero memo tab (0) on top */
    int slots[5], us[5], scnt = 0;
    for (int d = -2; d <= 2; d++) {
        int p = g_film_browse_pos + d;
        if (p < 0 || p >= n) continue;
        int u = d * 256 + g_film_anim_off;
        int au = u < 0 ? -u : u;
        if (au > 460) continue;
        slots[scnt] = p;
        us[scnt] = u;
        scnt++;
    }
    for (int i = 0; i < scnt; i++) {
        for (int j = i + 1; j < scnt; j++) {
            int ai = us[i] < 0 ? -us[i] : us[i];
            int aj = us[j] < 0 ? -us[j] : us[j];
            if (aj > ai) {
                int ts = slots[i]; slots[i] = slots[j]; slots[j] = ts;
                int tu = us[i]; us[i] = us[j]; us[j] = tu;
            }
        }
    }

    const int CARD_CY = 198;
    const int HERO_S = MFILM_TAB_W; /* Exact 1:1 square (200x200) */
    for (int k = 0; k < scnt; k++) {
        int u = us[k];
        int au = u < 0 ? -u : u;
        int is_hero = (au < 96);
        int cx = 400 + ((u * 218) >> 8);
        int sz = HERO_S - ((au * 58) >> 8);
        if (sz < 138) sz = 138;
        int lt = 256 - ((au * 144) >> 8);
        if (lt < 96) lt = 96;
        draw_film_memo_card(cx, CARD_CY, sz, sz, is_hero, lt, items[slots[k]]);
    }

    /* Minimalist monochrome Left / Right arrow tiles aligned with Home Screen x=31..769 */
    if (g_film_browse_pos > 0) {
        fill_round_rect(31, 162, 48, 72, 10, C_TILE_BG, C_TILE_EDGE, 1);
        draw_triangle_left(55, 198, 10, C_GRAY);
    }
    if (g_film_browse_pos + 1 < n) {
        fill_round_rect(721, 162, 48, 72, 10, C_TILE_BG, C_TILE_EDGE, 1);
        draw_triangle_right(745, 198, 10, C_GRAY);
    }
}

/* Full carousel strip renderer (y=96..378: cards + stock title/description + pagination dots) */
static void render_film_carousel_band(void) {
    render_film_carousel_cards_only();
    fill_rect(0, 304, LW, 74, C_BLACK);

    int items[16];
    int n = film_list_group(g_film_browse_grp, items);
    if (n <= 0) {
        draw_text_center(400, 194, "NO LEICA LOOKS INSTALLED", 2, C_GRAY);
        draw_text_center(400, 228, "Transfer Looks from iPhone Leica FOTOS App", 1, C_DIM);
        return;
    }
    if (g_film_browse_pos < 0) g_film_browse_pos = 0;
    if (g_film_browse_pos >= n) g_film_browse_pos = n - 1;

    /* Film full name + concise description + restrained monochrome pagination ticks */
    const FilmStock *fcur = &FILM_STOCKS[items[g_film_browse_pos]];
    char full_name[44];
    if ((fcur->name[0] == 'C' && fcur->name[1] == 'i' && fcur->name[2] == 'n') ||
        (fcur->name[0] == 'K' && fcur->name[1] == 'o' && fcur->name[2] == 'd') ||
        (fcur->name[0] == 'L' && fcur->name[1] == 'e' && fcur->name[2] == 'i')) {
        str_copy(full_name, fcur->name, sizeof(full_name));
    } else {
        str_copy(full_name, fcur->brand, sizeof(full_name));
        str_cat(full_name, " ", sizeof(full_name));
        str_cat(full_name, fcur->name, sizeof(full_name));
    }
    draw_text_center(400, 310, full_name, 2, C_WHITE);
    draw_text_center(400, 338, fcur->desc, 1, C_DIM);

    if (n > 1) {
        int total_w = (n - 1) * 16 + 22;
        int dx0 = 400 - (total_w >> 1);
        for (int i = 0; i < n; i++) {
            if (i == g_film_browse_pos) {
                fill_round_rect(dx0, 365, 20, 3, 1, C_WHITE, C_WHITE, 0);
                dx0 += 28;
            } else {
                fill_circle(dx0 + 2, 366, 2, 0xFF3E444Cu);
                dx0 += 16;
            }
        }
    }
}

static void draw_film_settings_btn(void) {
    fill_round_rect(514, 6, 124, 36, 8, C_TILE_BG, C_TILE_EDGE, 1);
    draw_text_center_v(576, 24, "SETTINGS", 2, C_GRAY);
}

static void draw_film_rolls_btn(int x) {
    fill_round_rect(x, 6, 108, 36, 8, C_TILE_BG, C_SLATE_EDGE, 1);
    draw_text_center_v(x + 54, 24, "ROLLS", 2, C_WHITE);
}

static void render_film_screen(const CamState *st) {
    fill_rect(0, 0, LW, LH, C_BLACK);
    draw_top_header(st, "FILM SIMULATION", 1);
    draw_film_rolls_btn(530);

    /* 1. Austere Monochrome Category Tabs (COLOUR | SLIDE | B&W | CINE | LOOKS) */
    const int tab_cx[FILM_GRP_COUNT] = { 120, 260, 400, 540, 680 };
    for (int g = 0; g < FILM_GRP_COUNT; g++) {
        int act = (g == g_film_browse_grp);
        draw_text_center_v(tab_cx[g], 70, FILM_GROUP_NAMES[g], 2, act ? C_WHITE : C_DIM);
        if (act) {
            int tw = text_width(FILM_GROUP_NAMES[g], 2) + 12;
            fill_rect(tab_cx[g] - (tw >> 1), 86, tw, 2, C_WHITE);
        }
    }

    /* 2. Smooth-Sliding 35mm Film Cards */
    render_film_carousel_band();

    int items[16];
    int n = film_list_group(g_film_browse_grp, items);
    if (g_film_browse_pos < 0) g_film_browse_pos = 0;
    if (n > 0 && g_film_browse_pos >= n) g_film_browse_pos = n - 1;
    int cur_idx = (n > 0) ? items[g_film_browse_pos] : 0;
    int is_loaded = (cur_idx == g_film_active_idx);

    /* 3. Leica M11-P Monochrome Home-Style Bottom Tiles (x=31..769, y=386..456, 1px steel borders) */
    int py = 386, ph = 70;

    /* Tile 1: Roll Length (12 / 24 / 36 EXP) */
    char exp_pill[16];
    int_to_str(g_roll_exp, exp_pill);
    str_cat(exp_pill, " EXP", sizeof(exp_pill));
    fill_round_rect(31, py, 192, ph, 10, C_TILE_BG, C_TILE_EDGE, 1);
    draw_text_center_v(127, py + 24, exp_pill, 3, C_WHITE);
    draw_text_center_v(127, py + 50, "ROLL LENGTH", 1, C_DIM);

    /* Tile 2: Film Lab SETTINGS */
    fill_round_rect(235, py, 206, ph, 10, C_TILE_BG, C_TILE_EDGE, 1);
    draw_text_center_v(338, py + 24, "SETTINGS", 3, C_WHITE);
    draw_text_center_v(338, py + 50, "FILM LAB", 1, C_DIM);

    /* Tile 3: Primary CTA in Cold Leica Slate (exact Home Status Card color C_SLATE, zero loud red!) */
    if (is_loaded && cur_idx > 0) {
        char sub[24], nb[12];
        int_to_str(g_roll_count, nb);
        str_copy(sub, nb, sizeof(sub));
        str_cat(sub, " / ", sizeof(sub));
        int_to_str(g_roll_exp, nb);
        str_cat(sub, nb, sizeof(sub));
        str_cat(sub, "  LOADED", sizeof(sub));
        fill_round_rect(453, py, 316, ph, 10, C_SLATE, C_SLATE_EDGE, 1);
        draw_text_center_v(611, py + 24, "OPEN ROLL", 3, C_WHITE);
        draw_text_center_v(611, py + 50, sub, 1, C_GRAY);
    } else {
        fill_round_rect(453, py, 316, ph, 10, C_SLATE, C_SLATE_EDGE, 1);
        draw_text_center_v(611, py + 35, "LOAD FILM", 3, C_WHITE);
    }
}

/* Draw authentic Leica M11-P dual-row exposure-meter style Film Frame Ruler directly on C_SLATE card */
static void draw_film_meter_ruler(int cx, int top_y, int cur, int total_exp) {
    int step_px = (total_exp == 12) ? 36 : (total_exp == 24 ? 18 : 12);
    int maj_step = total_exp / 6; /* 6 major intervals -> 7 labeled ticks: 0,6,12..36 or 0,4,8..24 or 0,2,4..12 */
    int span = total_exp * step_px; /* Always 432px wide across all 12/24/36 EXP! */
    int x0 = cx - (span >> 1);
    int upper_bot = top_y + 26;
    int lower_top = upper_bot + 4;

    for (int f = 0; f <= total_exp; f++) {
        int tx = x0 + f * step_px;
        int is_major = ((f % maj_step) == 0);
        int is_cur   = (f == cur);
        int is_done  = (f <= cur);

        /* Upper row ticks (tall major ticks, shorter minor ticks — exact Leica EV meter proportions) */
        int th = is_major ? 24 : 14;
        int tw = is_cur ? 4 : (is_major ? 3 : 2);
        uint32_t top_col = is_cur ? C_AMBER : (is_done ? C_WHITE : 0xFF8C9BA7u);
        fill_rect(tx - (tw >> 1), upper_bot - th, tw, th, top_col);

        /* Lower indicator segments (4px gap below upper row; active frame is surgical Leica Red pip!) */
        int bh = is_cur ? 10 : 7;
        int bw = is_cur ? 5 : 2;
        uint32_t bot_col = is_cur ? C_RED : (is_done ? 0xFFDCE4ECu : 0xFF7B8B98u);
        fill_rect(tx - (bw >> 1), lower_top, bw, bh, bot_col);
    }

    /* 7 crisp major numeric labels directly below the meter ruler (matching Home Screen -3..0..3+!) */
    for (int i = 0; i <= 6; i++) {
        int f = i * maj_step;
        int lx = x0 + f * step_px;
        char nb[8];
        int_to_str(f, nb);
        draw_text_center(lx, lower_top + 14, nb, 2, (f == cur) ? C_WHITE : C_GRAY);
    }
}

/* ---- PAGE_ROLL: Cold Austere Leica M11-P Home-Style Layout (1:1 Card + EV-Style Meter Ruler Card) ---- */
static void render_roll_screen(const CamState *st) {
    fill_rect(0, 0, LW, LH, C_BLACK);
    draw_top_header(st, "FILM ROLL", 1);
    draw_film_rolls_btn(396);
    draw_film_settings_btn();

    int idx = (g_film_active_idx > 0 && g_film_active_idx < FILM_STOCK_COUNT) ? g_film_active_idx : 1;
    const FilmStock *f = &FILM_STOCKS[idx];
    int total_exp = (g_roll_exp == 12 || g_roll_exp == 24 || g_roll_exp == 36) ? g_roll_exp : 36;
    int cur = g_roll_count;
    if (cur < 0) cur = 0;
    if (cur > total_exp) cur = total_exp;

    /* 1. Left Column (x=31..261): Clean 1:1 200x200 Film Memo Card + Cold Monochrome Spec */
    const int L_CX = 146;
    draw_film_memo_card(L_CX, 178, MFILM_TAB_W, MFILM_TAB_H, 1, 256, idx);

    char full_name[44];
    if ((f->name[0] == 'C' && f->name[1] == 'i' && f->name[2] == 'n') ||
        (f->name[0] == 'K' && f->name[1] == 'o' && f->name[2] == 'd')) {
        str_copy(full_name, f->name, sizeof(full_name));
    } else {
        str_copy(full_name, f->brand, sizeof(full_name));
        str_cat(full_name, " ", sizeof(full_name));
        str_cat(full_name, f->name, sizeof(full_name));
    }
    draw_text_center(L_CX, 298, full_name, 2, C_WHITE);

    char meta_line[48], isob[12];
    str_copy(meta_line, f->process, sizeof(meta_line));
    str_cat(meta_line, "  /  ISO ", sizeof(meta_line));
    int_to_str((int)f->iso_num, isob);
    str_cat(meta_line, isob, sizeof(meta_line));
    str_cat(meta_line, "  /  ", sizeof(meta_line));
    str_cat(meta_line, f->code, sizeof(meta_line));
    draw_text_center(L_CX, 326, meta_line, 1, C_DIM);

    char rtitle[24], r3[4];
    fmt_3digit(g_roll_num, r3);
    str_copy(rtitle, "ROLL ", sizeof(rtitle));
    str_cat(rtitle, r3, sizeof(rtitle));
    draw_text_center(L_CX, 350, rtitle, 1, C_GRAY);

    /* 2. Top-Right: Authentic Leica M11-P Cold Slate Card with Dual-Row EV-Style Frame Meter Ruler! */
    const int rx = 284, rw = 485;
    fill_round_rect(rx, 62, rw, 146, 12, C_SLATE, C_SLATE, 0);

    /* Upper Half of Slate Card: Precision Leica Meter Ruler (0 .. 36 / 24 / 12) */
    draw_film_meter_ruler(rx + (rw >> 1), 74, cur, total_exp);

    /* Lower Half of Slate Card: 3 Balanced Leica Status Columns (FRAME | REMAINING | [ EXP ]) */
    char f2[3], tot_s[8];
    fmt_2digit(cur, f2);
    int_to_str(total_exp, tot_s);
    char cur_tot[16];
    str_copy(cur_tot, f2, sizeof(cur_tot));
    str_cat(cur_tot, "/", sizeof(cur_tot));
    str_cat(cur_tot, tot_s, sizeof(cur_tot));
    draw_text_center_v(rx + 84, 168, cur_tot, 3, C_WHITE);
    draw_text_center(rx + 84, 188, "FRAME", 1, C_GRAY);

    int rem = total_exp - cur;
    char rem_s[12];
    int_to_str(rem > 0 ? rem : 0, rem_s);
    draw_text_center_v(rx + 242, 168, rem > 0 ? rem_s : "END", 3, C_WHITE);
    draw_text_center(rx + 242, 188, rem > 0 ? "LEFT" : "FULL", 1, C_GRAY);

    /* Outlined EXP box (exact twin of Home Screen's outlined EV box!) */
    char ebadge[16];
    str_copy(ebadge, tot_s, sizeof(ebadge));
    str_cat(ebadge, " EXP", sizeof(ebadge));
    fill_round_rect(rx + rw - 134, 150, 114, 40, 8, C_SLATE, (cur == 0) ? C_SLATE_EDGE : 0xFF6B7B88u, (cur == 0) ? 2 : 1);
    draw_text_center_v(rx + rw - 77, 170, ebadge, 2, (cur == 0) ? C_WHITE : C_GRAY);

    /* 3. Middle-Right: Quiet Monochrome Shot Log */
    draw_text(rx, 218, "LAST FRAMES", 1, C_DIM);
    draw_text_right(rx + rw, 218, g_film_blind_mode ? "NO PREVIEW" : "1S PREVIEW", 1,
                    g_film_blind_mode ? 0xFF4C545Cu : C_GRAY);
    fill_rect(rx, 234, rw, 1, C_HAIRLINE);

    if (cur == 0) {
        fill_round_rect(rx, 244, rw, 130, 10, C_TILE_BG, C_HAIRLINE, 1);
        draw_text_center_v(rx + (rw >> 1), 282, "ROLL LOADED", 2, C_WHITE);
        draw_text_center_v(rx + (rw >> 1), 312, "SHOOT TO LOG FRAMES AUTOMATICALLY", 1, C_DIM);
        draw_text_center_v(rx + (rw >> 1), 336, "TAP DEVELOP TO PROCESS LATEST 3 JPG", 1, C_GRAY);
    } else {
        int shown = 0;
        for (int i = cur - 1; i >= 0 && shown < 4; i--, shown++) {
            int ry = 242 + shown * 34;
            fill_round_rect(rx, ry, rw, 29, 6, C_TILE_BG, (shown == 0) ? 0xFF3E464Eu : C_HAIRLINE, 1);
            char fnum[8], ff2[3];
            fmt_2digit(i + 1, ff2);
            str_copy(fnum, "#", sizeof(fnum));
            str_cat(fnum, ff2, sizeof(fnum));
            draw_text(rx + 12, ry + 6, fnum, 2, (shown == 0) ? C_WHITE : C_DIM);

            const char *fp = g_roll_files[i];
            const char *base = fp;
            for (const char *p = fp; *p; p++) if (*p == '/') base = p + 1;
            char stem[20];
            str_copy(stem, base, sizeof(stem));
            int sl = str_len(stem);
            if (sl > 4 && stem[sl - 4] == '.') stem[sl - 4] = 0;
            draw_text(rx + 68, ry + 6, stem, 2, (shown == 0) ? C_WHITE : C_GRAY);
            draw_text_right(rx + rw - 14, ry + 9, g_roll_meta[i], 1, C_DIM);
        }
    }

    /* 4. Leica M11-P Home-Style Bottom Action Tiles (x=284..769, y=386..456, height 70px) */
    int by = 386, bh = 70;
    fill_round_rect(284, by, 220, bh, 10, C_SLATE, C_SLATE_EDGE, 1);
    draw_text_center_v(394, by + 24, "DEVELOP", 2, C_WHITE);
    draw_text_center_v(394, by + 49, "DARKROOM", 1, C_GRAY);

    fill_round_rect(516, by, 120, bh, 10, C_TILE_BG, C_TILE_EDGE, 1);
    draw_text_center_v(576, by + 35, "SHELF", 2, C_WHITE);

    fill_round_rect(648, by, 121, bh, 10, C_TILE_BG, C_TILE_EDGE, 1);
    draw_text_center_v(708, by + 35, "REWIND", 2, C_GRAY);
}

/* ---- PAGE_DARKROOM: Faithful M-Film Safelight Darkroom UI (fos_dark.c) + Live Countdown ---- */
static uint32_t sl_col(int lv) {
    /* Exact M-Film RAMP_RED: { 0x080202, 0xDF262D, 0xFFD8D4, mid_at=150 } */
    if (lv < 0) lv = 0;
    if (lv > 255) lv = 255;
    int r, g, b;
    if (lv <= 150) {
        r = 0x08 + ((0xDF - 0x08) * lv) / 150;
        g = 0x02 + ((0x26 - 0x02) * lv) / 150;
        b = 0x02 + ((0x2D - 0x02) * lv) / 150;
    } else {
        int t = lv - 150;
        r = 0xDF + ((0xFF - 0xDF) * t) / 105;
        g = 0x26 + ((0xD8 - 0x26) * t) / 105;
        b = 0x2D + ((0xD4 - 0x2D) * t) / 105;
    }
    return 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static const char *darkroom_stage_name(int stage) {
    switch (stage) {
        case DR_STAGE_PREWASH: return "Mixing the chemistry";
        case DR_STAGE_DEV:     return "Exposing the paper";
        case DR_STAGE_STOP:    return "Developer";
        case DR_STAGE_FIX:     return "Fixer - wash";
        case DR_STAGE_WASH:    return "Drying";
        case DR_STAGE_DONE:    return "Done";
        default:               return "Developer";
    }
}

/* Draw luminance image (255 = white paper, 0 = deep black) under M-Film red safelight */
static void draw_sl_lum_img(const uint8_t *src, int sw, int sh, int scale2x,
                            int dx0, int dy0, int density_k) {
    uint32_t pal[256];
    for (int l = 0; l < 256; l++) {
        int d = ((255 - l) * density_k) >> 8;
        int lv = 124 - ((124 - 9) * d) / 255; /* Exact PAPER_LV=124 .. BLACK_LV=9 */
        pal[l] = sl_col(lv);
    }
    int dw = scale2x ? (sw << 1) : sw;
    int dh = scale2x ? (sh << 1) : sh;
    for (int j = 0; j < dh; j++) {
        int py = dy0 + j;
        if ((uint32_t)py >= LH) continue;
        const uint8_t *srow = src + (scale2x ? (j >> 1) : j) * sw;
        uint32_t *drow = &canvas[py][0];
        for (int i = 0; i < dw; i++) {
            int px = dx0 + i;
            if ((uint32_t)px >= LW) continue;
            drow[px] = pal[srow[scale2x ? (i >> 1) : i]];
        }
    }
}

/* Monochrome safelight battery widget matching M-Film fos_dark.c:room_battery() */
static void draw_sl_battery(int rx, int cy, int32_t bat) {
    int pct = (bat >= 4) ? 100 : (bat == 3 ? 75 : (bat == 2 ? 50 : (bat == 1 ? 25 : (bat == 0 ? 5 : 75))));
    uint32_t SL_ACCENT = 0xFFF39366u;
    uint32_t fill_c = (pct <= 10) ? SL_ACCENT : sl_col(pct <= 30 ? 190 : 130);
    uint32_t edge_c = sl_col(96);
    int bx = rx - 28, by = cy - 7;
    fill_round_rect(bx, by, 24, 14, 3, sl_col(24), edge_c, 1);
    fill_rect(bx + 24, by + 4, 3, 6, edge_c);
    int w = (pct <= 0) ? 0 : (2 + (pct * 18) / 100);
    if (w > 20) w = 20;
    if (w > 0) fill_round_rect(bx + 2, by + 2, w, 10, 1, fill_c, fill_c, 0);
    draw_text_right(bx - 8, by + 2, bat_pct_str(bat), 1, (pct <= 30) ? fill_c : sl_col(104));
}

static void darkroom_update_countdown(uint32_t now) {
    if (g_dr.status != DR_RUNNING) { g_dr_rem_sec = 0; return; }
    int total = (g_dr.total > 0) ? g_dr.total : 1;
    int left = total - g_dr.ok_count;
    if (left < 1) left = 1;
    int per = (g_dr.avg_ms >= 500) ? g_dr.avg_ms : 4500;
    int spent = (int)(now - g_dr_frame_t0);
    if (spent < 0) spent = 0;
    if (spent > per - 600) spent = per - 600;
    int rem_ms = left * per - spent;
    if (rem_ms < 1000) rem_ms = 1000;
    g_dr_rem_sec = (rem_ms + 500) / 1000;
}

static void render_darkroom_screen(const CamState *st) {
    /* Exact M-Film safelight palette (fos_dark.c + fos_gfx.c RAMP_RED & RAMP_ORANGE) */
    const uint32_t SL_TEXT   = sl_col(222);
    const uint32_t SL_TEXT2  = sl_col(160);
    const uint32_t SL_TEXT3  = sl_col(104);
    const uint32_t SL_ACCENT = 0xFFF39366u; /* RAMP_ORANGE(200) */

    /* 1. Vertical safelight room gradient: SL(30) top -> SL(7) bottom */
    for (int y = 0; y < LH; y++) {
        int lv = 30 - ((30 - 7) * y) / (LH - 1);
        uint32_t row_c = sl_col(lv);
        uint32_t *d = &canvas[y][0];
        for (int x = 0; x < LW; x++) d[x] = row_c;
    }

    /* 2. Top Safelight Header: "D A R K R O O M" left, monochrome red battery right */
    draw_text(28, 18, "D A R K R O O M", 1, SL_TEXT2);
    draw_sl_battery(772, 22, st->bat_level);

    int running = (g_dr.status == DR_RUNNING);
    int idx = (g_film_active_idx > 0 && g_film_active_idx < FILM_STOCK_COUNT) ? g_film_active_idx :
              ((g_dr_last_film_idx > 0 && g_dr_last_film_idx < FILM_STOCK_COUNT) ? g_dr_last_film_idx : 1);
    const FilmStock *f = &FILM_STOCKS[idx];
    int total = (g_dr.total > 0) ? g_dr.total : 1;
    int cur = g_dr.frame_idx;
    if (cur < 1) cur = 1;
    if (cur > total) cur = total;

    /* 3. Left Developing Tray + Bath + Safelight Paper + Emerging Print */
    const int TRAY_X = 28, TRAY_Y = 50, TRAY_W = 424, TRAY_H = 278;
    const int BATH_X = TRAY_X + 12, BATH_Y = TRAY_Y + 12, BATH_W = TRAY_W - 24, BATH_H = TRAY_H - 24;
    const int PAPER_W = 368, PAPER_H = 236;
    const int PAPER_X = TRAY_X + ((TRAY_W - PAPER_W) >> 1);
    const int PAPER_Y = TRAY_Y + ((TRAY_H - PAPER_H) >> 1);
    const int IMG_W = DR_GHOST_W * 2; /* 344 */
    const int IMG_H = DR_GHOST_H * 2; /* 216 */
    const int IMG_X = PAPER_X + ((PAPER_W - IMG_W) >> 1);
    const int IMG_Y = PAPER_Y + ((PAPER_H - IMG_H) >> 1);

    fill_round_rect(TRAY_X, TRAY_Y, TRAY_W, TRAY_H, 16, sl_col(26), sl_col(48), 2);
    fill_round_rect(BATH_X, BATH_Y, BATH_W, BATH_H, 10, sl_col(15), sl_col(15), 0);

    int show_paper = running || (g_dr_shm && g_dr_shm->tray_has_img);
    if (show_paper) {
        /* Paper drop shadow in the chemical bath */
        fill_round_rect(PAPER_X + 3, PAPER_Y + 4, PAPER_W, PAPER_H, 3, sl_col(10), sl_col(10), 0);
        /* White photographic paper under red safelight (PAPER_LV = 124) */
        fill_rect(PAPER_X, PAPER_Y, PAPER_W, PAPER_H, sl_col(124));
        if (g_dr_shm && g_dr_shm->tray_has_img) {
            int dens = g_dr_shm->tray_is_final ? 256 : 112;
            draw_sl_lum_img(g_dr_shm->tray_lum, DR_GHOST_W, DR_GHOST_H, 1, IMG_X, IMG_Y, dens);
        }
    }

    /* 4. Right Panel (PANEL_X=478, PANEL_W=294, PANEL_CX=625) — Centered M-Film Typography + Countdown */
    const int PANEL_X = 478, PANEL_W = 294, PANEL_CX = PANEL_X + (PANEL_W >> 1);
    const int BAR_X = PANEL_X + 14, BAR_W = PANEL_W - 28, BAR_Y = 248;

    if (!running) {
        const char *hdr = (g_dr.status == DR_DONE) ? "D O N E" :
                          (g_dr.status == DR_STOPPED ? "S T O P P E D" : "E R R O R");
        draw_text_center(PANEL_CX, 98, hdr, 1, SL_ACCENT);
        draw_text_center(PANEL_CX, 124, "1 roll", 4, SL_TEXT);
        char pbuf[24], nb[12];
        int_to_str(g_dr.ok_count, nb);
        str_copy(pbuf, nb, sizeof(pbuf));
        str_cat(pbuf, g_dr.ok_count == 1 ? " print" : " prints", sizeof(pbuf));
        draw_text_center(PANEL_CX, 172, pbuf, 2, SL_TEXT2);
        draw_text_center(PANEL_CX, 202, "DCIM / 100MFILM", 1, SL_TEXT3);

        /* Completed progress bar */
        fill_round_rect(BAR_X, BAR_Y, BAR_W, 8, 4, sl_col(22), sl_col(22), 0);
        int bw = (g_dr.status == DR_DONE) ? BAR_W : ((BAR_W * g_dr.pct) / 100);
        if (bw > 3) fill_round_rect(BAR_X, BAR_Y, bw, 8, 4, SL_ACCENT, SL_ACCENT, 0);

        if (g_dr.status == DR_ERROR) {
            draw_text_center(PANEL_CX, 280, "No JPG on SD card", 2, SL_TEXT2);
        } else {
            draw_text_center(PANEL_CX, 280, g_dr.status == DR_DONE ? "Ready in 100MFILM" : "Prints kept so far", 2, SL_TEXT);
            draw_text_center(PANEL_CX, 308, g_dr_demo_mode ? "Latest 3 SD photos" : "Originals untouched", 1, SL_TEXT3);
        }
    } else {
        /* "R O L L  0 0 1" spaced accent header */
        char r3[4], rtitle[24];
        fmt_3digit(g_roll_num, r3);
        rtitle[0]='R'; rtitle[1]=' '; rtitle[2]='O'; rtitle[3]=' ';
        rtitle[4]='L'; rtitle[5]=' '; rtitle[6]='L'; rtitle[7]=' '; rtitle[8]=' ';
        rtitle[9]=r3[0]; rtitle[10]=' '; rtitle[11]=r3[1]; rtitle[12]=' '; rtitle[13]=r3[2]; rtitle[14]=0;
        draw_text_center(PANEL_CX, 98, rtitle, 1, SL_ACCENT);

        draw_text_center(PANEL_CX, 122, f->name, 4, SL_TEXT);

        char fline[32], nb[12];
        str_copy(fline, "Frame ", sizeof(fline));
        int_to_str(cur, nb);
        str_cat(fline, nb, sizeof(fline));
        str_cat(fline, " of ", sizeof(fline));
        int_to_str(total, nb);
        str_cat(fline, nb, sizeof(fline));
        draw_text_center(PANEL_CX, 170, fline, 2, SL_TEXT2);

        char szline[36];
        int pw = (g_dr.print_w > 0) ? g_dr.print_w : 1368;
        int ph = (g_dr.print_h > 0) ? g_dr.print_h : 912;
        const char *psn = (g_film_jpg_q == 0) ? "SMALL  " : ((g_film_jpg_q == 2) ? "LARGE  " : "MEDIUM  ");
        str_copy(szline, psn, sizeof(szline));
        int_to_str(pw, nb); str_cat(szline, nb, sizeof(szline));
        str_cat(szline, " x ", sizeof(szline));
        int_to_str(ph, nb); str_cat(szline, nb, sizeof(szline));
        draw_text_center(PANEL_CX, 202, szline, 1, SL_TEXT3);

        /* Sleek rounded M-Film orange-coral progress bar */
        int pct = g_dr.pct;
        if (pct < 0) pct = 0;
        if (pct > 100) pct = 100;
        fill_round_rect(BAR_X, BAR_Y, BAR_W, 8, 4, sl_col(22), sl_col(22), 0);
        int bw = (BAR_W * pct) / 100;
        if (bw < 14 && pct > 0) bw = 14;
        if (bw > BAR_W) bw = BAR_W;
        if (bw > 3) fill_round_rect(BAR_X, BAR_Y, bw, 8, 4, SL_ACCENT, SL_ACCENT, 0);

        /* Active chemical stage name */
        draw_text_center(PANEL_CX, 276, darkroom_stage_name(g_dr.stage), 2, SL_TEXT);

        /* Live ticking countdown: "9 to go - 00:42" (updates every second!) */
        int left = total - g_dr.ok_count;
        if (left < 1) left = 1;
        int sec = g_dr_rem_sec;
        if (sec < 1) sec = 1;
        int mm = sec / 60, ss = sec % 60;
        char cstr[40], m2[3], s2[3];
        int_to_str(left, nb);
        str_copy(cstr, nb, sizeof(cstr));
        str_cat(cstr, " to go  -  ", sizeof(cstr));
        if (mm >= 60) {
            int hh = mm / 60; mm %= 60;
            int_to_str(hh, nb); str_cat(cstr, nb, sizeof(cstr));
            str_cat(cstr, "h ", sizeof(cstr));
            fmt_2digit(mm, m2); str_cat(cstr, m2, sizeof(cstr));
            str_cat(cstr, "m", sizeof(cstr));
        } else {
            fmt_2digit(mm, m2); fmt_2digit(ss, s2);
            str_cat(cstr, m2, sizeof(cstr));
            str_cat(cstr, ":", sizeof(cstr));
            str_cat(cstr, s2, sizeof(cstr));
        }
        draw_text_center(PANEL_CX, 306, cstr, 2, SL_TEXT3);
    }

    /* 5. Bottom Drying Print Row: 10 slots (newest finished print hangs on the left!) */
    const int DRY_X0 = 31, DRY_Y = 346, DRY_STEP = 74;
    for (int i = 0; i < DR_DRY_N; i++) {
        int sx = DRY_X0 + i * DRY_STEP;
        fill_round_rect(sx - 3, DRY_Y - 3, DR_DRY_W + 6, DR_DRY_H + 6, 2, sl_col(12), sl_col(30), 1);
    }
    if (g_dr_shm) {
        int nd = (int)g_dr_shm->dry_count;
        if (nd > DR_DRY_N) nd = DR_DRY_N;
        for (int i = 0; i < nd; i++) {
            int sx = DRY_X0 + i * DRY_STEP;
            fill_rect(sx - 3, DRY_Y - 3, DR_DRY_W + 6, DR_DRY_H + 6, sl_col(124));
            draw_sl_lum_img(g_dr_shm->dry_lum[i], DR_DRY_W, DR_DRY_H, 0, sx, DRY_Y, 256);
        }
    }

    /* 6. LARGE Thumb-Friendly Bottom Action Buttons (y=406..464, height 58px!) */
    if (running) {
        fill_round_rect(28, 408, 206, 56, 12, sl_col(30), SL_ACCENT, 2);
        draw_text_center_v(131, 436, "STOP", 3, SL_TEXT);
        fill_round_rect(250, 408, 256, 56, 12, sl_col(22), sl_col(76), 2);
        draw_text_center_v(378, 436, g_dr_dimmed ? "WAKE SCREEN" : "DIM SCREEN", 2, SL_TEXT2);
        draw_text_right(772, 428, "Keep camera on", 2, SL_TEXT3);
    } else {
        /* Two HUGE, effortless buttons when Darkroom finishes:
         * 1. SEE PRINTS  -> open PAGE_PRINTS gallery of developed photos
         * 2. CHOOSE FILM -> return directly to PAGE_FILM selection cards */
        fill_round_rect(28, 408, 360, 56, 12, sl_col(116), SL_ACCENT, 2);
        draw_text_center_v(208, 436, "SEE PRINTS", 3, SL_TEXT);
        fill_round_rect(412, 408, 360, 56, 12, sl_col(26), sl_col(84), 2);
        draw_text_center_v(592, 436, "CHOOSE FILM", 3, SL_TEXT2);
    }

    /* 7. Dim-the-screen safelight power-save mode */
    if (g_dr_dimmed && running) {
        for (int y = 0; y < LH; y++) {
            uint32_t *row = &canvas[y][0];
            for (int x = 0; x < LW; x++) {
                uint32_t c = row[x];
                uint32_t r = ((c >> 16) & 0xFFu) >> 2;
                uint32_t g = ((c >> 8) & 0xFFu) >> 2;
                uint32_t b = (c & 0xFFu) >> 2;
                row[x] = 0xFF000000u | (r << 16) | (g << 8) | b;
            }
        }
        draw_text_center(400, 432, "SCREEN DIMMED  -  TAP ANYWHERE TO WAKE", 2, sl_col(100));
    }

    /* 8. Exact M-Film "Stop developing?" bottom confirmation sheet with LARGE buttons */
    if (g_dr_ask_stop && running) {
        fill_round_rect(120, 276, 560, 174, 14, sl_col(20), sl_col(76), 2);
        draw_text_center(400, 298, "Stop developing?", 3, SL_TEXT);
        draw_text_center(400, 338, "The prints made so far are kept.", 2, SL_TEXT2);
        fill_round_rect(152, 376, 234, 56, 10, sl_col(114), SL_ACCENT, 2);
        draw_text_center_v(269, 404, "STOP", 3, SL_TEXT);
        fill_round_rect(414, 376, 234, 56, 10, sl_col(30), sl_col(72), 2);
        draw_text_center_v(531, 404, "KEEP GOING", 2, SL_TEXT2);
    }
}

/* ---- Level 1 (PAGE_PRINTS: Film Roll Shelf) & Level 2 (PAGE_ROLL_VIEW: Standalone Viewer + INFO + Zoom) ---- */
static void prints_parse_jpeg_sof(const uint8_t *buf, int len, int *ow, int *oh) {
    *ow = 0; *oh = 0;
    if (len < 16 || buf[0] != 0xFFu || buf[1] != 0xD8u) return;
    int pos = 2;
    while (pos + 9 < len) {
        if (buf[pos] != 0xFFu) { pos++; continue; }
        while (pos < len && buf[pos] == 0xFFu) pos++;
        if (pos >= len) break;
        uint8_t m = buf[pos++];
        if (m == 0xD9u || m == 0xDAu) break;
        if (pos + 2 > len) break;
        int seg = ((int)buf[pos] << 8) | (int)buf[pos + 1];
        if (seg < 2 || pos + seg > len) break;
        if (m == 0xC0u || m == 0xC1u || m == 0xC2u) {
            if (pos + 7 <= len) {
                *oh = ((int)buf[pos + 3] << 8) | (int)buf[pos + 4];
                *ow = ((int)buf[pos + 5] << 8) | (int)buf[pos + 6];
            }
            return;
        }
        pos += seg;
    }
}

static void prints_load_current(void) {
    if (g_prints_count <= 0) { g_prints_w = g_prints_h = 0; g_prints_loaded_idx = -1; return; }
    if (g_prints_idx < 0) g_prints_idx = 0;
    if (g_prints_idx >= g_prints_count) g_prints_idx = g_prints_count - 1;
    if (g_prints_loaded_idx == g_prints_idx && g_prints_w > 0 && g_prints_h > 0) return;

    g_prints_loaded_idx = g_prints_idx;
    g_prints_w = g_prints_h = 0;
    g_prints_src_w = g_prints_src_h = 0;
    g_prints_fsize = 0;
#ifndef HOST_PREVIEW
    const char *path = g_prints_files[g_prints_idx];
    long fd = sc3(SYS_OPEN, (long)path, O_RDONLY, 0);
    if (fd < 0) return;
    long fsz = sc3(SYS_LSEEK, fd, 0, 2);
    sc3(SYS_LSEEK, fd, 0, 0);
    if (fsz < 64 || fsz > 8 * 1024 * 1024) { sc1(SYS_CLOSE, fd); return; }
    g_prints_fsize = (uint32_t)fsz;
    long j_addr = sc6(SYS_MMAP2, 0, fsz, 3, 0x22, -1, 0);
    if ((unsigned long)j_addr >= (unsigned long)-4095L) { sc1(SYS_CLOSE, fd); return; }
    uint8_t *jbuf = (uint8_t *)j_addr;
    int r_ok = (read_all((int)fd, jbuf, (uint32_t)fsz) == 0);
    sc1(SYS_CLOSE, fd);
    if (r_ok) {
        prints_parse_jpeg_sof(jbuf, (int)fsz, &g_prints_src_w, &g_prints_src_h);
        int dw = 0, dh = 0;
        int dec_rc = jdec_decode_half(jbuf, (uint32_t)fsz, g_prints_rgb, (int)sizeof(g_prints_rgb), &dw, &dh);
        if (dec_rc != 0) {
            dec_rc = jdec_decode_quarter(jbuf, (uint32_t)fsz, g_prints_rgb, (int)sizeof(g_prints_rgb), &dw, &dh);
        }
        if (dec_rc == 0) {
            g_prints_w = dw;
            g_prints_h = dh;
            if (g_prints_src_w <= 0) { g_prints_src_w = dw * 2; g_prints_src_h = dh * 2; }
        }
    }
    sc2(SYS_MUNMAP, j_addr, fsz);
#else
    /* Simulator synthetic crisp 684x456 film print for smooth zoom/pan verification */
    int dw = 684, dh = 456;
    g_prints_w = dw; g_prints_h = dh;
    g_prints_src_w = 1368; g_prints_src_h = 912;
    g_prints_fsize = 317236u;
    int idx = g_prints_idx;
    for (int y = 0; y < dh; y++) {
        for (int x = 0; x < dw; x++) {
            int cx = x - 342, cy = y - 200;
            int sun = (cx * cx + cy * cy < 5800) ? 70 : 0;
            int horizon = (y > 268) ? 1 : 0;
            int g = horizon ? (42 + ((dh - y) * 65) / dh + (((x / 18 + y / 18 + idx) & 1) ? 8 : 0))
                            : (78 + (y * 92) / 268 + sun);
            int r = g + (idx == 0 ? 22 : (idx == 1 ? -4 : 12));
            int b = g + (idx == 0 ? -16 : (idx == 1 ? 18 : -8));
            if (r < 0) r = 0; else if (r > 255) r = 255;
            if (g < 0) g = 0; else if (g > 255) g = 255;
            if (b < 0) b = 0; else if (b > 255) b = 255;
            g_prints_rgb[(y * dw + x) * 3 + 0] = (uint8_t)r;
            g_prints_rgb[(y * dw + x) * 3 + 1] = (uint8_t)g;
            g_prints_rgb[(y * dw + x) * 3 + 2] = (uint8_t)b;
        }
    }
#endif
}

static void roll_thumb_ensure(int slot, const RollArchiveEntry *e) {
    if (slot < 0 || slot >= 3 || !e) return;
    if (g_roll_thumb_id[slot] == e->roll_num && g_roll_thumb_w[slot] > 0) return;
    g_roll_thumb_id[slot] = e->roll_num;
    g_roll_thumb_w[slot] = 0;
    g_roll_thumb_h[slot] = 0;
#ifndef HOST_PREVIEW
    if (!e->cover_path[0]) return;
    long fd = sc3(SYS_OPEN, (long)e->cover_path, O_RDONLY, 0);
    if (fd < 0) return;
    long fsz = sc3(SYS_LSEEK, fd, 0, 2);
    sc3(SYS_LSEEK, fd, 0, 0);
    if (fsz < 64 || fsz > 8 * 1024 * 1024) { sc1(SYS_CLOSE, fd); return; }
    long j_addr = sc6(SYS_MMAP2, 0, fsz, 3, 0x22, -1, 0);
    if ((unsigned long)j_addr >= (unsigned long)-4095L) { sc1(SYS_CLOSE, fd); return; }
    uint8_t *jbuf = (uint8_t *)j_addr;
    int r_ok = (read_all((int)fd, jbuf, (uint32_t)fsz) == 0);
    sc1(SYS_CLOSE, fd);
    if (r_ok) {
        int dw = 0, dh = 0;
        if (jdec_decode_quarter(jbuf, (uint32_t)fsz, g_prints_rgb, (int)sizeof(g_prints_rgb), &dw, &dh) == 0 && dw > 0 && dh > 0) {
            g_prints_loaded_idx = -1;
            int tw = ROLL_THUMB_W, th = ROLL_THUMB_H;
            uint8_t *dst = g_roll_thumb_rgb[slot];
            for (int y = 0; y < th; y++) {
                int sy = (y * dh) / th;
                if (sy >= dh) sy = dh - 1;
                const uint8_t *srow = g_prints_rgb + sy * dw * 3;
                uint8_t *drow = dst + y * tw * 3;
                for (int x = 0; x < tw; x++) {
                    int sx = (x * dw) / tw;
                    if (sx >= dw) sx = dw - 1;
                    drow[x * 3 + 0] = srow[sx * 3 + 0];
                    drow[x * 3 + 1] = srow[sx * 3 + 1];
                    drow[x * 3 + 2] = srow[sx * 3 + 2];
                }
            }
            g_roll_thumb_w[slot] = tw;
            g_roll_thumb_h[slot] = th;
        }
    }
    sc2(SYS_MUNMAP, j_addr, fsz);
#else
    int tw = ROLL_THUMB_W, th = ROLL_THUMB_H;
    uint8_t *dst = g_roll_thumb_rgb[slot];
    int bw = (e->stock_idx == 7 || e->stock_idx == 8 || e->stock_idx == 9);
    for (int y = 0; y < th; y++) {
        for (int x = 0; x < tw; x++) {
            int g = 34 + (y * 110) / th + (((x + e->roll_num * 19) * 38) / tw);
            if (y > (th * 58) / 100) g = 24 + ((th - y) * 90) / th;
            int r = bw ? g : (g + (slot == 0 ? 18 : (slot == 1 ? -6 : 10)));
            int b = bw ? g : (g + (slot == 0 ? -12 : (slot == 1 ? 18 : -6)));
            if (r < 0) r = 0; else if (r > 255) r = 255;
            if (g < 0) g = 0; else if (g > 255) g = 255;
            if (b < 0) b = 0; else if (b > 255) b = 255;
            dst[(y * tw + x) * 3 + 0] = (uint8_t)r;
            dst[(y * tw + x) * 3 + 1] = (uint8_t)g;
            dst[(y * tw + x) * 3 + 2] = (uint8_t)b;
        }
    }
    g_roll_thumb_w[slot] = tw;
    g_roll_thumb_h[slot] = th;
#endif
}

static void prints_blit_rgb_rect(const uint8_t *rgb, int sw, int sh, int dx0, int dy0, int dw, int dh) {
    if (!rgb || sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return;
    int step_x = ((sw - 1) << 12) / (dw > 1 ? (dw - 1) : 1);
    int step_y = ((sh - 1) << 12) / (dh > 1 ? (dh - 1) : 1);
    int sy_fp = 0;
    for (int dy = 0; dy < dh; dy++, sy_fp += step_y) {
        int py = dy0 + dy;
        if (py < 0 || py >= LH) continue;
        int sy0 = sy_fp >> 12;
        int fy = (sy_fp >> 4) & 255, ify = 256 - fy;
        if (sy0 >= sh - 1) { sy0 = sh - 1; fy = 0; ify = 256; }
        int sy1 = (sy0 + 1 < sh) ? (sy0 + 1) : sy0;
        const uint8_t *r0 = &rgb[sy0 * sw * 3];
        const uint8_t *r1 = &rgb[sy1 * sw * 3];
        uint32_t *drow = &canvas[py][dx0];
        int sx_fp = 0;
        for (int dx = 0; dx < dw; dx++, sx_fp += step_x) {
            int sx0 = sx_fp >> 12;
            int fx = (sx_fp >> 4) & 255, ifx = 256 - fx;
            if (sx0 >= sw - 1) { sx0 = sw - 1; fx = 0; ifx = 256; }
            int sx1 = (sx0 + 1 < sw) ? (sx0 + 1) : sx0;
            const uint8_t *p00 = &r0[sx0 * 3], *p10 = &r0[sx1 * 3];
            const uint8_t *p01 = &r1[sx0 * 3], *p11 = &r1[sx1 * 3];
            int rr = (((p00[0] * ifx + p10[0] * fx) >> 8) * ify + ((p01[0] * ifx + p11[0] * fx) >> 8) * fy) >> 8;
            int gg = (((p00[1] * ifx + p10[1] * fx) >> 8) * ify + ((p01[1] * ifx + p11[1] * fx) >> 8) * fy) >> 8;
            int bb = (((p00[2] * ifx + p10[2] * fx) >> 8) * ify + ((p01[2] * ifx + p11[2] * fx) >> 8) * fy) >> 8;
            drow[dx] = 0xFF000000u | ((uint32_t)rr << 16) | ((uint32_t)gg << 8) | (uint32_t)bb;
        }
    }
}

/* Blend dark obsidian glass rectangle over existing canvas pixels (alpha 0..255) */
static void blend_dark_rect(int x0, int y0, int w, int h, uint32_t rgb, int alpha) {
    int inv = 256 - alpha;
    int sr = (int)((rgb >> 16) & 0xFFu);
    int sg = (int)((rgb >> 8) & 0xFFu);
    int sb = (int)(rgb & 0xFFu);
    for (int y = y0; y < y0 + h; y++) {
        if (y < 0 || y >= LH) continue;
        uint32_t *row = canvas[y];
        for (int x = x0; x < x0 + w; x++) {
            if (x < 0 || x >= LW) continue;
            uint32_t d = row[x];
            int dr = (int)((d >> 16) & 0xFFu);
            int dg = (int)((d >> 8) & 0xFFu);
            int db = (int)(d & 0xFFu);
            int rr = (sr * alpha + dr * inv) >> 8;
            int gg = (sg * alpha + dg * inv) >> 8;
            int bb = (sb * alpha + db * inv) >> 8;
            row[x] = 0xFF000000u | ((uint32_t)rr << 16) | ((uint32_t)gg << 8) | (uint32_t)bb;
        }
    }
}

/* Level 1: PAGE_PRINTS — Film Roll Archive Shelf ("一卷一卷的") */
static void render_prints_screen(const CamState *st) {
    fill_rect(0, 0, LW, LH, C_BLACK);
    draw_top_header(st, "FILM ROLL ARCHIVE", 1);

    char nb[12], cnt_s[24];
    int_to_str(g_roll_arch_cnt, nb);
    str_copy(cnt_s, nb, sizeof(cnt_s));
    str_cat(cnt_s, g_roll_arch_cnt == 1 ? " ROLL" : " ROLLS", sizeof(cnt_s));
    draw_text_right(638, 19, cnt_s, 1, C_GRAY);

    int total_pages = (g_roll_arch_cnt > 0) ? ((g_roll_arch_cnt + 2) / 3) : 1;
    if (g_roll_arch_page < 0) g_roll_arch_page = 0;
    if (g_roll_arch_page >= total_pages) g_roll_arch_page = total_pages - 1;

    if (g_roll_arch_cnt <= 0) {
        fill_round_rect(140, 148, 520, 180, 12, C_TILE_BG, C_TILE_EDGE, 1);
        draw_text_center_v(400, 218, "NO DEVELOPED FILM ROLLS", 2, C_WHITE);
        draw_text_center_v(400, 254, "SHOOT ON FILM PAGE & TAP DEVELOP", 1, C_GRAY);
        draw_text_center_v(400, 280, "/DCIM/100MFILM/", 1, C_DIM);
        return;
    }

    int start_idx = g_roll_arch_page * 3;
    for (int slot = 0; slot < 3; slot++) {
        int idx = start_idx + slot;
        if (idx >= g_roll_arch_cnt) break;
        const RollArchiveEntry *e = &g_roll_arch[idx];
        int cx = 24 + slot * 258;
        int cy = 64;
        int cw = 236;
        int ch = 342;

        fill_round_rect(cx, cy, cw, ch, 10, 0xFF0C0F14u, 0xFF2A3440u, 1);

        /* Subtle 35mm film-strip sprocket header bar */
        fill_rect(cx + 1, cy + 1, cw - 2, 26, 0xFF141921u);
        fill_rect(cx + 1, cy + 27, cw - 2, 1, 0xFF26303Bu);
        for (int sp = 0; sp < 6; sp++) {
            fill_round_rect(cx + 16 + sp * 36, cy + 8, 16, 10, 2, 0xFF06080Cu, 0xFF242D38u, 1);
        }

        /* Cover print thumbnail (212 x 142) */
        int tx = cx + 12, ty = cy + 38, tw = 212, th = 142;
        fill_rect(tx - 2, ty - 2, tw + 4, th + 4, 0xFF1E252Eu);
        roll_thumb_ensure(slot, e);
        if (g_roll_thumb_w[slot] > 0 && g_roll_thumb_h[slot] > 0) {
            prints_blit_rgb_rect(g_roll_thumb_rgb[slot], g_roll_thumb_w[slot], g_roll_thumb_h[slot], tx, ty, tw, th);
        } else {
            fill_rect(tx, ty, tw, th, 0xFF141820u);
            draw_text_center_v(tx + (tw >> 1), ty + (th >> 1), "35MM PRINT", 1, C_DIM);
        }

        /* Frame count badge pill overlaid on thumbnail bottom-right */
        char fbadge[16];
        int_to_str(e->frame_count, nb);
        str_copy(fbadge, nb, sizeof(fbadge));
        str_cat(fbadge, " FR", sizeof(fbadge));
        int fbw = text_width(fbadge, 1) + 16;
        fill_round_rect(tx + tw - fbw - 6, ty + th - 26, fbw, 20, 5, 0xFF0B0E13u, 0xFF3A4856u, 1);
        draw_text_center_v(tx + tw - (fbw >> 1) - 6, ty + th - 16, fbadge, 1, C_WHITE);

        /* Roll Title: ROLL #018 */
        char rlbl[24], r3[4];
        fmt_3digit(e->roll_num, r3);
        str_copy(rlbl, "ROLL #", sizeof(rlbl));
        str_cat(rlbl, r3, sizeof(rlbl));
        draw_text(cx + 14, cy + 194, rlbl, 2, C_WHITE);

        /* Film stock & metadata */
        const char *sname = e->stock_name[0] ? e->stock_name : "35mm Developed";
        draw_text(cx + 14, cy + 224, sname, 1, C_GRAY);

        if (e->date_str[0]) {
            char dshort[18];
            str_copy(dshort, e->date_str, sizeof(dshort));
            draw_text(cx + 14, cy + 246, dshort, 1, C_DIM);
        } else {
            char fsub[28];
            int_to_str(e->frame_count, nb);
            str_copy(fsub, nb, sizeof(fsub));
            str_cat(fsub, e->frame_count == 1 ? " developed frame" : " developed frames", sizeof(fsub));
            draw_text(cx + 14, cy + 246, fsub, 1, C_DIM);
        }

        if (e->lens_str[0]) {
            char lshort[24];
            str_copy(lshort, e->lens_str, sizeof(lshort));
            draw_text(cx + 14, cy + 266, lshort, 1, 0xFF566370u);
        }

        /* Bottom OPEN ROLL CTA pill */
        fill_round_rect(cx + 12, cy + ch - 46, cw - 24, 34, 8, 0xFF161C24u, 0xFF3E4D5Cu, 1);
        draw_text_center_v(cx + (cw >> 1), cy + ch - 29, "OPEN ROLL  >", 1, C_WHITE);
    }

    /* Bottom Pagination Strip (y=422..468) */
    if (g_roll_arch_page > 0) {
        fill_round_rect(24, 424, 124, 40, 8, C_TILE_BG, C_SLATE_EDGE, 1);
        draw_text_center_v(86, 444, "< PREV", 2, C_WHITE);
    }
    if (g_roll_arch_page + 1 < total_pages) {
        fill_round_rect(652, 424, 124, 40, 8, C_TILE_BG, C_SLATE_EDGE, 1);
        draw_text_center_v(714, 444, "NEXT >", 2, C_WHITE);
    }
    char pstr[48];
    str_copy(pstr, "PAGE ", sizeof(pstr));
    int_to_str(g_roll_arch_page + 1, nb); str_cat(pstr, nb, sizeof(pstr));
    str_cat(pstr, " / ", sizeof(pstr));
    int_to_str(total_pages, nb); str_cat(pstr, nb, sizeof(pstr));
    str_cat(pstr, "   -   TAP A ROLL TO VIEW", sizeof(pstr));
    draw_text_center_v(400, 444, pstr, 1, C_GRAY);
}

/* Level 2: PAGE_ROLL_VIEW — Standalone Roll Photo Playback with [ INFO ] Overlay + Pinch-to-Zoom & Pan */
static void render_roll_view_screen(const CamState *st) {
    fill_rect(0, 0, LW, LH, C_BLACK);

    prints_load_current();
    prints_clamp_pan();

    /* 1. Full-bleed Photo Canvas (x=0..800, y=50..426 -> 800 x 376) */
    const int VP_X = 0, VP_Y = 50, VP_W = 800, VP_H = 376;
    if (g_prints_w > 0 && g_prints_h > 0) {
        int fit_w = VP_W, fit_h = VP_H;
        if (g_prints_w * VP_H > g_prints_h * VP_W) {
            fit_h = (g_prints_h * VP_W) / g_prints_w;
        } else {
            fit_w = (g_prints_w * VP_H) / g_prints_h;
        }
        int scaled_w = (fit_w * g_view_zoom_q8) >> 8;
        int scaled_h = (fit_h * g_view_zoom_q8) >> 8;
        if (scaled_w < 1) scaled_w = 1;
        if (scaled_h < 1) scaled_h = 1;

        int draw_w = (scaled_w < VP_W) ? scaled_w : VP_W;
        int draw_h = (scaled_h < VP_H) ? scaled_h : VP_H;
        int dx0 = VP_X + ((VP_W - draw_w) >> 1);
        int dy0 = VP_Y + ((VP_H - draw_h) >> 1);

        int step_x = ((g_prints_w - 1) << 12) / (scaled_w > 1 ? (scaled_w - 1) : 1);
        int step_y = ((g_prints_h - 1) << 12) / (scaled_h > 1 ? (scaled_h - 1) : 1);

        int cx_fp = ((g_prints_w << 11) + (g_view_pan_x << 12));
        int cy_fp = ((g_prints_h << 11) + (g_view_pan_y << 12));
        int start_sx = cx_fp - ((draw_w >> 1) * step_x);
        int start_sy = cy_fp - ((draw_h >> 1) * step_y);
        int max_sx = (g_prints_w - 1) << 12;
        int max_sy = (g_prints_h - 1) << 12;

        if (g_view_zoom_q8 == 256) {
            fill_rect(dx0 - 2, dy0 - 2, draw_w + 4, draw_h + 4, 0xFF242A32u);
        }

        int sy_fp = start_sy;
        for (int dy = 0; dy < draw_h; dy++, sy_fp += step_y) {
            int csy = (sy_fp < 0) ? 0 : ((sy_fp > max_sy) ? max_sy : sy_fp);
            int sy0 = csy >> 12;
            int fy = (csy >> 4) & 255, ify = 256 - fy;
            if (sy0 >= g_prints_h - 1) { sy0 = g_prints_h - 1; fy = 0; ify = 256; }
            int sy1 = (sy0 + 1 < g_prints_h) ? (sy0 + 1) : sy0;
            const uint8_t *r0 = &g_prints_rgb[sy0 * g_prints_w * 3];
            const uint8_t *r1 = &g_prints_rgb[sy1 * g_prints_w * 3];
            uint32_t *drow = &canvas[dy0 + dy][dx0];
            int sx_fp = start_sx;
            for (int dx = 0; dx < draw_w; dx++, sx_fp += step_x) {
                int csx = (sx_fp < 0) ? 0 : ((sx_fp > max_sx) ? max_sx : sx_fp);
                int sx0 = csx >> 12;
                int fx = (csx >> 4) & 255, ifx = 256 - fx;
                if (sx0 >= g_prints_w - 1) { sx0 = g_prints_w - 1; fx = 0; ifx = 256; }
                int sx1 = (sx0 + 1 < g_prints_w) ? (sx0 + 1) : sx0;
                const uint8_t *p00 = &r0[sx0 * 3], *p10 = &r0[sx1 * 3];
                const uint8_t *p01 = &r1[sx0 * 3], *p11 = &r1[sx1 * 3];
                int rr = (((p00[0] * ifx + p10[0] * fx) >> 8) * ify + ((p01[0] * ifx + p11[0] * fx) >> 8) * fy) >> 8;
                int gg = (((p00[1] * ifx + p10[1] * fx) >> 8) * ify + ((p01[1] * ifx + p11[1] * fx) >> 8) * fy) >> 8;
                int bb = (((p00[2] * ifx + p10[2] * fx) >> 8) * ify + ((p01[2] * ifx + p11[2] * fx) >> 8) * fy) >> 8;
                drow[dx] = 0xFF000000u | ((uint32_t)rr << 16) | ((uint32_t)gg << 8) | (uint32_t)bb;
            }
        }

        /* Mini Zoom Navigator Box (top-right inside viewport when pinched > 1.0x) */
        if (g_view_zoom_q8 > 256) {
            const int nw = 88, nh = 58;
            const int nx = 698, ny = 58;
            blend_dark_rect(nx, ny, nw, nh + 18, 0xFF0A0D12u, 210);
            fill_rect(nx, ny, nw, 1, 0xFF4C5E6Cu);
            fill_rect(nx, ny + nh + 17, nw, 1, 0xFF4C5E6Cu);
            fill_rect(nx, ny, 1, nh + 18, 0xFF4C5E6Cu);
            fill_rect(nx + nw - 1, ny, 1, nh + 18, 0xFF4C5E6Cu);
            fill_rect(nx + 1, ny + nh, nw - 2, 1, 0xFF28323Eu);
            int bw = (nw * 256) / g_view_zoom_q8;
            int bh = (nh * 256) / g_view_zoom_q8;
            if (bw < 10) bw = 10; if (bh < 8) bh = 8;
            int bx = nx + ((nw - bw) >> 1) + (g_view_pan_x * nw) / (g_prints_w > 0 ? g_prints_w : 1);
            int by = ny + ((nh - bh) >> 1) + (g_view_pan_y * nh) / (g_prints_h > 0 ? g_prints_h : 1);
            if (bx < nx + 2) bx = nx + 2;
            if (by < ny + 2) by = ny + 2;
            if (bx + bw > nx + nw - 2) bx = nx + nw - 2 - bw;
            if (by + bh > ny + nh - 2) by = ny + nh - 2 - bh;
            fill_rect(bx, by, bw, 2, C_WHITE);
            fill_rect(bx, by + bh - 2, bw, 2, C_WHITE);
            fill_rect(bx, by, 2, bh, C_WHITE);
            fill_rect(bx + bw - 2, by, 2, bh, C_WHITE);
            char znav[12], nbz[12];
            int z10 = (g_view_zoom_q8 * 10 + 128) >> 8;
            int_to_str(z10 / 10, nbz); str_copy(znav, nbz, sizeof(znav));
            str_cat(znav, ".", sizeof(znav));
            int_to_str(z10 % 10, nbz); str_cat(znav, nbz, sizeof(znav));
            str_cat(znav, "x", sizeof(znav));
            draw_text_center_v(nx + (nw >> 1), ny + nh + 9, znav, 1, C_WHITE);
        }
    } else {
        fill_round_rect(180, 168, 440, 140, 12, C_TILE_BG, C_TILE_EDGE, 1);
        draw_text_center_v(400, 238, "EMPTY ROLL", 2, C_GRAY);
    }

    /* 2. Top Header Bar (y=0..48): Minimal Leica Header (< ROLLS | ROLL #018  1 / 3 | Battery) */
    fill_rect(0, 0, LW, 48, 0xFF07090Cu);
    fill_rect(0, 48, LW, 1, 0xFF1F262Fu);

    fill_round_rect(12, 6, 122, 36, 8, C_TILE_BG, C_TILE_EDGE, 1);
    draw_text_center_v(73, 24, "< ROLLS", 2, C_WHITE);

    char title[48], nb[12], r3[4];
    int rnum = g_view_roll_num > 0 ? g_view_roll_num : g_dr_last_roll_num;
    fmt_3digit(rnum > 0 ? rnum : 1, r3);
    str_copy(title, "ROLL #", sizeof(title));
    str_cat(title, r3, sizeof(title));
    if (g_prints_count > 0) {
        str_cat(title, "   ", sizeof(title));
        int_to_str(g_prints_idx + 1, nb); str_cat(title, nb, sizeof(title));
        str_cat(title, " / ", sizeof(title));
        int_to_str(g_prints_count, nb); str_cat(title, nb, sizeof(title));
    }
    draw_text_center_v(400, 24, title, 2, C_WHITE);

    draw_battery_widget(768, 24, st->bat_level, 1);

    /* 3. Toggleable Translucent Leica PRINT INFO Card (pops up above bottom filename pill) */
    if (g_view_show_info && g_prints_count > 0) {
        const RollArchiveEntry *ae = (g_view_roll_idx >= 0 && g_view_roll_idx < g_roll_arch_cnt)
                                     ? &g_roll_arch[g_view_roll_idx] : NULL;
        const int ix = 186, iy = 230, iw = 428, ih = 188;
        blend_dark_rect(ix, iy, iw, ih, 0xFF0A0D12u, 228);
        fill_rect(ix, iy, iw, 1, 0xFF4C5E6Cu);
        fill_rect(ix, iy + ih - 1, iw, 1, 0xFF4C5E6Cu);
        fill_rect(ix, iy, 1, ih, 0xFF4C5E6Cu);
        fill_rect(ix + iw - 1, iy, 1, ih, 0xFF4C5E6Cu);

        draw_text(ix + 16, iy + 12, "PRINT INFO", 1, C_WHITE);
        char ztxt[16];
        int z10 = (g_view_zoom_q8 * 10 + 128) >> 8;
        int_to_str(z10 / 10, nb); str_copy(ztxt, "ZOOM ", sizeof(ztxt)); str_cat(ztxt, nb, sizeof(ztxt));
        str_cat(ztxt, ".", sizeof(ztxt));
        int_to_str(z10 % 10, nb); str_cat(ztxt, nb, sizeof(ztxt)); str_cat(ztxt, "x", sizeof(ztxt));
        draw_text_right(ix + iw - 16, iy + 12, ztxt, 1, g_view_zoom_q8 > 256 ? C_GREEN : C_GRAY);
        fill_rect(ix + 14, iy + 30, iw - 28, 1, 0xFF28323Eu);

        const char *fp = g_prints_files[g_prints_idx];
        const char *base = fp;
        for (const char *p = fp; *p; p++) if (*p == '/') base = p + 1;

        char v_file[44];
        str_copy(v_file, base, sizeof(v_file));
        if (g_prints_fsize > 0u) {
            str_cat(v_file, "  (", sizeof(v_file));
            int_to_str((int)((g_prints_fsize + 512u) >> 10), nb);
            str_cat(v_file, nb, sizeof(v_file));
            str_cat(v_file, " KB)", sizeof(v_file));
        }

        char v_dim[36];
        int sw = (g_prints_src_w > 0) ? g_prints_src_w : (g_prints_w * 2);
        int sh = (g_prints_src_h > 0) ? g_prints_src_h : (g_prints_h * 2);
        int_to_str(sw, nb); str_copy(v_dim, nb, sizeof(v_dim));
        str_cat(v_dim, " x ", sizeof(v_dim));
        int_to_str(sh, nb); str_cat(v_dim, nb, sizeof(v_dim));
        str_cat(v_dim, " px", sizeof(v_dim));

        const char *v_film = (ae && ae->stock_name[0]) ? ae->stock_name : "35mm Film Print";
        const char *v_date = (ae && ae->date_str[0]) ? ae->date_str : "Recorded on Roll";
        const char *v_lens = (ae && ae->lens_str[0]) ? ae->lens_str : (g_lens_name[0] ? g_lens_name : "Native / Manual");
        const char *v_gps  = (ae && ae->gps_str[0])  ? ae->gps_str  : "No GPS Metadata";

        const char *keys[6] = { "FILE", "SIZE", "FILM", "DATE", "LENS", "GPS" };
        const char *vals[6] = { v_file, v_dim, v_film, v_date, v_lens, v_gps };
        for (int r = 0; r < 6; r++) {
            int ry = iy + 40 + r * 23;
            draw_text(ix + 16, ry, keys[r], 1, C_DIM);
            draw_text(ix + 82, ry, vals[r], 1, (r == 2 || r == 0) ? C_WHITE : C_GRAY);
        }
    }

    /* 4. Symmetric Bottom Bar (y=428..480): [ < ]  |  [ R018_001.JPG  |  Portra 400 ] (tap for INFO)  |  [ > ] */
    fill_rect(0, 428, LW, 52, 0xFF07090Cu);
    fill_rect(0, 428, LW, 1, 0xFF1F262Fu);

    int has_prev = (g_prints_idx > 0);
    int has_next = (g_prints_idx + 1 < g_prints_count);
    fill_round_rect(14, 435, 68, 38, 8, C_TILE_BG, has_prev ? C_SLATE_EDGE : 0xFF1C2026u, 1);
    draw_triangle_left(48, 454, 8, has_prev ? C_WHITE : C_DIM);

    if (g_prints_count > 0) {
        const char *fp = g_prints_files[g_prints_idx];
        const char *base = fp;
        for (const char *p = fp; *p; p++) if (*p == '/') base = p + 1;
        char fbar[56];
        str_copy(fbar, base, sizeof(fbar));
        const RollArchiveEntry *ae = (g_view_roll_idx >= 0 && g_view_roll_idx < g_roll_arch_cnt)
                                     ? &g_roll_arch[g_view_roll_idx] : NULL;
        if (ae && ae->stock_name[0]) {
            str_cat(fbar, "  |  ", sizeof(fbar));
            str_cat(fbar, ae->stock_name, sizeof(fbar));
        }
        /* Clickable filename pill centered at x=400 (x=176..624, y=435..473) — tap to pop up PRINT INFO */
        fill_round_rect(176, 435, 448, 38, 8, g_view_show_info ? C_SLATE : C_TILE_BG,
                        g_view_show_info ? C_WHITE : C_SLATE_EDGE, g_view_show_info ? 2 : 1);
        draw_text_center_v(400, 454, fbar, 1, C_WHITE);
    }

    fill_round_rect(718, 435, 68, 38, 8, C_TILE_BG, has_next ? C_SLATE_EDGE : 0xFF1C2026u, 1);
    draw_triangle_right(752, 454, 8, has_next ? C_WHITE : C_DIM);
}

/* ---- PAGE_FILM_SET: Original M-Film 2-Column Split Settings in Cold Leica M11-P Style ---- */
static uint8_t g_mfilm_lens_pix[MFILM_LENS_W * MFILM_LENS_H];
static int     g_mfilm_lens_cached = -1;

static int film_lens_sprite_idx(void) {
    if (g_lens_active_idx < 0) return 0;
    const char *nm = g_lens_name;
    const char *fl = g_lens_focal;
    /* Match by lens name first (case-insensitive prefix) */
    if (nm[0] == 'J' || nm[0] == 'j') return 5; /* Jupiter-8 */
    if ((nm[0] == 'T' || nm[0] == 't') && (nm[1] == 'T' || nm[1] == 't')) return 4; /* TTArtisan 35/1.4 */
    if (nm[0] == 'E' || nm[0] == 'e') return 3; /* Elmarit-M 90/2.8 */
    if (nm[0] == 'N' || nm[0] == 'n') return 2; /* Noctilux-M 50/1.2 */
    if (nm[0] == 'S' && nm[1] == 'u' && nm[2] == 'm' && nm[3] == 'm' && nm[4] == 'i' && nm[5] == 'c') return 1; /* Summicron-M 35/2 */
    if (nm[0] == 'S' && nm[1] == 'u' && nm[2] == 'm' && nm[3] == 'm' && nm[4] == 'i' && nm[5] == 'l') return 0; /* Summilux-M 28/1.4 */
    /* Fallback by focal length */
    if (fl[0] == '9') return 3;
    if (fl[0] == '5') return 2;
    if (fl[0] == '3') return (g_lens_ap[0] == '1' && g_lens_ap[2] == '4') ? 4 : 1;
    return 0;
}

static void draw_lens_cartoon_sprite(int cx, int cy, int lidx) {
    if (lidx < 0 || lidx >= MFILM_LENS_COUNT) lidx = 0;
    if (g_mfilm_lens_cached != lidx) {
        const uint8_t *src = MFILM_LENS_RLE + MFILM_LENS_OFF[lidx];
        uint32_t len = MFILM_LENS_LEN[lidx];
        uint32_t i = 0;
        int out = 0;
        const int total = MFILM_LENS_W * MFILM_LENS_H;
        while (i < len && out < total) {
            uint8_t b = src[i++];
            if (b & 0x80u) {
                int run = (int)(b & 0x7Fu) + 3;
                uint8_t c = (i < len) ? src[i++] : 0;
                if (out + run > total) run = total - out;
                while (run-- > 0) g_mfilm_lens_pix[out++] = c;
            } else {
                g_mfilm_lens_pix[out++] = b;
            }
        }
        while (out < total) g_mfilm_lens_pix[out++] = 0;
        g_mfilm_lens_cached = lidx;
    }
    const uint32_t *pal = MFILM_LENS_PALS[lidx];
    int x0 = cx - (MFILM_LENS_W >> 1);
    int y0 = cy - (MFILM_LENS_H >> 1);
    for (int dy = 0; dy < MFILM_LENS_H; dy++) {
        int py = y0 + dy;
        if (py < 0 || py >= LH) continue;
        const uint8_t *srow = g_mfilm_lens_pix + dy * MFILM_LENS_W;
        uint32_t *drow = &canvas[py][0];
        for (int dx = 0; dx < MFILM_LENS_W; dx++) {
            int px = x0 + dx;
            if (px >= 0 && px < LW) drow[px] = pal[srow[dx]];
        }
    }
}

static void draw_cold_toggle(int x, int y, int on) {
    if (on) {
        fill_round_rect(x, y, 44, 22, 11, C_SLATE, 0xFF748B9Cu, 1);
        fill_circle(x + 33, y + 11, 7, C_WHITE);
    } else {
        fill_round_rect(x, y, 44, 22, 11, 0xFF13171Du, 0xFF313942u, 1);
        fill_circle(x + 11, y + 11, 7, 0xFF6B7480u);
    }
}

static void draw_film_set_preview(int row) {
    const int PX = 476, PY = 108, PW_C = 293, PH_C = 308;
    const int PCX = PX + (PW_C >> 1); /* 622 */
    fill_round_rect(PX, PY, PW_C, PH_C, 12, 0xFF0C0F14u, 0xFF232A33u, 1);

    /* Choose real 1:1 Film Memo Card stock (active roll, else current shelf card, else Portra 400) */
    int card_stk = g_film_active_idx;
    if (card_stk <= 0 || card_stk >= FILM_STOCK_COUNT) {
        int b = film_current_browse_idx();
        card_stk = (b > 0 && b < FILM_STOCK_COUNT) ? b : 1;
    }

    if (row == 0) {
        /* BLIND MODE: Real 1:1 Film Memo Card (replacing original canister photo!) */
        draw_film_memo_card(PCX, 198, 136, 136, 1, 256, card_stk);
        draw_text_center(PCX, 286, g_film_blind_mode ? "Blind Shooting" : "Preview Active", 2, C_WHITE);
        draw_text_center(PCX, 316, g_film_blind_mode ? "Sets native Q-View Off" : "Uses camera Q-View setting", 1, C_GRAY);
        draw_text_center(PCX, 336, "Tap card -> Native Menu", 1, C_DIM);
        draw_text_center(PCX, 390, "BLIND MODE", 1, 0xFF5A636Eu);
    } else if (row == 1) {
        /* PRINT SIZE: Original M-Film nested L / M / S bounding boxes in cold Leica monochrome */
        int ps = (g_film_jpg_q >= 0 && g_film_jpg_q < 3) ? g_film_jpg_q : 1;
        const int bx[3] = { PCX - 42, PCX - 69, PCX - 96 };
        const int by[3] = { 206, 170, 134 };
        const int bw[3] = { 84, 138, 192 };
        const int bh[3] = { 56, 92, 128 };
        const char *bl[3] = { "S", "M", "L" };

        /* Draw outer L -> M -> S frames */
        for (int k = 2; k >= 0; k--) {
            int act = (ps == k);
            uint32_t bg = act ? 0xFF1A252Fu : 0xFF0E1218u;
            uint32_t bd = act ? C_WHITE : 0xFF333B46u;
            fill_round_rect(bx[k], by[k], bw[k], bh[k], 3, bg, bd, act ? 2 : 1);
            draw_text(bx[k] + 7, by[k] + 6, bl[k], 1, act ? C_WHITE : 0xFF5A6470u);
        }
        /* Re-stroke active border on top so inner nested box borders never obscure it */
        fill_rect(bx[ps], by[ps], bw[ps], 2, C_WHITE);
        fill_rect(bx[ps], by[ps] + bh[ps] - 2, bw[ps], 2, C_WHITE);
        fill_rect(bx[ps], by[ps], 2, bh[ps], C_WHITE);
        fill_rect(bx[ps] + bw[ps] - 2, by[ps], 2, bh[ps], C_WHITE);

        const char *t_sz[3]  = { "Small  (0.3 MP)", "Medium  (1.2 MP)", "Large  (5.0 MP)" };
        const char *t_res[3] = { "684 x 456  -  JPEG Q85", "1368 x 912  -  JPEG Q90", "2736 x 1824  -  JPEG Q95" };
        const char *t_spd[3] = { "Fastest darkroom (~2s/fr)", "Balanced detail (~4.5s/fr)", "Half-sensor fine (~14s/fr)" };
        draw_text_center(PCX, 286, t_sz[ps], 2, C_WHITE);
        draw_text_center(PCX, 316, t_res[ps], 1, C_GRAY);
        draw_text_center(PCX, 336, t_spd[ps], 1, C_DIM);
        draw_text_center(PCX, 390, "PRINT SIZE", 1, 0xFF5A636Eu);
    } else if (row == 2) {
        /* DATE STAMP: Original M-Film mini print card restyled in cold Leica silver-gelatin monochrome */
        const int fx = PCX - 104, fy = 132, fw = 208, fh = 138;
        fill_round_rect(fx, fy, fw, fh, 4, 0xFFD0D8E0u, 0xFFD0D8E0u, 0);
        const int ix = fx + 4, iy = fy + 4, iw = fw - 8, ih = fh - 8; /* 200x130 */
        /* Cold silver-slate twilight sky gradient + layered monochrome alpine ridge */
        for (int dy = 0; dy < ih; dy++) {
            uint32_t *drow = &canvas[iy + dy][ix];
            int sky_r = 44 + (dy * 52) / ih;
            int sky_g = 55 + (dy * 56) / ih;
            int sky_b = 66 + (dy * 58) / ih;
            uint32_t sky_c = 0xFF000000u | ((uint32_t)sky_r << 16) | ((uint32_t)sky_g << 8) | (uint32_t)sky_b;
            for (int dx = 0; dx < iw; dx++) {
                /* Far ridge profile */
                int d1 = dx - 54; if (d1 < 0) d1 = -d1;
                int d2 = dx - 142; if (d2 < 0) d2 = -d2;
                int far_y = 84 - (d1 < 64 ? ((64 - d1) * 28) / 64 : 0)
                               - (d2 < 74 ? ((74 - d2) * 34) / 74 : 0);
                /* Near foreground ridge */
                int d3 = dx - 96; if (d3 < 0) d3 = -d3;
                int near_y = 98 - (d3 < 90 ? ((90 - d3) * 18) / 90 : 0);
                if (dy >= near_y) drow[dx] = 0xFF10151Bu;
                else if (dy >= far_y) drow[dx] = 0xFF232D37u;
                else drow[dx] = sky_c;
            }
        }
        /* Pale silver moon disc */
        fill_circle(ix + 150, iy + 32, 11, 0xFFE6ECF2u);
        /* Authentic compact-camera quartz date stamp in bottom-right corner when ON */
        if (g_film_date_stamp) {
            draw_text_right(ix + iw - 9, iy + ih - 19, "'26 12 02", 1, 0xFF3A1A08u);
            draw_text_right(ix + iw - 10, iy + ih - 20, "'26 12 02", 1, 0xFFE8863Au);
        }
        draw_text_center(PCX, 286, g_film_date_stamp ? "Date Stamp On" : "Date Stamp Off", 2, C_WHITE);
        draw_text_center(PCX, 316, g_film_date_stamp ? "The day, on every print" : "Clean unprinted corner", 1, C_GRAY);
        draw_text_center(PCX, 336, "Reads EXIF capture date", 1, C_DIM);
        draw_text_center(PCX, 390, "DATE STAMP", 1, 0xFF5A636Eu);
    } else if (row == 3) {
        /* FILM GRAIN: Live monochrome silver-halide noise preview across a tonal wedge */
        int gl = (g_film_grain_lvl >= 0 && g_film_grain_lvl < 4) ? g_film_grain_lvl : 2;
        int pct = film_grain_pct();
        const int gx = PCX - 102, gy = 136, gw = 204, gh = 128;
        fill_round_rect(gx - 2, gy - 2, gw + 4, gh + 4, 4, 0xFF161B22u, 0xFF333B46u, 1);
        uint32_t rng = 0x51A7F3C9u ^ (uint32_t)(gl * 2654435761u);
        for (int dy = 0; dy < gh; dy++) {
            uint32_t *drow = &canvas[gy + dy][gx];
            for (int dx = 0; dx < gw; dx++) {
                int base = 24 + (dx * 196) / gw;
                int v = base;
                if (pct > 0) {
                    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
                    int n = (int)(rng & 255u) - 128;
                    int mid = 256 - ((base > 128 ? base - 128 : 128 - base) << 1);
                    int amp = (pct * 22) / 100;
                    v = base + ((n * amp * (mid + 96)) >> 13);
                    if (v < 0) v = 0; else if (v > 255) v = 255;
                }
                int b_ch = v + 6; if (b_ch > 255) b_ch = 255;
                drow[dx] = 0xFF000000u | ((uint32_t)v << 16) | ((uint32_t)v << 8) | (uint32_t)b_ch;
            }
        }
        static const char *const G_TITLES[4] = { "Grain Off", "Subtle Grain", "Normal Grain", "Heavy Grain" };
        static const char *const G_SUBS[4]   = { "0%  -  Clean digital base", "60%  -  Fine ISO 100 texture", "100%  -  Organic ISO 400", "155%  -  Gritty pushed 3200" };
        draw_text_center(PCX, 286, G_TITLES[gl], 2, C_WHITE);
        draw_text_center(PCX, 316, G_SUBS[gl], 1, C_GRAY);
        draw_text_center(PCX, 336, "Midtone silver-halide model", 1, C_DIM);
        draw_text_center(PCX, 390, "FILM GRAIN", 1, 0xFF5A636Eu);
    } else if (row == 4) {
        /* HALATION: Minimalist dark night highlight glow preview */
        int hl = (g_film_hal_lvl >= 0 && g_film_hal_lvl < 3) ? g_film_hal_lvl : 1;
        const int hx = PCX - 102, hy = 136, hw = 204, hh = 128;
        const int lcx = PCX, lcy = hy + 62;
        fill_round_rect(hx - 2, hy - 2, hw + 4, hh + 4, 4, 0xFF0A0D12u, 0xFF333B46u, 1);
        int rad = (hl == 0) ? 0 : ((hl == 1) ? 28 : 44);
        int hgain = (hl == 0) ? 0 : ((hl == 1) ? 145 : 225);
        for (int dy = 0; dy < hh; dy++) {
            uint32_t *drow = &canvas[hy + dy][hx];
            int py = hy + dy;
            int dyc = py - lcy;
            for (int dx = 0; dx < hw; dx++) {
                int px = hx + dx;
                int dxc = px - lcx;
                int d2 = dxc * dxc + dyc * dyc;
                int r = 10, g = 13, b = 18;
                if (dy > 96) { r = 18; g = 22; b = 28; } /* subtle dark horizon */
                if (rad > 0 && d2 < rad * rad) {
                    /* Soft cubic falloff red-amber emulsion halation bloom */
                    int f = rad * rad - d2;
                    int s = (int)(((uint32_t)f * (uint32_t)hgain) / (uint32_t)(rad * rad));
                    r += s;
                    g += (s * 42) >> 8;
                    b += (s * 14) >> 8;
                }
                if (d2 <= 49) {
                    int core = 255 - (d2 * 3);
                    if (core > r) r = core;
                    if (core > g) g = core;
                    if (core > b) b = core;
                }
                if (r > 255) r = 255;
                if (g > 255) g = 255;
                if (b > 255) b = 255;
                drow[dx] = 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
            }
        }
        static const char *const H_TITLES[3] = { "Halation Off", "Normal Halation", "Strong Halation" };
        static const char *const H_SUBS[3]   = { "0%  -  Crisp highlights", "100%  -  Subtle film-base rim", "160%  -  Cinema ECN-2 bloom" };
        draw_text_center(PCX, 286, H_TITLES[hl], 2, C_WHITE);
        draw_text_center(PCX, 316, H_SUBS[hl], 1, C_GRAY);
        draw_text_center(PCX, 336, "Around bright light sources", 1, C_DIM);
        draw_text_center(PCX, 390, "HALATION", 1, 0xFF5A636Eu);
    } else if (row == 5) {
        /* DEVELOPED PRINTS: Real 1:1 Film Memo Card + 2x2 Contact Sheet Preview */
        draw_film_memo_card(PCX - 62, 198, 100, 100, 1, 256, card_stk);
        /* Miniature 2x2 monochrome contact sheet on right */
        for (int i = 0; i < 4; i++) {
            int cx = PCX + 2 + (i % 2) * 56;
            int cy = 152 + (i / 2) * 48;
            fill_round_rect(cx, cy, 48, 38, 2, 0xFF1A2028u, 0xFF444E5Au, 1);
            fill_rect(cx + 4, cy + 4, 40, 26, (i == 0) ? C_SLATE : 0xFF28303Au);
            fill_rect(cx + 4, cy + 20, 40, 10, 0xFF12161Cu);
        }
        draw_text_center(PCX, 286, "Developed Prints", 2, C_WHITE);
        draw_text_center(PCX, 316, "/DCIM/100MFILM/", 1, C_GRAY);
        draw_text_center(PCX, 336, "Tap to view finished album", 1, C_DIM);
        draw_text_center(PCX, 390, "DARKROOM PRINTS", 1, 0xFF5A636Eu);
    } else {
        /* MANUAL LENS: Cartoonized frontal lens photo positioned cleanly upward inside preview card */
        draw_lens_cartoon_sprite(PCX, 186, film_lens_sprite_idx());

        char ltitle[28], lspec[36];
        if (g_lens_active_idx >= 0) {
            str_copy(ltitle, g_lens_name[0] ? g_lens_name : "Manual M-Lens", sizeof(ltitle));
            lspec[0] = 0;
            if (g_lens_focal[0]) { str_cat(lspec, g_lens_focal, sizeof(lspec)); str_cat(lspec, "mm", sizeof(lspec)); }
            if (g_lens_ap[0])    { str_cat(lspec, "  f/", sizeof(lspec)); str_cat(lspec, g_lens_ap, sizeof(lspec)); }
            if (!lspec[0]) str_copy(lspec, "Custom EXIF Profile", sizeof(lspec));
        } else {
            str_copy(ltitle, "Uncoded Lens", sizeof(ltitle));
            str_copy(lspec, "No EXIF lens metadata", sizeof(lspec));
        }
        draw_text_center(PCX, 278, ltitle, 2, C_WHITE);
        draw_text_center(PCX, 308, lspec, 2, C_GRAY);
        draw_text_center(PCX, 340, "Tap to select or edit lens", 1, C_DIM);
        draw_text_center(PCX, 390, "MANUAL LENS", 1, 0xFF5A636Eu);
    }
}

static void render_film_settings_screen(const CamState *st) {
    fill_rect(0, 0, LW, LH, C_BLACK);
    draw_top_header(st, "FILM LAB", 1);

    /* Subtle monochrome active roll badge in top header (mirroring M-Film top bar) */
    if (g_film_active_idx > 0 && g_film_active_idx < FILM_STOCK_COUNT) {
        char rtag[32], nb[12];
        str_copy(rtag, FILM_STOCKS[g_film_active_idx].code, sizeof(rtag));
        str_cat(rtag, "  ", sizeof(rtag));
        int_to_str(g_roll_count, nb); str_cat(rtag, nb, sizeof(rtag));
        str_cat(rtag, "/", sizeof(rtag));
        int_to_str(g_roll_exp, nb); str_cat(rtag, nb, sizeof(rtag));
        draw_text_right(638, 20, rtag, 1, C_GRAY);
    } else {
        draw_text_right(638, 20, "NO ROLL", 1, C_DIM);
    }

    /* Original M-Film Heading + Subtitle on Left */
    draw_text(31, 56, "Settings", 3, C_WHITE);
    draw_text(31, 86, "The prints, the film lab, the roll", 1, C_DIM);

    static const char *const SIZE_NAMES[3]  = { "Small", "Medium", "Large" };
    static const char *const GRAIN_NAMES[4] = { "Off", "Subtle", "Normal", "Heavy" };
    static const char *const HAL_NAMES[3]   = { "Off", "Normal", "Strong" };

    char lens_val[20];
    if (g_lens_active_idx >= 0 && g_lens_focal[0]) {
        str_copy(lens_val, g_lens_focal, sizeof(lens_val));
        str_cat(lens_val, "mm", sizeof(lens_val));
        if (g_lens_ap[0]) { str_cat(lens_val, " f/", sizeof(lens_val)); str_cat(lens_val, g_lens_ap, sizeof(lens_val)); }
    } else {
        str_copy(lens_val, "Uncoded", sizeof(lens_val));
    }

    static const char *const LABELS[7] = {
        "Blind mode",
        "Print size",
        "Date stamp",
        "Film grain",
        "Halation",
        "Developed prints",
        "Manual lens"
    };
    const char *vals[7] = {
        "",
        SIZE_NAMES[(g_film_jpg_q >= 0 && g_film_jpg_q < 3) ? g_film_jpg_q : 1],
        "",
        GRAIN_NAMES[(g_film_grain_lvl >= 0 && g_film_grain_lvl < 4) ? g_film_grain_lvl : 2],
        HAL_NAMES[(g_film_hal_lvl >= 0 && g_film_hal_lvl < 3) ? g_film_hal_lvl : 1],
        "Album",
        lens_val
    };
    /* Kind: 0=toggle, 1=selector, 2=submenu */
    static const uint8_t KINDS[7] = { 0, 1, 0, 1, 1, 2, 2 };

    if (g_film_set_row < 0) g_film_set_row = 0;
    if (g_film_set_row > 6) g_film_set_row = 6;
    int sel = g_film_set_row;

    /* Left Settings List (7 rows x 44px = y=108..416) */
    for (int r = 0; r < 7; r++) {
        int ry = 108 + r * 44;
        int cy = ry + 22;
        int is_sel = (r == sel);

        if (is_sel) {
            fill_round_rect(28, ry + 1, 426, 42, 6, 0xFF10151Cu, 0xFF222A34u, 1);
            fill_rect(28, ry + 7, 3, 30, C_WHITE);
        } else if (r < 6 && r + 1 != sel) {
            fill_rect(34, ry + 43, 414, 1, 0xFF171B21u);
        }

        draw_text(44, cy - 7, LABELS[r], 2, is_sel ? C_WHITE : 0xFFB0B8C2u);

        if (KINDS[r] == 0) {
            int on = (r == 0) ? g_film_blind_mode : g_film_date_stamp;
            draw_cold_toggle(394, ry + 11, on);
        } else if (KINDS[r] == 1) {
            int vw = text_width(vals[r], 2);
            int vx = 424 - vw;
            draw_text(vx, cy - 7, vals[r], 2, is_sel ? C_WHITE : 0xFF9EA7B2u);
            if (is_sel) {
                draw_triangle_left(vx - 11, cy, 4, 0xFF7A8B9Bu);
                draw_triangle_right(435, cy, 4, 0xFF7A8B9Bu);
            }
        } else {
            draw_text_right(422, cy - 7, vals[r], 2, is_sel ? C_WHITE : 0xFF9EA7B2u);
            draw_triangle_right(435, cy, 4, is_sel ? C_WHITE : 0xFF56606Cu);
        }
    }

    /* Right Dynamic Visual Preview Card */
    draw_film_set_preview(sel);

    /* Bottom Footer Hint Bar (Original M-Film 1-line description + clean touch guide) */
    static const char *const HINTS[7] = {
        "Hides post-shot preview while a roll is loaded; restores Q-View after.",
        "How big the darkroom develops. Bigger prints keep more detail and take longer.",
        "The day it was shot in the corner of each print, like a compact's data back.",
        "Midtone silver-halide film grain added during darkroom development.",
        "Subtle emulsion glow around bright highlights and night lights.",
        "Browse your finished film prints saved in /DCIM/100MFILM/.",
        "Pick or edit your manual M-mount lens for automatic EXIF tagging."
    };
    fill_rect(28, 424, 741, 1, 0xFF1D2229u);
    draw_text(31, 434, HINTS[sel], 1, 0xFF9AA3AEu);
    draw_text(31, 456, "TAP ROW  Select / Change", 1, 0xFF545E68u);
    draw_text_right(769, 456, (sel == 0) ? "TAP PREVIEW  Native Menu" : "TAP PREVIEW  Toggle / Open", 1, 0xFF545E68u);
}

/* Independent Film Lab stock selector — NEVER alters camera ISP/WB/ISO for outside shooting! */
static void film_apply_recipe(CamState *st, int stock_idx, MenuWrites *mw, uint32_t now, int *iso_changed) {
    (void)st; (void)mw; (void)now;
    if (stock_idx < 0 || stock_idx >= FILM_STOCK_COUNT) stock_idx = 0;
    g_film_active_idx = stock_idx;
    if (iso_changed) *iso_changed = 0;
    film_cfg_save();
}

#endif /* LEICA_FILM_H */
