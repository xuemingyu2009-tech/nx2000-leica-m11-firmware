/*
 * Host bridge compiling the REAL src/leica_m11.c into a macOS shared library
 * for pixel-exact interactive browser simulation of NX2000 + Leica M11-P UI.
 */
#define HOST_PREVIEW 1
#include <stdio.h>
#include <string.h>

/* Avoid macro/declaration conflicts with host libc while including real leica_m11.c */
#undef NULL
#define memset m11_memset
#define memcpy m11_memcpy
#include "../src/leica_m11.c"
#undef memset
#undef memcpy

typedef struct {
    CamState st;
    int view_mode;
    int page;
    int menu_page;
    int menu_row;
    int native_origin;
    char native_mode[16]; /* "pb", "menu", "fn" */
    int dial_pos;         /* 0..15 matching esp32 knob_8421.c */
    int rec_active;
    int s1_held;
    int power_on;
    int ev_dragging;
    int list_dragging;
    int list_press_y;
    int list_start_scroll;
    int list_moved;
    int quick_dragging;
    int quick_press_x;
    int quick_start_scroll;
    int quick_moved;
    char last_exif_summary[96];
    char last_event[96];
} SimCtx;

static SimCtx g_sim;

static const int32_t KNOB_SHUTTER_VALS[16] = {
    0, -96, -16, 0, 16, 32, 48, 64, 80, 96, 112, 128, 144, 160, 176, 192
};
static const char *const KNOB_LABELS[16] = {
    "A (Auto)", "B (BULB)", "2 s", "1 s", "1/2", "1/4", "1/8", "1/15",
    "1/30", "1/60", "1/125", "1/250", "1/500", "1/1000", "1/2000", "1/4000"
};

static void sim_update_storage_str(void) {
    char num[16];
    g_sim.st.storage_str[0] = 0;
    if (g_sim.st.remain_shots >= 1000u) {
        int_to_str((int)(g_sim.st.remain_shots / 1000u), num);
        str_cat(g_sim.st.storage_str, num, sizeof(g_sim.st.storage_str));
        str_cat(g_sim.st.storage_str, "k free / 284 GB", sizeof(g_sim.st.storage_str));
    } else {
        int_to_str((int)g_sim.st.remain_shots, num);
        str_cat(g_sim.st.storage_str, num, sizeof(g_sim.st.storage_str));
        str_cat(g_sim.st.storage_str, " free / 284 GB", sizeof(g_sim.st.storage_str));
    }
}

static void sim_set_event(const char *msg) {
    snprintf(g_sim.last_event, sizeof(g_sim.last_event), "%s", msg);
}

void sim_init(void) {
    memset(&g_sim, 0, sizeof(g_sim));
    g_sim.st.ss_val = 160;        /* 1/1000 */
    g_sim.st.ss_other_val = 117;  /* 1/160 AE */
    g_sim.st.fno_val = 41;        /* F2.4 */
    g_sim.st.fno_other_val = 41;
    g_sim.st.iso_val = 0;         /* AUTO ISO */
    g_sim.st.iso_1_3_val = 0;
    g_sim.st.iso_step_val = 0;
    g_sim.st.iso_auto_max = 4;    /* 3200 */
    g_sim.st.iso_auto_max3 = 14;  /* 3200 */
    g_sim.st.ev_val = 6;          /* -1.0 EV */
    g_sim.st.mode_val = 0;        /* P (Auto Shutter) */
    g_sim.st.quality_val = 3;     /* RAW / DNG */
    g_sim.st.wb_val = 0;          /* AWB */
    g_sim.st.meter_val = 0;       /* Multi-field */
    g_sim.st.drive_val = 0;       /* Single */
    g_sim.st.peaking_val = 0;
    g_sim.st.grid_val = 0;
    g_sim.st.nolens_val = 0;
    g_sim.st.cspace_val = 0;
    g_sim.st.effect_val = 0;
    g_sim.st.aflamp_val = 1;
    g_sim.st.qview_val = 0;       /* Off (Direct Samsung prefman 0x294 injection) */
    g_sim.st.powersave_val = 0;   /* Off (Direct Samsung prefman 0x2ac/0x304 injection) */
    g_sim.st.dis_pwrsave = 1;
    g_sim.st.sound_val = 2;
    g_sim.st.bat_level = 3;       /* 75% */
    g_sim.st.live_m_ev = 9;       /* 0.0 EV */
    g_sim.st.wifi_on = 1;         /* MultiNX active */
    g_sim.st.remain_shots = 711;
    sim_update_storage_str();

    g_miso_val = 4;               /* 800 */
    g_miso_1_3_val = 10;          /* 800 */
    g_quick_mode = QUICK_NONE;
    g_quick_scroll = 0;
    g_list_kind = LIST_MISO;
    g_list_scroll = 0;

    lens_presets_defaults();
    g_lens_field = 0;
    g_lens_kb_num = 0;
    g_lens_kb_shift = 0;
    g_lens_fresh = 0;

    g_sim.view_mode = VIEW_FULL;
    g_sim.page = PAGE_STATUS;
    g_sim.menu_page = 0;
    g_sim.menu_row = 0;
    g_sim.dial_pos = 0;           /* A (Auto -> P Mode) */
    g_sim.power_on = 1;

    /* Default live ATGM336H GPS demo telemetry (Shanghai; tap map or badge to preview states) */
    memset(&g_gps, 0, sizeof(g_gps));
    g_gps.link = 1;
    g_gps.sleeping = 0;
    g_gps.fix = 1;
    g_gps.lat_e5 = 3113260;
    g_gps.lon_e5 = 12144040;
    g_gps.alt_m = 25;
    g_gps.sats = 8;
    g_gps.vis_sats = 16;
    g_gps.gps_used = 5;
    g_gps.bd_used = 3;
    g_gps.gps_sig = 6;
    g_gps.bd_sig = 4;
    g_gps.gps_vis = 9;
    g_gps.bd_vis = 7;
    g_gps.rx_cnt = 420;
    g_gps.esp_up_sec = 8075;   /* 02:14:35 */
    g_gps.esp_slp_sec = 5183;  /* 01:26:23 */
    g_esp_up_base = 8075;
    g_esp_slp_base = 5183;
    g_esp_up_valid = 1;
    str_copy(g_gps.utc_time, "11:30:51", sizeof(g_gps.utc_time));
    str_copy(g_gps.utc_date, "2026-12-05", sizeof(g_gps.utc_date));

    /* Default Leica FOTOS live transfer telemetry for simulator preview */
    memset(&g_fotos_stat, 0, sizeof(g_fotos_stat));
    g_fotos_stat.srv_alive = 1;
    g_fotos_stat.tx_count = 3;
    str_copy(g_fotos_stat.client_ip, "192.168.0.31", sizeof(g_fotos_stat.client_ip));
    str_copy(g_fotos_stat.last_file, "R018_004.JPG", sizeof(g_fotos_stat.last_file));

    /* Seed 4 realistic developed film rolls for Roll Shelf & Standalone Viewer verification */
    g_roll_arch_cnt = 4;
    g_roll_arch_page = 0;
    const struct { int r; int fc; int si; const char *sn; const char *dt; const char *ln; const char *gp; } demo_rolls[4] = {
        { 18, 12, 1, "Portra 400",     "2026-12-06 14:10", "TTArtisan-M 35mm f/1.4", "31.1327 N 121.4404 E" },
        { 17, 24, 8, "Tri-X 400",      "2026-12-05 18:45", "Summilux-M 28mm f/1.4",  "31.2304 N 121.4737 E" },
        { 16,  8, 11,"CineStill 800T", "2026-12-04 21:20", "Noctilux-M 50mm f/1.2",  "35.6762 N 139.6503 E" },
        { 15, 36, 4, "Velvia 50",      "2026-12-01 09:15", "Summicron-M 35mm f/2",   "37.7749 N 122.4194 W" }
    };
    for (int i = 0; i < 4; i++) {
        memset(&g_roll_arch[i], 0, sizeof(RollArchiveEntry));
        g_roll_arch[i].roll_num    = demo_rolls[i].r;
        g_roll_arch[i].frame_count = demo_rolls[i].fc;
        g_roll_arch[i].stock_idx   = demo_rolls[i].si;
        str_copy(g_roll_arch[i].stock_name, demo_rolls[i].sn, sizeof(g_roll_arch[i].stock_name));
        str_copy(g_roll_arch[i].date_str,   demo_rolls[i].dt, sizeof(g_roll_arch[i].date_str));
        str_copy(g_roll_arch[i].lens_str,   demo_rolls[i].ln, sizeof(g_roll_arch[i].lens_str));
        str_copy(g_roll_arch[i].gps_str,    demo_rolls[i].gp, sizeof(g_roll_arch[i].gps_str));
    }
    g_esp_sleep_toast = 0;

    snprintf(g_sim.last_exif_summary, sizeof(g_sim.last_exif_summary), "Wait for shot...");
    sim_set_event("Ready - Leica M11-P UI + MultiNX 8421 Dial + GPS");
}

static void sim_enter_pill(const char *mode_name) {
    g_sim.native_origin = g_sim.view_mode;
    snprintf(g_sim.native_mode, sizeof(g_sim.native_mode), "%s", mode_name ? mode_name : "pb");
    g_sim.view_mode = VIEW_PILL;
    g_quick_mode = QUICK_NONE;
}

static void sim_exit_pill(void) {
    if (g_sim.native_origin == VIEW_LIVEVIEW) {
        g_sim.view_mode = VIEW_LIVEVIEW;
    } else {
        g_sim.view_mode = VIEW_FULL;
    }
}

void sim_dial(int pos) {
    if (!g_sim.power_on) return;
    if (g_gps.sleeping) {
        g_gps.sleeping = 0;
        g_gps.sleep_pending = 0;
        g_gps.link = 1;
        g_esp_sleep_toast = 0;
    }
    pos &= 15;
    g_sim.dial_pos = pos;
    if (pos == 0) {
        g_sim.st.mode_val = 0; /* P (Auto Shutter) */
        sim_set_event("Dial -> A (Auto Shutter -> P Mode)");
    } else if (pos == 1) {
        g_sim.st.mode_val = 3; /* M (Bulb only) */
        g_sim.st.ss_val = KNOB_SHUTTER_VALS[pos];
        sim_set_event("Dial [0x1] -> B (BULB -> M Mode)");
    } else {
        g_sim.st.mode_val = 2; /* S (Shutter Priority) */
        g_sim.st.ss_val = KNOB_SHUTTER_VALS[pos];
        char msg[80];
        snprintf(msg, sizeof(msg), "Dial [0x%X] -> %s (S Mode, 0x10=%d)", pos, KNOB_LABELS[pos], g_sim.st.ss_val);
        sim_set_event(msg);
    }
}

/* Physical keys: 1=HOME(LV), 2=PLAY, 3=REC, 4=S1_DOWN, 5=S1_UP, 6=S2_SHOT, 7=POWER */
void sim_key(int key_id) {
    if (key_id == 7) {
        g_sim.power_on = !g_sim.power_on;
        g_sim.rec_active = 0;
        if (g_sim.power_on) {
            g_sim.view_mode = VIEW_FULL;
            g_sim.page = PAGE_STATUS;
            g_quick_mode = QUICK_NONE;
            sim_set_event("Camera Power ON");
        } else {
            sim_set_event("Camera Power OFF");
        }
        return;
    }
    if (!g_sim.power_on) return;

    if (key_id == 1) { /* HOME -> LiveView toggle */
        if (g_sim.view_mode == VIEW_PILL) {
            sim_set_event("HOME ignored in Native Menu/Playback (tap [M] to return)");
            return;
        }
        g_quick_mode = QUICK_NONE;
        g_sim.ev_dragging = 0;
        g_sim.list_dragging = 0;
        if (g_sim.view_mode == VIEW_LIVEVIEW) {
            g_sim.view_mode = VIEW_FULL;
            g_sim.page = PAGE_STATUS;
            sim_set_event("HOME -> Leica Status Screen");
        } else {
            g_sim.view_mode = VIEW_LIVEVIEW;
            sim_set_event("HOME -> LiveView (Full-Width HUD)");
        }
    } else if (key_id == 2) { /* PLAY -> Context-aware: Film pages -> Roll Shelf; Home/LV -> Native Playback */
        g_sim.rec_active = 0;
        int in_film_ctx = (g_sim.view_mode == VIEW_FULL &&
                           (g_sim.page == PAGE_FILM || g_sim.page == PAGE_ROLL || g_sim.page == PAGE_FILM_SET ||
                            g_sim.page == PAGE_DARKROOM || g_sim.page == PAGE_PRINTS || g_sim.page == PAGE_ROLL_VIEW));
        if (in_film_ctx) {
            if (g_sim.page == PAGE_ROLL_VIEW) {
                prints_reset_zoom();
                g_sim.page = PAGE_PRINTS;
                sim_set_event("PLAY -> Film Roll Shelf");
            } else if (g_sim.page == PAGE_PRINTS) {
                g_sim.page = (g_roll_return_page == PAGE_ROLL && g_film_active_idx > 0) ? PAGE_ROLL : PAGE_FILM;
                sim_set_event("PLAY -> Return to Film Page");
            } else {
                g_roll_return_page = (g_sim.page == PAGE_ROLL) ? PAGE_ROLL : PAGE_FILM;
                g_roll_arch_page = 0;
                g_sim.page = PAGE_PRINTS;
                sim_set_event("PLAY (Film) -> Roll-by-Roll Film Archive");
            }
        } else if (g_sim.view_mode != VIEW_PILL) {
            sim_enter_pill("pb");
            sim_set_event("PLAY -> Clean Samsung Playback (press PLAY or S1 to return)");
        } else {
            sim_exit_pill();
            sim_set_event("PLAY -> Return to Leica UI");
        }
    } else if (key_id == 3) { /* REC -> Remapped to MF+ Magnify Focus / Peaking */
        if (g_sim.view_mode == VIEW_PILL) sim_exit_pill();
        g_quick_mode = QUICK_NONE;
        g_sim.view_mode = VIEW_LIVEVIEW;
        g_sim.rec_active = !g_sim.rec_active;
        sim_set_event(g_sim.rec_active ? "REC -> MF+ 5x Magnify Focus ON (st touch 36 286)" : "REC -> MF+ Magnify Focus OFF");
    } else if (key_id == 4) { /* S1 Half-Press */
        g_sim.s1_held = 1;
        if (g_sim.view_mode == VIEW_PILL && str_equal(g_sim.native_mode, "pb")) {
            sim_exit_pill();
            sim_set_event("Half-Shutter (S1) -> Exit Playback & Focus");
        } else {
            sim_set_event("Half-Shutter (S1) -> AF Lock & Live AE Metering");
        }
    } else if (key_id == 5) { /* S1 Release */
        g_sim.s1_held = 0;
    } else if (key_id == 6) { /* S2 Full Shutter Shot */
        if (g_sim.view_mode == VIEW_PILL && str_equal(g_sim.native_mode, "pb")) {
            sim_exit_pill();
        }
        if (g_sim.st.remain_shots > 0) g_sim.st.remain_shots--;
        sim_update_storage_str();
        /* Only photos taken on the standalone Film Simulation pages enter the Film Roll */
        if (g_film_active_idx > 0 && g_sim.view_mode == VIEW_FULL &&
            (g_sim.page == PAGE_ROLL || g_sim.page == PAGE_FILM)) {
            static int sim_shot_seq = 2760;
            char spath[64];
            snprintf(spath, sizeof(spath), "/mnt/mmc/DCIM/104PHOTO/SAM_%04d.JPG", ++sim_shot_seq);
            roll_record_shot(spath, &g_sim.st);
        }
        if (g_lens_active_idx >= 0) {
            char lm[48];
            exif_build_lens_model(lm, sizeof(lm));
            uint32_t fx10 = parse_decimal_scaled(g_lens_focal, 10u);
            uint32_t f35 = (fx10 > 0) ? udiv32(fx10 * 15u + 50u, 100u, NULL) : 0u;
            snprintf(g_sim.last_exif_summary, sizeof(g_sim.last_exif_summary),
                     "%s (35mm:%umm)", lm[0] ? lm : "Manual", f35);
            char msg[96];
            snprintf(msg, sizeof(msg), "Shot! Auto EXIF -> %s", g_sim.last_exif_summary);
            sim_set_event(msg);
        } else {
            snprintf(g_sim.last_exif_summary, sizeof(g_sim.last_exif_summary), "Uncoded (no EXIF lens)");
            sim_set_event("Shutter (S2) -> Captured Frame (Uncoded)");
        }
    }
}

/* Exposed directly to sim/server.py so real downloadable JPEGs are EXIF-stamped by the exact C code */
int sim_stamp_jpeg(uint8_t *buf, int len, int cap) {
    if (g_lens_active_idx < 0) return len;
    uint32_t focal_x10 = parse_decimal_scaled(g_lens_focal, 10u);
    uint32_t focal35 = (focal_x10 > 0) ? udiv32(focal_x10 * 15u + 50u, 100u, NULL) : 0u;
    uint32_t fnum_x100 = parse_decimal_scaled(g_lens_ap, 100u);
    char lm[48];
    exif_build_lens_model(lm, sizeof(lm));
    int nl = exif_patch_app1_buf(buf, len, cap, focal_x10, focal35, fnum_x100, lm);
    return (nl > 0) ? nl : len;
}

/* etype: 4=ButtonPress, 5=ButtonRelease, 6=Motion */
void sim_touch(int etype, int lx, int ly) {
    if (!g_sim.power_on) return;
    if (lx < 0) lx = 0;
    if (lx >= LW) lx = LW - 1;
    if (ly < 0) ly = 0;
    if (ly >= LH) ly = LH - 1;

    /* 1. LiveView EV drag */
    if (g_sim.view_mode == VIEW_LIVEVIEW &&
            (g_sim.ev_dragging == 2 || (etype == 4 && ly >= LH - LV_BOT_H && lx >= 285 && lx <= 515))) {
        g_sim.ev_dragging = (etype == 5) ? 0 : 2;
        int target = ev_index((lx - 310 + 5) / 10);
        if (target != g_sim.st.ev_val && g_sim.st.mode_val != 3 && g_sim.st.mode_val != 9) {
            preview_ev(&g_sim.st, target);
            char msg[64];
            snprintf(msg, sizeof(msg), "LV EV Drag -> %s", EV_NAMES[g_sim.st.ev_val]);
            sim_set_event(msg);
        }
        return;
    }

    /* 2. Inline Home screen EV ruler slide drag (no second PAGE_EV!) */
    if (g_sim.view_mode != VIEW_FULL || g_sim.page != PAGE_STATUS || g_quick_mode != QUICK_NONE) {
        if (g_sim.ev_dragging == 3) g_sim.ev_dragging = 0;
    }
    if (g_sim.view_mode == VIEW_FULL && g_sim.page == PAGE_STATUS && g_quick_mode == QUICK_NONE &&
            (g_sim.ev_dragging == 3 || (etype == 4 && hit_box(lx, ly, 256, 62, 288, 98)))) {
        g_sim.ev_dragging = (etype != 5) ? 3 : 0;
        int target = ev_index((lx - 265 + 7) / 15);
        if (target != g_sim.st.ev_val && g_sim.st.mode_val != 3 && g_sim.st.mode_val != 9) {
            preview_ev(&g_sim.st, target);
            char msg[64];
            snprintf(msg, sizeof(msg), "Home EV Slide -> %s", EV_NAMES[g_sim.st.ev_val]);
            sim_set_event(msg);
        }
        return;
    }

    /* 2b. PAGE_EV slider drag (if opened from Main Menu) */
    if (g_sim.view_mode != VIEW_FULL || g_sim.page != PAGE_EV || g_sim.ev_dragging == 2 || g_sim.ev_dragging == 3) {
        if (g_sim.ev_dragging == 1) g_sim.ev_dragging = 0;
    }
    if (g_sim.view_mode == VIEW_FULL && g_sim.page == PAGE_EV &&
            (g_sim.ev_dragging == 1 || (etype == 4 && hit_box(lx, ly, 68, 190, 664, 220)))) {
        g_sim.ev_dragging = (etype != 5) ? 1 : 0;
        int target = ev_index((lx - 76 + 18) / 36);
        if (target != g_sim.st.ev_val && g_sim.st.mode_val != 3 && g_sim.st.mode_val != 9) {
            preview_ev(&g_sim.st, target);
            char msg[64];
            snprintf(msg, sizeof(msg), "EV Slider -> %s", EV_NAMES[g_sim.st.ev_val]);
            sim_set_event(msg);
        }
        return;
    }

    /* 3. PAGE_LIST vertical scroll + tap (ISO, ISO Range, Split Lens Profiles) */
    if (g_sim.view_mode != VIEW_FULL || g_sim.page != PAGE_LIST) g_sim.list_dragging = 0;
    if (g_sim.view_mode == VIEW_FULL && g_sim.page == PAGE_LIST) {
        if (g_list_kind == LIST_LENS) {
            if (etype == 4) {
                if (g_lens_active_idx >= 0 && hit_box(lx, ly, 474, 0, 84, 52)) {
                    lens_begin_edit(g_lens_active_idx);
                    g_sim.page = PAGE_LENS;
                    sim_set_event("Edit Lens Profile");
                    return;
                }
                if (hit_box(lx, ly, 558, 0, 84, 52)) {
                    lens_begin_add();
                    g_sim.page = PAGE_LENS;
                    sim_set_event("New Lens -> Manual Input");
                    return;
                }
                if (lx >= 20 && lx <= 462 && ly >= 104 && ly < 420) {
                    g_sim.list_dragging = 1;
                    g_sim.list_press_y = ly;
                    g_sim.list_start_scroll = g_list_scroll;
                    g_sim.list_moved = 0;
                    return;
                }
            }
            if (g_sim.list_dragging && etype == 6) {
                int dy = ly - g_sim.list_press_y;
                if (dy > 10 || dy < -10) g_sim.list_moved = 1;
                int ns = g_sim.list_start_scroll - dy;
                int max_s = list_max_scroll(&g_sim.st);
                if (ns < 0) ns = 0;
                if (ns > max_s) ns = max_s;
                g_list_scroll = ns;
                return;
            }
            if (g_sim.list_dragging && etype == 5) {
                g_sim.list_dragging = 0;
                if (!g_sim.list_moved && ly >= 108 && ly < 416) {
                    int idx = (ly - 108 + g_list_scroll) / 44;
                    int count = list_item_count(&g_sim.st);
                    if (idx >= 0 && idx < count) {
                        g_lens_active_idx = idx - 1;
                        lens_apply_active();
                        char msg[88];
                        if (g_lens_active_idx < 0) snprintf(msg, sizeof(msg), "Lens -> Uncoded");
                        else snprintf(msg, sizeof(msg), "Lens Preset -> %s %smm f/%s", g_lens_name, g_lens_focal, g_lens_ap);
                        sim_set_event(msg);
                    }
                }
                return;
            }
        } else {
            if (etype == 4 && ly >= 72 && ly < 464) {
                g_sim.list_dragging = 1;
                g_sim.list_press_y = ly;
                g_sim.list_start_scroll = g_list_scroll;
                g_sim.list_moved = 0;
                return;
            }
            if (g_sim.list_dragging && etype == 6) {
                int dy = ly - g_sim.list_press_y;
                if (dy > 10 || dy < -10) g_sim.list_moved = 1;
                int ns = g_sim.list_start_scroll - dy;
                int max_s = list_max_scroll(&g_sim.st);
                if (ns < 0) ns = 0;
                if (ns > max_s) ns = max_s;
                g_list_scroll = ns;
                return;
            }
            if (g_sim.list_dragging && etype == 5) {
                g_sim.list_dragging = 0;
                if (!g_sim.list_moved && ly >= 76 && ly < 460) {
                    int idx = (ly - 76 + g_list_scroll) / 76;
                    int count = list_item_count(&g_sim.st);
                    if (idx >= 0 && idx < count) {
                        if (g_list_kind == LIST_MISO) {
                            set_miso_idx(&g_sim.st, idx);
                            char msg[64];
                            snprintf(msg, sizeof(msg), "M-ISO -> ISO %s", miso_stored_str(&g_sim.st));
                            sim_set_event(msg);
                        } else {
                            set_iso_range_idx(&g_sim.st, idx);
                            char msg[64];
                            snprintf(msg, sizeof(msg), "ISO Range Max -> ISO %s", auto_iso_max_str(&g_sim.st));
                            sim_set_event(msg);
                        }
                    }
                }
                return;
            }
        }
    }

    /* 3b. Inline Quick Picker horizontal slide / scrub-select */
    if (g_sim.view_mode != VIEW_FULL || g_sim.page != PAGE_STATUS || g_quick_mode == QUICK_NONE) g_sim.quick_dragging = 0;
    if (g_sim.view_mode == VIEW_FULL && g_sim.page == PAGE_STATUS && g_quick_mode != QUICK_NONE) {
        if (etype == 4 && ly >= 352 && ly < 462 && lx >= 74 && lx < 726) {
            int max_s = quick_max_scroll();
            if (max_s == 0) {
                int item = (lx - 76) / quick_slot_w();
                if (item < 0) item = 0;
                if (item >= quick_item_count()) item = quick_item_count() - 1;
                int act = quick_apply_item(&g_sim.st, item, 1, NULL, NULL);
                if (act == 5) {
                    sim_set_event("Quick Picker -> Switched (1 tap)");
                } else if (act == 1) {
                    sim_set_event("Quick Picker option toggled");
                } else if (act == 2) sim_set_event("Closed Quick Picker");
                else if (act == 3) { sim_enter_pill("pb"); sim_set_event("Quick Fn -> Playback"); }
                else if (act == 4) { sim_key(6); }
                return;
            }
            g_sim.quick_dragging = 1;
            g_sim.quick_press_x = lx;
            g_sim.quick_start_scroll = g_quick_scroll;
            g_sim.quick_moved = 0;
            return;
        }
        if (g_sim.quick_dragging && etype == 6) {
            int max_s = quick_max_scroll();
            int dx = lx - g_sim.quick_press_x;
            if (dx > 24 || dx < -24) g_sim.quick_moved = 1;
            if (max_s > 0) {
                int ns = g_sim.quick_start_scroll - dx;
                if (ns < 0) ns = 0;
                if (ns > max_s) ns = max_s;
                g_quick_scroll = ns;
            } else if (g_quick_mode == QUICK_METER || g_quick_mode == QUICK_DRIVE) {
                int item = (lx - 76) / quick_slot_w();
                if (item < 0) item = 0;
                if (item >= quick_item_count()) item = quick_item_count() - 1;
                if (quick_apply_item(&g_sim.st, item, 0, NULL, NULL) == 1) {
                    g_sim.quick_moved = 1;
                    sim_set_event("Quick Picker slide selected");
                }
            }
            return;
        }
        if (g_sim.quick_dragging && etype == 5) {
            g_sim.quick_dragging = 0;
            if (!g_sim.quick_moved) {
                int item = (g_sim.quick_press_x - 76 + g_quick_scroll) / quick_slot_w();
                int act = quick_apply_item(&g_sim.st, item, 1, NULL, NULL);
                if (act == 5) sim_set_event("Quick Picker -> Switched (1 tap)");
                else if (act == 1) sim_set_event("Quick Picker option selected");
                else if (act == 2) sim_set_event("Closed Quick Picker");
                else if (act == 3) { sim_enter_pill("pb"); sim_set_event("Quick Fn -> Playback"); }
                else if (act == 4) { sim_key(6); }
            }
            return;
        }
    }

    if (etype != 4) return;

    /* 4. VIEW_PILL [M] floating pill (hidden in clean Playback; shown only in native menu/fn) */
    if (g_sim.view_mode == VIEW_PILL) {
        if (!str_equal(g_sim.native_mode, "pb") && hit_box(lx, ly, 4, 0, 82, 54)) {
            sim_exit_pill();
            sim_set_event("Tapped [M] Pill -> Restored Leica UI");
        }
        return;
    }

    /* 5. VIEW_LIVEVIEW Top + Bottom Bar */
    if (g_sim.view_mode == VIEW_LIVEVIEW) {
        if (ly < LV_TOP_H) {
            if (lx >= 560 && lx < 724) {
                g_lens_list_return = PAGE_STATUS;
                g_list_kind = LIST_LENS;
                list_center_on_current(&g_sim.st);
                g_sim.page = PAGE_LIST;
                sim_set_event("LV Top Bar -> Lens Profiles List");
            } else {
                g_sim.page = PAGE_STATUS;
                sim_set_event("LV Top Bar -> Leica Status Screen");
            }
            g_sim.view_mode = VIEW_FULL;
        } else if (ly >= LH - LV_BOT_H) {
            if (lx < 96) {
                g_sim.page = PAGE_STATUS;
                g_sim.view_mode = VIEW_FULL;
                sim_set_event("LV Mode -> Leica Status Screen");
            } else if (lx < 285) {
                toggle_auto_manual_iso(&g_sim.st);
                sim_set_event(is_auto_iso(&g_sim.st) ? "LV ISO -> AUTO ISO" : "LV ISO -> Manual M-ISO");
            } else if (lx <= 515) {
                int cur_ev = ev_index(g_sim.st.ev_val);
                int nxt = ev_index(cur_ev + (lx < 400 ? -1 : 1));
                if (nxt != cur_ev && g_sim.st.mode_val != 3 && g_sim.st.mode_val != 9) {
                    preview_ev(&g_sim.st, nxt);
                    char msg[64];
                    snprintf(msg, sizeof(msg), "LV EV Inline -> %s", EV_NAMES[g_sim.st.ev_val]);
                    sim_set_event(msg);
                }
            } else if (lx < 700) {
                g_sim.page = PAGE_SHUTTER;
                g_sim.view_mode = VIEW_FULL;
                sim_set_event("LV Shutter -> Shutter Speed");
            } else {
                g_sim.page = PAGE_STATUS;
                g_sim.view_mode = VIEW_FULL;
                sim_set_event("LV Shots -> Leica Status Screen");
            }
        } else {
            char msg[64];
            snprintf(msg, sizeof(msg), "LiveView Touch-AF at (%d, %d)", lx, ly);
            sim_set_event(msg);
        }
        return;
    }

    /* 6. VIEW_FULL Header < BACK */
    if (g_sim.page != PAGE_STATUS && !(g_sim.page == PAGE_DARKROOM && g_dr.status == DR_RUNNING) &&
        hit_box(lx, ly, 0, 0, 148, 64)) {
        if (g_sim.page == PAGE_LENS) {
            lens_apply_active();
            g_list_kind = LIST_LENS;
            list_center_on_current(&g_sim.st);
            g_sim.page = PAGE_LIST;
        } else if (g_sim.page == PAGE_LIST) {
            g_sim.page = (g_list_kind == LIST_LENS) ? g_lens_list_return : PAGE_MENU;
        } else if (g_sim.page == PAGE_ROLL_VIEW) {
            prints_reset_zoom();
            g_sim.page = PAGE_PRINTS;
            sim_set_event("Back -> Film Roll Shelf");
        } else if (g_sim.page == PAGE_PRINTS) {
            g_sim.page = (g_roll_return_page == PAGE_ROLL && g_film_active_idx > 0) ? PAGE_ROLL : PAGE_FILM;
        } else if (g_sim.page == PAGE_DARKROOM) {
            film_sync_browse_to_active();
            g_film_anim_off = 0;
            g_sim.page = PAGE_FILM;
        } else if (g_sim.page == PAGE_FILM_SET) {
            g_sim.page = (g_film_set_return == PAGE_ROLL && g_film_active_idx > 0) ? PAGE_ROLL : PAGE_FILM;
        } else {
            g_sim.page = PAGE_STATUS;
        }
        sim_set_event("< BACK");
        return;
    }

    /* 7. PAGE_STATUS */
    if (g_sim.page == PAGE_STATUS) {
        if (g_quick_mode != QUICK_NONE) {
            if (ly < 350) {
                g_quick_mode = QUICK_NONE;
                if (ly >= 294) {
                    sim_set_event("Closed Quick Picker");
                    return;
                }
            } else {
            int max_s = quick_max_scroll();
            if (hit_box(lx, ly, 31, 356, 44, 100)) {
                if (max_s > 0) {
                    g_quick_scroll -= quick_slot_w() * 2;
                    if (g_quick_scroll < 0) g_quick_scroll = 0;
                } else {
                    int act = quick_active_idx(&g_sim.st);
                    if (act > 0) quick_apply_item(&g_sim.st, act - 1, 0, NULL, NULL);
                }
                return;
            }
            if (hit_box(lx, ly, 725, 356, 44, 100)) {
                if (max_s > 0) {
                    g_quick_scroll += quick_slot_w() * 2;
                    if (g_quick_scroll > max_s) g_quick_scroll = max_s;
                } else {
                    int act = quick_active_idx(&g_sim.st);
                    if (act >= 0 && act + 1 < quick_item_count()) quick_apply_item(&g_sim.st, act + 1, 0, NULL, NULL);
                }
                return;
            }
            return;
            }
        }

        if (hit_box(lx, ly, 440, 0, 52, 58)) {
            g_sim.page = PAGE_WIFI;
            sim_set_event("Top Bar Wi-Fi -> MultiNX Status");
        } else if (hit_box(lx, ly, 492, 0, 56, 58)) {
            g_sim.page = PAGE_GPS;
            sim_set_event("Top Bar GPS -> World Map Location");
        } else if (hit_box(lx, ly, 31, 62, 225, 98)) {
            int cur_ev = ev_index(g_sim.st.ev_val);
            int nxt = ev_index(cur_ev - 1);
            if (nxt != cur_ev && g_sim.st.mode_val != 3 && g_sim.st.mode_val != 9) {
                preview_ev(&g_sim.st, nxt);
                char msg[64];
                snprintf(msg, sizeof(msg), "Home EV -1/3 -> %s", EV_NAMES[g_sim.st.ev_val]);
                sim_set_event(msg);
            }
        } else if (hit_box(lx, ly, 544, 62, 225, 98)) {
            int cur_ev = ev_index(g_sim.st.ev_val);
            int nxt = ev_index(cur_ev + 1);
            if (nxt != cur_ev && g_sim.st.mode_val != 3 && g_sim.st.mode_val != 9) {
                preview_ev(&g_sim.st, nxt);
                char msg[64];
                snprintf(msg, sizeof(msg), "Home EV +1/3 -> %s", EV_NAMES[g_sim.st.ev_val]);
                sim_set_event(msg);
            }
        } else if (hit_box(lx, ly, 31, 162, 177, 126)) {
            if (g_sim.st.mode_val == 3 || g_sim.st.mode_val == 9) g_sim.st.mode_val = 0;
            else if (g_sim.st.mode_val == 0 || g_sim.st.mode_val == 6 || g_sim.st.mode_val == 1 || g_sim.st.mode_val == 7) g_sim.st.mode_val = 2;
            else g_sim.st.mode_val = 3;
            char msg[48];
            snprintf(msg, sizeof(msg), "MODE -> %s", mode_letter(&g_sim.st));
            sim_set_event(msg);
        } else if (hit_box(lx, ly, 208, 162, 170, 126)) {
            g_sim.page = PAGE_SHUTTER;
            sim_set_event("Status S -> Shutter Speed");
        } else if (hit_box(lx, ly, 378, 162, 188, 126)) {
            toggle_auto_manual_iso(&g_sim.st);
            sim_set_event(is_auto_iso(&g_sim.st) ? "Status ISO -> AUTO ISO" : "Status ISO -> Manual M-ISO");
        } else if (hit_box(lx, ly, 566, 162, 203, 126)) {
            if (g_sim.st.ev_val != 9 && g_sim.st.mode_val != 3 && g_sim.st.mode_val != 9) {
                preview_ev(&g_sim.st, 9);
                sim_set_event("Home EV -> Reset 0.0");
            }
        } else {
            for (int i = 0; i < 12; i++) {
                int col = i % 6, row = i / 6;
                int tx = 31 + col * 124, ty = 298 + row * 84;
                if (!hit_box(lx, ly, tx, ty, 118, 76)) continue;
                if (i == 0) { g_sim.view_mode = VIEW_LIVEVIEW; sim_set_event("Tile [LV] -> LiveView"); }
                else if (i == 1) { g_quick_mode = QUICK_DRIVE; quick_center_active(&g_sim.st); sim_set_event("Quick Picker: Drive Mode (Slide or Tap)"); }
                else if (i == 2) { g_quick_mode = QUICK_METER; quick_center_active(&g_sim.st); sim_set_event("Quick Picker: Metering (Slide or Tap)"); }
                else if (i == 3) { g_quick_mode = QUICK_WB; quick_center_active(&g_sim.st); sim_set_event("Quick Picker: White Balance (Slide left/right)"); }
                else if (i == 4) { g_quick_mode = QUICK_FN; quick_center_active(&g_sim.st); sim_set_event("Quick Picker: Quick Functions"); }
                else if (i == 5) {
                    g_lens_list_return = PAGE_STATUS;
                    g_list_kind = LIST_LENS;
                    list_center_on_current(&g_sim.st);
                    g_sim.page = PAGE_LIST;
                    sim_set_event("Tile [Lens] -> Saved Lens Profiles List");
                }
                else if (i == 6 || i == 7 || i == 8) { g_quick_mode = QUICK_QUALITY; quick_center_active(&g_sim.st); sim_set_event("Quick Picker: File Quality (Slide left/right)"); }
                else if (i == 9) {
                    film_sync_browse_to_active();
                    g_sim.page = (g_film_active_idx > 0) ? PAGE_ROLL : PAGE_FILM;
                    sim_set_event(g_film_active_idx > 0 ? "Tile [Film] -> Film Roll Counter" : "Tile [Film] -> Film Simulation Shelf");
                }
                else if (i == 10) { g_sim.page = PAGE_WIFI; sim_set_event("Tile -> Leica FOTOS / MultiNX"); }
                else if (i == 11) { g_sim.page = PAGE_MENU; sim_set_event("Tile -> Main Menu"); }
                break;
            }
        }
    } else if (g_sim.page == PAGE_SHUTTER) {
        if (hit_box(lx, ly, 250, 58, 112, 40)) {
            g_sim.st.mode_val = 0;
            g_sim.dial_pos = 0;
            g_sim.page = PAGE_STATUS;
            sim_set_event("Shutter -> AUTO (P Mode)");
            return;
        }
        const int step_cnts[4] = {-3, -1, 1, 3};
        for (int i = 0; i < 4; i++) {
            if (hit_box(lx, ly, 376 + i * 100, 58, 90, 40)) {
                int idx = lookup_shutter_idx(effective_ss(&g_sim.st)) + step_cnts[i];
                if (idx < 1) idx = 1;
                if (idx > 54) idx = 54;
                g_sim.st.ss_val = SHUTTER_VALS[idx];
                g_sim.st.mode_val = 2; /* Always keep S mode for normal shutter speeds */
                char msg[64];
                snprintf(msg, sizeof(msg), "Shutter step -> %s (S Mode)", SHUTTER_NAMES[idx]);
                sim_set_event(msg);
                return;
            }
        }
        for (int i = 0; i < 16; i++) {
            int col = i & 3, row = i >> 2;
            if (hit_box(lx, ly, 36 + col * 184, 114 + row * 86, 172, 74)) {
                int target = SS_PRESET_IDX[i];
                g_sim.st.ss_val = SHUTTER_VALS[target];
                g_sim.st.mode_val = (SHUTTER_VALS[target] == -96) ? 3 : 2;
                g_sim.page = PAGE_STATUS;
                char msg[64];
                snprintf(msg, sizeof(msg), "Shutter selected -> %s (%s Mode)", SHUTTER_NAMES[target],
                         g_sim.st.mode_val == 3 ? "M" : "S");
                sim_set_event(msg);
                break;
            }
        }
    } else if (g_sim.page == PAGE_LENS) {
        int done = 0, nolens_ch = 0;
        if (handle_lens_touch(&g_sim.st, lx, ly, &done, &nolens_ch)) {
            if (done == 1) {
                lens_commit_editor();
                g_list_kind = LIST_LENS;
                list_center_on_current(&g_sim.st);
                g_sim.page = PAGE_LIST;
                char msg[88];
                snprintf(msg, sizeof(msg), "Saved Preset #%d: %s %smm f/%s",
                         g_lens_active_idx + 1, g_lens_name, g_lens_focal, g_lens_ap);
                sim_set_event(msg);
            } else if (done == 2) {
                g_list_kind = LIST_LENS;
                list_center_on_current(&g_sim.st);
                g_sim.page = PAGE_LIST;
                sim_set_event("Deleted Lens Preset");
            } else if (nolens_ch) {
                sim_set_event(g_sim.st.nolens_val ? "No-Lens Release: ON" : "No-Lens Release: OFF");
            } else {
                char msg[88];
                snprintf(msg, sizeof(msg), "Editing Lens: %s | %smm | f/%s",
                         g_lens_name[0] ? g_lens_name : "--",
                         g_lens_focal[0] ? g_lens_focal : "--",
                         g_lens_ap[0] ? g_lens_ap : "--");
                sim_set_event(msg);
            }
        }
    } else if (g_sim.page == PAGE_EV) {
        int cur = ev_index(g_sim.st.ev_val);
        int next = cur;
        if (ly >= 190 && ly <= 410 && lx < 68) next = ev_index(cur - 1);
        else if (ly >= 190 && ly <= 410 && lx > 732) next = ev_index(cur + 1);
        if (next != cur && g_sim.st.mode_val != 3 && g_sim.st.mode_val != 9) {
            preview_ev(&g_sim.st, next);
            char msg[64];
            snprintf(msg, sizeof(msg), "EV Side Tap -> %s", EV_NAMES[g_sim.st.ev_val]);
            sim_set_event(msg);
        }
    } else if (g_sim.page == PAGE_WIFI) {
        if (hit_box(lx, ly, 36, 280, 234, 92)) {
            g_sim.page = PAGE_FOTOS;
            sim_set_event("Wi-Fi -> Leica FOTOS Photo Transfer QR");
        } else if (hit_box(lx, ly, 283, 280, 234, 92)) {
            g_sim.page = PAGE_GPS;
            sim_set_event("Wi-Fi -> GPS Location World Map");
        } else if (hit_box(lx, ly, 530, 280, 234, 92)) {
            gps_request_esp_sleep();
            sim_set_event("ESP32 SLEEPING -> Turn 8421 dial to wake");
        }
    } else if (g_sim.page == PAGE_FOTOS) {
        if (hit_box(lx, ly, 548, 398, 214, 48)) {
            g_sim.page = PAGE_WIFI;
            sim_set_event("Leica FOTOS -> Wi-Fi & GPS Hub");
        }
    } else if (g_sim.page == PAGE_GPS) {
        if (hit_box(lx, ly, 402, 0, 128, 52) && !g_gps.sleeping) {
            g_gps.search_pulse = !g_gps.search_pulse;
            g_gps.link = 1;
            if (g_gps.search_pulse) {
                g_gps.fix = 0;
                g_gps.gps_vis = 9; g_gps.bd_vis = 7; g_gps.vis_sats = 16;
                sim_set_event("GPS [SEARCH] -> Hot-Start GPS + BeiDou Search");
            } else {
                g_gps.fix = 1;
                g_gps.gps_used = 5; g_gps.bd_used = 3; g_gps.sats = 8;
                g_gps.gps_vis = 9; g_gps.bd_vis = 7; g_gps.vis_sats = 16;
                sim_set_event("GPS Locked -> GPS 5/9, BDS 3/7");
            }
        } else if (hit_box(lx, ly, 536, 0, 114, 52)) {
            /* Cycle Fix -> Searching -> Sleeping -> Offline in simulator */
            g_gps.search_pulse = 0;
            if (g_gps.fix && !g_gps.sleeping) { g_gps.fix = 0; g_gps.link = 1; g_gps.gps_vis = 9; g_gps.bd_vis = 7; g_gps.vis_sats = 16; g_gps.sats = 0; g_gps.rx_cnt = 128; sim_set_event("GPS Demo -> Searching Satellites"); }
            else if (g_gps.link && !g_gps.sleeping) { gps_request_esp_sleep(); sim_set_event("GPS Demo -> ESP32 Sleeping"); }
            else if (g_gps.sleeping) { g_gps.sleeping = 0; g_gps.link = 0; g_gps.rx_cnt = 0; g_gps.vis_sats = 0; g_gps.gps_vis = 0; g_gps.bd_vis = 0; g_esp_sleep_toast = 0; sim_set_event("GPS Demo -> ESP32 Offline"); }
            else { g_gps.link = 1; g_gps.fix = 1; g_gps.sats = 8; g_gps.gps_used = 5; g_gps.bd_used = 3; g_gps.gps_vis = 9; g_gps.bd_vis = 7; g_gps.vis_sats = 16; g_gps.rx_cnt = 420; sim_set_event("GPS Demo -> Satellite Fix"); }
        } else if (hit_box(lx, ly, 546, 296, 224, 50) && g_gps.fix) {
            if (lx < 590 && g_gps_zoom_mode == 2) {
                g_gps_pan_lon_e5 = 0; g_gps_pan_lat_e5 = 0;
                sim_set_event("GPS Map -> Re-centered on Fix");
            } else if (lx >= 590 && lx < 630) {
                gps_map_zoom_step(0);
                sim_set_event("GPS Map -> Zoom Out");
            } else if (lx >= 630 && lx < 670) {
                gps_map_zoom_step(1);
                sim_set_event("GPS Map -> Zoom In");
            } else {
                if (g_gps_zoom_mode == 0) { g_gps_zoom_mode = 1; g_gps_pan_lon_e5 = 0; g_gps_pan_lat_e5 = 0; }
                else if (g_gps_zoom_mode == 1) { g_gps_span_e5 = 2400; g_gps_pan_lon_e5 = 0; g_gps_pan_lat_e5 = 0; g_gps_zoom_mode = 2; }
                else { g_gps_zoom_mode = 0; g_gps_pan_lon_e5 = 0; g_gps_pan_lat_e5 = 0; }
                sim_set_event(g_gps_zoom_mode == 2 ? "GPS Map -> Street Detail" :
                              (g_gps_zoom_mode == 1 ? "GPS Map -> Country Zoom" : "GPS Map -> World Overview"));
            }
        } else if (hit_box(lx, ly, 40, 68, WMAP_W, WMAP_H) && !g_gps.sleeping) {
            g_gps.fix = 1;
            if (g_gps.sats < 4) g_gps.sats = 12;
            if (g_gps.rx_cnt == 0) g_gps.rx_cnt = 420;
            g_gps.lon_e5 = -18000000 + (int32_t)(((int64_t)(lx - 40) * 36000000LL) / (WMAP_W - 1));
            g_gps.lat_e5 = WMAP_LAT_MAX * 100000 - (int32_t)(((int64_t)(ly - 68) * (int64_t)(WMAP_LAT_MAX - WMAP_LAT_MIN) * 100000LL) / (WMAP_H - 1));
            sim_set_event("GPS Map -> Demo Pin Moved");
        }
    } else if (g_sim.page == PAGE_FILM) {
        int items[16];
        int n = film_list_group(g_film_browse_grp, items);
        if (hit_box(lx, ly, 524, 0, 120, 52)) {
            g_roll_return_page = PAGE_FILM;
            g_roll_arch_page = 0;
            g_sim.page = PAGE_PRINTS;
            sim_set_event("Film [ROLLS] -> Film Roll Archive");
        } else if (ly >= 48 && ly < 94) {
            int ng = -1;
            if (lx >= 50 && lx < 190) ng = FILM_GRP_COLOUR;
            else if (lx >= 190 && lx < 330) ng = FILM_GRP_SLIDE;
            else if (lx >= 330 && lx < 470) ng = FILM_GRP_BW;
            else if (lx >= 470 && lx < 610) ng = FILM_GRP_CINE;
            else if (lx >= 610 && lx < 750) ng = FILM_GRP_LOOKS;
            if (ng >= 0) {
                g_film_browse_grp = ng;
                g_film_browse_pos = 0;
                sim_set_event("Film Category Changed");
            }
        } else if (ly >= 96 && ly < 378 && lx < 254 && g_film_browse_pos > 0) {
            g_film_browse_pos--;
            sim_set_event("Previous Film Card");
        } else if (ly >= 96 && ly < 378 && lx > 546 && g_film_browse_pos + 1 < n) {
            g_film_browse_pos++;
            sim_set_event("Next Film Card");
        } else if (hit_box(lx, ly, 24, 384, 202, 74)) {
            roll_cycle_exp();
            sim_set_event("Roll Exposure Length Cycled");
        } else if (hit_box(lx, ly, 232, 384, 214, 74)) {
            g_film_set_return = PAGE_FILM;
            g_sim.page = PAGE_FILM_SET;
            sim_set_event("Opened Film Settings");
        } else if (hit_box(lx, ly, 450, 384, 326, 74) || (ly >= 96 && ly < 378 && lx >= 260 && lx <= 540)) {
            int cur = film_current_browse_idx();
            if (cur > 0 && cur == g_film_active_idx) {
                g_sim.page = PAGE_ROLL;
                sim_set_event("Opened Film Roll Counter");
            } else {
                film_apply_recipe(&g_sim.st, cur, NULL, 0, NULL);
                roll_start_new();
                g_sim.page = PAGE_ROLL;
                char msg[64];
                snprintf(msg, sizeof(msg), "Loaded Film -> %s", FILM_STOCKS[g_film_active_idx].name);
                sim_set_event(msg);
            }
        }
    } else if (g_sim.page == PAGE_ROLL) {
        if (hit_box(lx, ly, 390, 0, 118, 52)) {
            g_roll_return_page = PAGE_ROLL;
            g_roll_arch_page = 0;
            g_sim.page = PAGE_PRINTS;
            sim_set_event("Roll [ROLLS] -> Film Roll Archive");
        } else if (hit_box(lx, ly, 508, 0, 136, 52)) {
            g_film_set_return = PAGE_ROLL;
            g_sim.page = PAGE_FILM_SET;
            sim_set_event("Opened Film Settings");
        } else if (hit_box(lx, ly, 628, 144, 134, 54)) {
            roll_cycle_exp();
            sim_set_event("Roll Length Cycled");
        } else if (hit_box(lx, ly, 280, 382, 228, 76)) {
            g_sim.page = PAGE_DARKROOM;
            memset(&g_dr, 0, sizeof(g_dr));
            g_dr.total = g_roll_count > 0 ? g_roll_count : 12;
            g_dr.frame_idx = (g_dr.total >= 4) ? 4 : 1;
            g_dr.stage = DR_STAGE_STOP; /* Developer */
            g_dr.pct = 28;
            g_dr.status = DR_RUNNING;
            g_dr.ok_count = g_dr.frame_idx - 1;
            g_dr.print_w = 1368;
            g_dr.print_h = 912;
            g_dr_rem_sec = 42;
            g_dr_dimmed = 0;
            g_dr_ask_stop = 0;
            snprintf(g_dr.out_name, sizeof(g_dr.out_name), "R%03d_%03d.JPG", g_roll_num, g_dr.frame_idx);
            sim_set_event("Darkroom Developing Started (M-Film Safelight)");
        } else if (hit_box(lx, ly, 512, 382, 128, 76)) {
            film_sync_browse_to_active();
            g_sim.page = PAGE_FILM;
            sim_set_event("Roll -> Film Cards");
        } else if (hit_box(lx, ly, 644, 382, 130, 76)) {
            if (g_roll_count > 0) {
                roll_start_new();
                sim_set_event("Roll Rewound -> New Roll");
            } else {
                film_apply_recipe(&g_sim.st, 0, NULL, 0, NULL);
                film_sync_browse_to_active();
                g_sim.page = PAGE_FILM;
                sim_set_event("Unloaded Film");
            }
        }
    } else if (g_sim.page == PAGE_FILM_SET) {
        int act_row = -1;
        if (hit_box(lx, ly, 476, 108, 293, 308)) {
            if (g_film_set_row == 0) {
                sim_enter_pill("menu");
                sim_set_event("Blind Mode -> Samsung Native Menu (Quick View)");
                return;
            }
            act_row = g_film_set_row;
        } else {
            for (int r = 0; r < 7; r++) {
                if (!hit_box(lx, ly, 24, 108 + r * 44, 434, 44)) continue;
                if (r != g_film_set_row && lx < 316) {
                    g_film_set_row = r;
                    sim_set_event("Film Settings: Preview Selected");
                } else {
                    g_film_set_row = r;
                    act_row = r;
                }
                break;
            }
        }
        if (act_row == 0) { g_film_blind_mode = !g_film_blind_mode; sim_set_event("Film Settings: Blind Mode"); }
        else if (act_row == 1) { g_film_jpg_q = (g_film_jpg_q + 1) % 3; sim_set_event("Film Settings: Print Size"); }
        else if (act_row == 2) { g_film_date_stamp = !g_film_date_stamp; sim_set_event("Film Settings: Date Stamp"); }
        else if (act_row == 3) { g_film_grain_lvl = (g_film_grain_lvl + 1) % 4; sim_set_event("Film Settings: Film Grain"); }
        else if (act_row == 4) { g_film_hal_lvl = (g_film_hal_lvl + 1) % 3; sim_set_event("Film Settings: Halation"); }
        else if (act_row == 5) { g_prints_idx = 0; g_prints_loaded_idx = -1; g_sim.page = PAGE_PRINTS; sim_set_event("Opened Developed Prints"); }
        else if (act_row == 6) { g_lens_list_return = PAGE_FILM_SET; g_list_kind = LIST_LENS; list_center_on_current(&g_sim.st); g_sim.page = PAGE_LIST; sim_set_event("Opened Manual Lens Profiles"); }
    } else if (g_sim.page == PAGE_DARKROOM) {
        if (g_dr.status == DR_RUNNING) {
            if (g_dr_dimmed) {
                g_dr_dimmed = 0;
                sim_set_event("Screen Woke Up");
            } else if (g_dr_ask_stop) {
                if (hit_box(lx, ly, 152, 376, 234, 56)) {
                    g_dr_ask_stop = 0;
                    g_dr.status = DR_STOPPED;
                    g_dr_rem_sec = 0;
                    sim_set_event("Darkroom Stopped");
                } else {
                    g_dr_ask_stop = 0;
                    sim_set_event("Keep Developing");
                }
            } else if (hit_box(lx, ly, 24, 404, 214, 64)) {
                g_dr_ask_stop = 1;
                sim_set_event("Confirm Stop Developing?");
            } else if (hit_box(lx, ly, 246, 404, 264, 64)) {
                g_dr_dimmed = 1;
                sim_set_event("Dimmed Darkroom Screen");
            }
        } else {
            if (hit_box(lx, ly, 24, 404, 368, 64)) {
                g_sim.page = PAGE_PRINTS;
                sim_set_event("Darkroom -> Developed Prints Viewer");
            } else if (hit_box(lx, ly, 408, 404, 368, 64)) {
                film_sync_browse_to_active();
                g_film_anim_off = 0;
                g_sim.page = PAGE_FILM;
                sim_set_event("Darkroom -> Film Card Selection");
            }
        }
    } else if (g_sim.page == PAGE_PRINTS) {
        int total_pages = (g_roll_arch_cnt > 0) ? ((g_roll_arch_cnt + 2) / 3) : 1;
        if (ly >= 418 && lx < 180 && g_roll_arch_page > 0) {
            g_roll_arch_page--;
            sim_set_event("Roll Shelf -> Previous Page");
        } else if (ly >= 418 && lx > 620 && g_roll_arch_page + 1 < total_pages) {
            g_roll_arch_page++;
            sim_set_event("Roll Shelf -> Next Page");
        } else if (ly >= 60 && ly <= 412) {
            for (int slot = 0; slot < 3; slot++) {
                int cx = 24 + slot * 258;
                int idx = g_roll_arch_page * 3 + slot;
                if (idx < g_roll_arch_cnt && hit_box(lx, ly, cx, 60, 236, 352)) {
                    g_view_roll_idx = idx;
                    g_view_roll_num = g_roll_arch[idx].roll_num;
                    g_prints_count = (g_roll_arch[idx].frame_count <= 3) ? g_roll_arch[idx].frame_count : 3;
                    for (int fi = 0; fi < g_prints_count; fi++) {
                        snprintf(g_prints_files[fi], 80, "/mnt/mmc/DCIM/100MFILM/R%03d_%03d.JPG", g_view_roll_num, fi + 1);
                    }
                    g_prints_idx = 0;
                    g_prints_loaded_idx = -1;
                    prints_reset_zoom();
                    g_sim.page = PAGE_ROLL_VIEW;
                    sim_set_event("Opened Standalone Roll Viewer");
                    break;
                }
            }
        }
    } else if (g_sim.page == PAGE_ROLL_VIEW) {
        if (ly >= 426) {
            if (lx < 110 && g_prints_idx > 0) {
                g_prints_idx--; prints_reset_zoom();
                sim_set_event("Roll Viewer -> Previous Frame");
            } else if (lx >= 160 && lx <= 640 && g_prints_count > 0) {
                g_view_show_info = !g_view_show_info;
                sim_set_event(g_view_show_info ? "Roll Viewer -> Show Print INFO" : "Roll Viewer -> Hide Print INFO");
            } else if (lx > 690 && g_prints_idx + 1 < g_prints_count) {
                g_prints_idx++; prints_reset_zoom();
                sim_set_event("Roll Viewer -> Next Frame");
            }
        } else if (ly >= 50 && ly < 426 && g_view_show_info) {
            g_view_show_info = 0;
            sim_set_event("Roll Viewer -> Hide Print INFO");
        }
    } else if (g_sim.page == PAGE_MENU) {
        if (hit_box(lx, ly, 480, 0, 44, 48)) g_sim.menu_page = 0;
        else if (hit_box(lx, ly, 524, 0, 44, 48)) g_sim.menu_page = 1;
        else if (hit_box(lx, ly, 568, 0, 44, 48)) g_sim.menu_page = 2;
        else {
            for (int r = 0; r < 6; r++) {
                if (!hit_box(lx, ly, 32, 58 + r * 68, 736, 64)) continue;
                g_sim.menu_row = r;
                if (g_sim.menu_page == 0 && r == 2) {
                    g_list_kind = LIST_MISO;
                    list_center_on_current(&g_sim.st);
                    g_sim.page = PAGE_LIST;
                    sim_set_event("Main Menu -> M-ISO Scrollable List");
                } else if (g_sim.menu_page == 0 && r == 3) {
                    g_list_kind = LIST_ISORANGE;
                    list_center_on_current(&g_sim.st);
                    g_sim.page = PAGE_LIST;
                    sim_set_event("Main Menu -> ISO Range Scrollable List");
                } else if (g_sim.menu_page == 0 && r == 4) {
                    g_sim.page = PAGE_STATUS;
                    sim_set_event("Exposure Compensation -> Adjust Inline on Home");
                } else if (g_sim.menu_page == 2 && r == 4) {
                    sim_enter_pill("menu");
                    sim_set_event("Opened Samsung Native Menu ([M] Pill active)");
                } else if (g_sim.menu_page == 2 && r == 5) {
                    g_sim.power_on = 0;
                    sim_set_event("Power Off Camera");
                } else {
                    if (g_sim.menu_page == 0) {
                        if (r == 0) g_sim.st.drive_val = (g_sim.st.drive_val + 1) % 5;
                        else if (r == 1) g_sim.st.meter_val = (g_sim.st.meter_val + 1) % 3;
                        else if (r == 5) g_sim.st.wb_val = (g_sim.st.wb_val + 1) % 8;
                    } else if (g_sim.menu_page == 1) {
                        if (r == 0) g_sim.st.quality_val = (g_sim.st.quality_val + 1) % 7;
                        else if (r == 1) g_sim.st.effect_val = (g_sim.st.effect_val + 1) % 9;
                        else if (r == 2) g_sim.st.cspace_val = !g_sim.st.cspace_val;
                        else if (r == 3) g_sim.st.peaking_val = (g_sim.st.peaking_val + 1) % 4;
                        else if (r == 4) g_sim.st.grid_val = (g_sim.st.grid_val + 1) % 4;
                        else if (r == 5) g_sim.st.nolens_val = !g_sim.st.nolens_val;
                    } else {
                        if (r == 0) g_sim.st.aflamp_val = !g_sim.st.aflamp_val;
                        else if (r == 1) g_sim.st.qview_val = (g_sim.st.qview_val + 1) % 4;
                        else if (r == 2) {
                            int cur_ps = (g_sim.st.dis_pwrsave || g_sim.st.powersave_val <= 0) ? 0 :
                                         ((g_sim.st.powersave_val < 6) ? g_sim.st.powersave_val : 5);
                            int nv = (cur_ps + 1) % 6;
                            g_sim.st.powersave_val = nv;
                            g_sim.st.dis_pwrsave = (nv == 0) ? 1 : 0;
                        }
                        else if (r == 3) g_sim.st.sound_val = (g_sim.st.sound_val + 1) % 4;
                    }
                    sim_set_event("Menu setting injected to Samsung prefman");
                }
                break;
            }
        }
    }
}

/* Render current Leica UI canvas into straight-alpha RGBA (800*480*4 bytes) */
void sim_render_rgba(uint8_t *out) {
    m11_memset(canvas, 0, sizeof(canvas));
    if (!g_sim.power_on) {
        for (int i = 0; i < LW * LH; i++) {
            out[i * 4 + 0] = 6;
            out[i * 4 + 1] = 7;
            out[i * 4 + 2] = 9;
            out[i * 4 + 3] = 255;
        }
        return;
    }

    if (g_sim.view_mode == VIEW_LIVEVIEW) {
        render_liveview_bars(&g_sim.st);
    } else if (g_sim.view_mode == VIEW_PILL) {
        if (!str_equal(g_sim.native_mode, "pb")) {
            /* Draw exact Leica [M] red-dot pill at logical (10, 6), 64x36 (Native Menu/Fn only) */
            int ox = 10, oy = 6;
            fill_rect(ox, oy, 64, 36, C_BAR_BG);
            fill_rect(ox, oy, 64, 1, C_RED);
            fill_rect(ox, oy + 35, 64, 1, C_RED);
            fill_rect(ox, oy, 1, 36, C_RED);
            fill_rect(ox + 63, oy, 1, 36, C_RED);
            fill_circle(ox + 18, oy + 18, 7, C_RED);
            draw_text(ox + 34, oy + 11, "M", 2, C_WHITE);
        }
    } else {
        render_page(g_sim.page, g_sim.menu_page, &g_sim.st, g_sim.menu_row);
    }

    for (int y = 0; y < LH; y++) {
        for (int x = 0; x < LW; x++) {
            uint32_t px = canvas[y][x];
            uint32_t a = (px >> 24) & 0xFFu;
            uint32_t r = (px >> 16) & 0xFFu;
            uint32_t g = (px >> 8) & 0xFFu;
            uint32_t b = px & 0xFFu;
            if (a > 0u && a < 255u) {
                /* Un-premultiply for HTML5 Canvas ImageData */
                r = (r * 255u) / a; if (r > 255u) r = 255u;
                g = (g * 255u) / a; if (g > 255u) g = 255u;
                b = (b * 255u) / a; if (b > 255u) b = 255u;
            }
            int idx = (y * LW + x) * 4;
            out[idx + 0] = (uint8_t)r;
            out[idx + 1] = (uint8_t)g;
            out[idx + 2] = (uint8_t)b;
            out[idx + 3] = (uint8_t)a;
        }
    }
}

int sim_get_state_json(char *buf, int maxlen) {
    const char *vname = g_sim.view_mode == VIEW_LIVEVIEW ? "LIVEVIEW" :
                        (g_sim.view_mode == VIEW_PILL ? "PILL" : "FULL");
    const char *pname = "STATUS";
    if (g_sim.page == PAGE_SHUTTER) pname = "SHUTTER";
    else if (g_sim.page == PAGE_LENS) pname = "LENS_PROFILE";
    else if (g_sim.page == PAGE_EV) pname = "EV";
    else if (g_sim.page == PAGE_MENU) pname = "MENU";
    else if (g_sim.page == PAGE_WIFI) pname = "WIFI";
    else if (g_sim.page == PAGE_LIST) pname = g_list_kind == LIST_LENS ? "LIST_LENS" : (g_list_kind == LIST_MISO ? "LIST_MISO" : "LIST_ISORANGE");
    else if (g_sim.page == PAGE_FILM) pname = "FILM";
    else if (g_sim.page == PAGE_ROLL) pname = "ROLL";
    else if (g_sim.page == PAGE_DARKROOM) pname = "DARKROOM";
    else if (g_sim.page == PAGE_PRINTS) pname = "PRINTS";
    else if (g_sim.page == PAGE_ROLL_VIEW) pname = "ROLL_VIEW";
    else if (g_sim.page == PAGE_FILM_SET) pname = "FILM_SET";
    else if (g_sim.page == PAGE_GPS) pname = "GPS";
    else if (g_sim.page == PAGE_FOTOS) pname = "FOTOS";

    return snprintf(buf, (size_t)maxlen,
        "{\"power\":%d,\"view\":\"%s\",\"page\":\"%s\",\"native_mode\":\"%s\","
        "\"dial_pos\":%d,\"dial_label\":\"%s\",\"mode\":\"%s\",\"shutter\":\"%s\","
        "\"iso\":\"%s\",\"auto_iso\":%d,\"miso\":\"%s\",\"iso_max\":\"%s\","
        "\"ev\":\"%s\",\"lens_name\":\"%s\",\"lens_focal\":\"%s\",\"lens_ap\":\"%s\","
        "\"lens_cnt\":%d,\"exif_last\":\"%s\","
        "\"nolens\":%d,\"peaking\":%d,\"grid\":%d,"
        "\"rec\":%d,\"s1\":%d,\"shots\":%u,\"quick\":%d,"
        "\"pref_ss\":%d,\"pref_ev\":%d,\"pref_iso\":%d,\"pref_max\":%d,\"pref_mode\":%d,"
        "\"event\":\"%s\"}",
        g_sim.power_on, vname, pname, g_sim.native_mode,
        g_sim.dial_pos, KNOB_LABELS[g_sim.dial_pos], mode_letter(&g_sim.st),
        SHUTTER_NAMES[lookup_shutter_idx(effective_ss(&g_sim.st))],
        status_iso_value(&g_sim.st), is_auto_iso(&g_sim.st),
        miso_stored_str(&g_sim.st), auto_iso_max_str(&g_sim.st),
        EV_NAMES[ev_index(g_sim.st.ev_val)],
        g_lens_name, g_lens_focal, g_lens_ap,
        g_lens_preset_cnt, g_sim.last_exif_summary,
        g_sim.st.nolens_val, g_sim.st.peaking_val, g_sim.st.grid_val,
        g_sim.rec_active, g_sim.s1_held, g_sim.st.remain_shots, g_quick_mode,
        g_sim.st.ss_val, g_sim.st.ev_val, g_sim.st.iso_val, g_sim.st.iso_auto_max, g_sim.st.mode_val,
        g_sim.last_event);
}

static DarkroomPreviewBuf g_sim_dr_shm;

void sim_set_darkroom_demo(int frame, int total, int stage, int pct, int status, int rem_sec) {
    g_dr_shm = &g_sim_dr_shm;
    g_dr.frame_idx = frame;
    g_dr.total = total;
    g_dr.stage = stage;
    g_dr.pct = pct;
    g_dr.status = status;
    g_dr.ok_count = (status == DR_DONE) ? total : (frame > 0 ? frame - 1 : 0);
    g_dr.print_w = 1368;
    g_dr.print_h = 912;
    g_dr_rem_sec = rem_sec;
    g_dr_dimmed = 0;
    g_dr_ask_stop = 0;
    snprintf(g_dr.out_name, sizeof(g_dr.out_name), "R%03d_%03d.JPG", g_roll_num, frame > 0 ? frame : 1);
}

void sim_set_darkroom_tray(const uint8_t *tray172x108, int is_final) {
    g_dr_shm = &g_sim_dr_shm;
    memcpy(g_sim_dr_shm.tray_lum, tray172x108, DR_GHOST_W * DR_GHOST_H);
    g_sim_dr_shm.tray_is_final = (uint8_t)is_final;
    g_sim_dr_shm.tray_has_img = 1;
}

void sim_set_darkroom_dry(int idx, const uint8_t *thumb66x42, int count) {
    g_dr_shm = &g_sim_dr_shm;
    if (idx >= 0 && idx < DR_DRY_N) {
        memcpy(g_sim_dr_shm.dry_lum[idx], thumb66x42, DR_DRY_W * DR_DRY_H);
    }
    g_sim_dr_shm.dry_count = (uint8_t)count;
}

void sim_set_prints_demo(const uint8_t *rgb, int w, int h, int count, int idx, const char *name) {
    if (w > 0 && h > 0 && w * h * 3 <= (int)sizeof(g_prints_rgb)) {
        memcpy(g_prints_rgb, rgb, (size_t)(w * h * 3));
        g_prints_w = w;
        g_prints_h = h;
    }
    g_prints_count = count;
    g_prints_idx = idx;
    g_prints_loaded_idx = idx;
    if (name && idx >= 0 && idx < PRINTS_MAX) {
        snprintf(g_prints_files[idx], 80, "/mnt/mmc/DCIM/100MFILM/%s", name);
    }
}

void sim_set_film_anim(int off) {
    g_film_anim_off = off;
}

void sim_set_gps(int fix, int32_t lat_e5, int32_t lon_e5, int32_t alt_m, int sats, uint32_t rx_cnt, const char *utc_time) {
    g_gps.fix = fix ? 1 : 0;
    g_gps.lat_e5 = lat_e5;
    g_gps.lon_e5 = lon_e5;
    g_gps.alt_m = alt_m;
    g_gps.sats = sats;
    g_gps.rx_cnt = rx_cnt;
    if (utc_time) str_copy(g_gps.utc_time, utc_time, sizeof(g_gps.utc_time));
}

int sim_get_roll_count(void) {
    return g_roll_count;
}

void sim_pinch(int zoom_q8) {
    prints_set_zoom(zoom_q8);
}

void sim_set_gps_zoom(int mode) {
    g_gps_zoom_mode = mode;
}

void sim_set_gps_span(int32_t span_e5) {
    gps_map_set_span(span_e5);
}
