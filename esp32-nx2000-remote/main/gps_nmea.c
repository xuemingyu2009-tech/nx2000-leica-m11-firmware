#include "gps_nmea.h"
#include "nx_telnet.h"
#include "power_idle.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "gps_nmea";

static SemaphoreHandle_t s_gps_mtx = NULL;
static gps_state_t s_gps = {0};
static gps_state_t s_cached_gps = {0};
static bool s_cached_valid = false;
static volatile bool s_duty_sleeping = false;
static int64_t s_fix_since_ms = 0;
static int64_t s_duty_wake_at_ms = 0;
static int64_t s_reacq_grace_until_ms = 0;

/* Duty-cycle GPS: hold 15s after 3D fix to settle & save ephemeris, then standby 4 min ($PCAS12,240) */
#define GPS_DUTY_HOLD_FIX_MS      15000
#define GPS_DUTY_SLEEP_SEC        240
#define GPS_DUTY_SLEEP_MS         ((int64_t)GPS_DUTY_SLEEP_SEC * 1000)
#define GPS_DUTY_REACQ_GRACE_MS   25000

static int s_vis_gp = 0;
static int s_vis_bd = 0;
static int s_used_gp = 0;
static int s_used_bd = 0;
static int s_sig_gp = 0;
static int s_sig_bd = 0;
static int s_sig_gp_acc = 0;
static int s_sig_bd_acc = 0;

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static bool nmea_checksum_ok(const char *line) {
    if (!line || line[0] != '$') return false;
    uint8_t cs = 0;
    const char *p = line + 1;
    while (*p && *p != '*') {
        cs ^= (uint8_t)(*p);
        p++;
    }
    if (*p != '*') return true; // tolerate sentences without checksum
    int hi = hex_val(p[1]);
    int lo = hex_val(p[2]);
    if (hi < 0 || lo < 0) return false;
    return cs == (uint8_t)((hi << 4) | lo);
}

static int nmea_split(char *s, char *fields[], int max_fields) {
    int n = 0;
    char *star = strchr(s, '*');
    if (star) *star = '\0';
    fields[n++] = s;
    for (char *p = s; *p && n < max_fields; p++) {
        if (*p == ',') {
            *p = '\0';
            fields[n++] = p + 1;
        }
    }
    return n;
}

static bool parse_nmea_coord(const char *val, const char *hemi, double *out_deg) {
    if (!val || !val[0] || !hemi || !hemi[0]) return false;
    double raw = strtod(val, NULL);
    if (raw == 0.0 && val[0] != '0') return false;
    double deg = floor(raw / 100.0);
    double mins = raw - deg * 100.0;
    double res = deg + mins / 60.0;
    if (hemi[0] == 'S' || hemi[0] == 'W') res = -res;
    *out_deg = res;
    return true;
}

static void parse_nmea_line(char *line) {
    if (!nmea_checksum_ok(line)) return;
    char *f[20];
    int nf = nmea_split(line, f, 20);
    if (nf < 6 || strlen(f[0]) < 6) return;
    const char *kind = f[0] + 3; // "GGA" or "RMC" regardless of $GP / $GN / $BD talker

    int64_t now_ms = esp_timer_get_time() / 1000;
    if (xSemaphoreTake(s_gps_mtx, pdMS_TO_TICKS(50)) != pdTRUE) return;
    s_gps.rx_sentences++;
    s_gps.last_rx_ms = now_ms;

    if (strcmp(kind, "GGA") == 0 && nf >= 10) {
        int q = atoi(f[6]);
        int sats = atoi(f[7]);
        s_gps.sats = sats;
        if (q > 0) {
            double lat = 0.0, lon = 0.0;
            if (parse_nmea_coord(f[2], f[3], &lat) && parse_nmea_coord(f[4], f[5], &lon)) {
                s_gps.has_fix = true;
                s_gps.lat_deg = lat;
                s_gps.lon_deg = lon;
            }
            if (f[9][0]) s_gps.alt_m = (int)lround(strtod(f[9], NULL));
        } else {
            s_gps.has_fix = false;
        }
        if (strlen(f[1]) >= 6) {
            snprintf(s_gps.utc_time, sizeof(s_gps.utc_time), "%c%c:%c%c:%c%c",
                     f[1][0], f[1][1], f[1][2], f[1][3], f[1][4], f[1][5]);
        }
    } else if (strcmp(kind, "RMC") == 0 && nf >= 10) {
        bool ok = (f[2][0] == 'A');
        if (ok) {
            double lat = 0.0, lon = 0.0;
            if (parse_nmea_coord(f[3], f[4], &lat) && parse_nmea_coord(f[5], f[6], &lon)) {
                s_gps.has_fix = true;
                s_gps.lat_deg = lat;
                s_gps.lon_deg = lon;
            }
        } else {
            s_gps.has_fix = false;
        }
        if (strlen(f[1]) >= 6) {
            snprintf(s_gps.utc_time, sizeof(s_gps.utc_time), "%c%c:%c%c:%c%c",
                     f[1][0], f[1][1], f[1][2], f[1][3], f[1][4], f[1][5]);
        }
        if (strlen(f[9]) >= 6) {
            snprintf(s_gps.utc_date, sizeof(s_gps.utc_date), "20%c%c-%c%c-%c%c",
                     f[9][4], f[9][5], f[9][2], f[9][3], f[9][0], f[9][1]);
        }
    } else if (strcmp(kind, "GSA") == 0 && nf >= 15) {
        int used = 0;
        for (int k = 3; k <= 14 && k < nf; k++) {
            if (f[k][0] >= '0' && f[k][0] <= '9') used++;
        }
        if (f[0][1] == 'G' && f[0][2] == 'P') s_used_gp = used;
        else if ((f[0][1] == 'B' && f[0][2] == 'D') || (f[0][1] == 'G' && f[0][2] == 'B')) s_used_bd = used;
        s_gps.gps_used = s_used_gp;
        s_gps.bd_used = s_used_bd;
    } else if (strcmp(kind, "GSV") == 0 && nf >= 4) {
        int tot_msgs = atoi(f[1]);
        int msg_num  = atoi(f[2]);
        int v = atoi(f[3]);
        if (v < 0) v = 0;
        if (v > 32) v = 32;
        /* Count satellites actually receiving RF signal (SNR > 0 dBHz in fields 7,11,15,19) */
        int msg_sig = 0;
        for (int idx = 7; idx < nf && idx <= 19; idx += 4) {
            if (f[idx][0] >= '0' && f[idx][0] <= '9' && atoi(f[idx]) > 0) msg_sig++;
        }
        if (f[0][1] == 'G' && f[0][2] == 'P') {
            s_vis_gp = v;
            if (msg_num <= 1) s_sig_gp_acc = 0;
            s_sig_gp_acc += msg_sig;
            if (msg_num >= tot_msgs) s_sig_gp = s_sig_gp_acc;
        } else if ((f[0][1] == 'B' && f[0][2] == 'D') || (f[0][1] == 'G' && f[0][2] == 'B')) {
            s_vis_bd = v;
            if (msg_num <= 1) s_sig_bd_acc = 0;
            s_sig_bd_acc += msg_sig;
            if (msg_num >= tot_msgs) s_sig_bd = s_sig_bd_acc;
        }
        s_gps.gps_vis = s_vis_gp;
        s_gps.bd_vis = s_vis_bd;
        s_gps.gps_sig = s_sig_gp;
        s_gps.bd_sig = s_sig_bd;
        s_gps.vis_sats = s_vis_gp + s_vis_bd;
    }

    xSemaphoreGive(s_gps_mtx);
}

static void gps_send_pcas(const char *body) {
    uint8_t cs = 0;
    for (const char *p = body; *p; p++) cs ^= (uint8_t)(*p);
    char frame[64];
    int n = snprintf(frame, sizeof(frame), "$%s*%02X\r\n", body, (unsigned)cs);
    if (n > 0) {
        uart_write_bytes(GPS_UART_NUM, frame, (size_t)n);
        uart_wait_tx_done(GPS_UART_NUM, pdMS_TO_TICKS(100));
    }
}

void gps_nmea_sleep(void) {
    /* Request ATGM336H low-power standby (retains ephemeris via onboard XH414 backup battery; UART RX wakes it) */
    s_duty_sleeping = false;
    s_fix_since_ms = 0;
    s_duty_wake_at_ms = 0;
    gps_send_pcas("PCAS12,65535");
    ESP_LOGI(TAG, "Sent ATGM336H standby command on TX=GPIO%d", GPS_UART_TX_PIN);
}

void gps_nmea_wake(void) {
    s_duty_sleeping = false;
    s_fix_since_ms = 0;
    s_duty_wake_at_ms = 0;
    const char wake[] = "\r\n\r\n";
    uart_write_bytes(GPS_UART_NUM, wake, sizeof(wake) - 1);
    uart_wait_tx_done(GPS_UART_NUM, pdMS_TO_TICKS(50));
    uart_flush_input(GPS_UART_NUM);
    ESP_LOGI(TAG, "Sent ATGM336H wake pulse on TX=GPIO%d", GPS_UART_TX_PIN);
}

bool gps_nmea_is_duty_sleeping(void) {
    return s_duty_sleeping;
}

static void gps_uart_task(void *arg) {
    (void)arg;
    uint8_t rx_buf[128];
    char line[128];
    int lpos = 0;
    int64_t last_nmea_log = 0;

    while (1) {
        if (power_is_sleeping() || s_duty_sleeping) {
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        int n = uart_read_bytes(GPS_UART_NUM, rx_buf, sizeof(rx_buf), pdMS_TO_TICKS(100));
        for (int i = 0; i < n; i++) {
            char c = (char)rx_buf[i];
            if (c == '$') {
                lpos = 0;
                line[lpos++] = c;
            } else if (c == '\r' || c == '\n') {
                if (lpos > 6) {
                    line[lpos] = '\0';
                    int64_t now_ms = esp_timer_get_time() / 1000;
                    if ((strncmp(line + 3, "GGA", 3) == 0 || strncmp(line + 3, "RMC", 3) == 0 ||
                         strncmp(line + 3, "GSV", 3) == 0 || strncmp(line + 3, "TXT", 3) == 0) &&
                        (now_ms - last_nmea_log >= 8000)) {
                        ESP_LOGI(TAG, "NMEA: %s", line);
                        if (strncmp(line + 3, "TXT", 3) == 0) last_nmea_log = now_ms;
                    }
                    parse_nmea_line(line);
                }
                lpos = 0;
            } else if (lpos > 0 && lpos < (int)sizeof(line) - 1) {
                line[lpos++] = c;
            }
        }
    }
}

void gps_nmea_trigger_search(void) {
    /* Cancel duty-cycle standby immediately, wake ATGM336H, ensure GPS+BDS dual-mode ($PCAS04,3) & Hot Start ($PCAS10,0) */
    s_duty_sleeping = false;
    s_fix_since_ms = 0;
    s_duty_wake_at_ms = 0;
    s_reacq_grace_until_ms = 0;
    s_cached_valid = false;
    const char wake[] = "\r\n\r\n";
    uart_write_bytes(GPS_UART_NUM, wake, sizeof(wake) - 1);
    uart_wait_tx_done(GPS_UART_NUM, pdMS_TO_TICKS(50));
    uart_flush_input(GPS_UART_NUM);
    vTaskDelay(pdMS_TO_TICKS(30));
    gps_send_pcas("PCAS04,3");
    vTaskDelay(pdMS_TO_TICKS(20));
    gps_send_pcas("PCAS10,0");
    ESP_LOGI(TAG, "Triggered ATGM336H GPS+BDS dual-mode hot-start search!");
}

static void gps_duty_cycle_tick(void) {
    if (power_is_sleeping()) return;
    int64_t now_ms = esp_timer_get_time() / 1000;

    if (s_duty_sleeping) {
        if (now_ms >= s_duty_wake_at_ms) {
            ESP_LOGI(TAG, "GPS duty-cycle 4-min standby done -> waking ATGM336H for hot-start refresh");
            s_duty_sleeping = false;
            s_fix_since_ms = 0;
            s_reacq_grace_until_ms = now_ms + GPS_DUTY_REACQ_GRACE_MS;
            const char wake[] = "\r\n\r\n";
            uart_write_bytes(GPS_UART_NUM, wake, sizeof(wake) - 1);
            uart_wait_tx_done(GPS_UART_NUM, pdMS_TO_TICKS(50));
            uart_flush_input(GPS_UART_NUM);
            vTaskDelay(pdMS_TO_TICKS(30));
            gps_send_pcas("PCAS10,0");
        }
        return;
    }

    gps_state_t live;
    if (s_gps_mtx && xSemaphoreTake(s_gps_mtx, pdMS_TO_TICKS(50)) == pdTRUE) {
        live = s_gps;
        xSemaphoreGive(s_gps_mtx);
    } else {
        return;
    }

    bool alive = (live.rx_sentences > 0) && ((now_ms - live.last_rx_ms) < 10000);
    if (alive && live.has_fix) {
        s_cached_gps = live;
        s_cached_valid = true;
        s_reacq_grace_until_ms = 0;
        if (s_fix_since_ms == 0) {
            s_fix_since_ms = now_ms;
        } else if (now_ms - s_fix_since_ms >= GPS_DUTY_HOLD_FIX_MS) {
            /* Locked & settled for 15s -> cache fix & put ATGM336H into 4-min standby to save power */
            char body[32];
            snprintf(body, sizeof(body), "PCAS12,%d", GPS_DUTY_SLEEP_SEC);
            gps_send_pcas(body);
            s_duty_sleeping = true;
            s_duty_wake_at_ms = now_ms + GPS_DUTY_SLEEP_MS;
            s_fix_since_ms = 0;
            ESP_LOGI(TAG, "GPS 3D fix settled (%.4f,%.4f,sats=%d) -> ATGM336H standby %ds (duty-cycle power save!)",
                     live.lat_deg, live.lon_deg, live.sats, GPS_DUTY_SLEEP_SEC);
        }
    } else {
        s_fix_since_ms = 0;
    }
}

static void gps_push_to_nx(bool sleeping, bool full_push) {
    if (!nx_telnet_is_connected()) return;

    if (full_push || sleeping) {
        gps_state_t st;
        gps_nmea_get_state(&st);

        char cmd[416];
        char out[128];
        out[0] = '\0';
        uint32_t up_s  = power_get_uptime_sec();
        uint32_t slp_s = power_get_sleep_sec();
        snprintf(cmd, sizeof(cmd),
                 "printf 'LINK=%d\\nSLEEP=%d\\nUP=%lu\\nSLP=%lu\\nFIX=%d\\nLAT=%.5f\\nLON=%.5f\\nALT=%d\\n"
                 "SATS=%d\\nVIS=%d\\nGUSE=%d\\nBUSE=%d\\nGSIG=%d\\nBSIG=%d\\nGVIS=%d\\nBVIS=%d\\n"
                 "TIME=%s\\nDATE=%s\\nRX=%lu\\n' "
                 "> /tmp/m11_gps.tmp && mv /tmp/m11_gps.tmp /tmp/m11_gps.txt",
                 sleeping ? 0 : 1,
                 sleeping ? 1 : 0,
                 (unsigned long)up_s, (unsigned long)slp_s,
                 st.has_fix ? 1 : 0,
                 st.lat_deg, st.lon_deg, st.alt_m,
                 st.sats, st.vis_sats, st.gps_used, st.bd_used,
                 st.gps_sig, st.bd_sig, st.gps_vis, st.bd_vis,
                 st.utc_time[0] ? st.utc_time : "--:--:--",
                 st.utc_date[0] ? st.utc_date : "---- -- --",
                 (unsigned long)st.rx_sentences);
        if (nx_telnet_exec(cmd, out, sizeof(out), 1200) != ESP_OK) return;
    }

    if (!sleeping) {
        /* Separate short Telnet command so echo (~55B) NEVER truncates command token in cout[256]! */
        char cout[256];
        cout[0] = '\0';
        if (nx_telnet_exec("cat /tmp/m11_esp_cmd 2>/dev/null; rm -f /tmp/m11_esp_cmd",
                           cout, sizeof(cout), 800) == ESP_OK) {
            if (strstr(cout, "M11_CMD_GO_SLEEP") != NULL) {
                ESP_LOGI(TAG, "Received M11_CMD_GO_SLEEP from NX2000 Wi-Fi page!");
                power_request_sleep();
            } else if (strstr(cout, "M11_CMD_GPS_SEARCH") != NULL) {
                ESP_LOGI(TAG, "Received M11_CMD_GPS_SEARCH from NX2000 GPS Map!");
                gps_nmea_trigger_search();
            }
        }
    }
}

void gps_nmea_notify_nx_sleep(void) {
    gps_push_to_nx(true, true);
}

static void gps_nx_push_task(void *arg) {
    (void)arg;
    bool was_conn = false;
    bool last_fix = false;
    int last_sats = -1, last_gsig = -1, last_bsig = -1, last_gvis = -1, last_bvis = -1;
    int32_t last_lat4 = 0, last_lon4 = 0;
    int cycle = 0;

    while (1) {
        gps_duty_cycle_tick();
        bool conn = nx_telnet_is_connected();
        if (power_is_sleeping() || !conn) {
            was_conn = false;
            cycle = 0;
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }
        gps_state_t st;
        gps_nmea_get_state(&st);

        /* Adaptive cadence: fast 1.2s live updates while SEARCHING so UI feels snappy,
         * relaxed 2.5s cmd / 5.0s GPS sync once 3D LOCKED or duty-sleeping to save Wi-Fi power! */
        if (was_conn) {
            vTaskDelay(pdMS_TO_TICKS(st.has_fix ? 2500 : 1200));
            if (power_is_sleeping() || !nx_telnet_is_connected()) continue;
            gps_duty_cycle_tick();
            gps_nmea_get_state(&st);
        }
        int32_t lat4 = (int32_t)lround(st.lat_deg * 10000.0);
        int32_t lon4 = (int32_t)lround(st.lon_deg * 10000.0);
        bool changed = (!was_conn || !st.has_fix || st.has_fix != last_fix || st.sats != last_sats ||
                        st.gps_sig != last_gsig || st.bd_sig != last_bsig ||
                        st.gps_vis != last_gvis || st.bd_vis != last_bvis ||
                        lat4 != last_lat4 || lon4 != last_lon4);
        /* Full GPS update every 1.2s while searching, or on change / every 5s once locked */
        bool full = changed || ((cycle % 2) == 0);
        if (full) {
            last_fix = st.has_fix;
            last_sats = st.sats;
            last_gsig = st.gps_sig;
            last_bsig = st.bd_sig;
            last_gvis = st.gps_vis;
            last_bvis = st.bd_vis;
            last_lat4 = lat4;
            last_lon4 = lon4;
        }
        was_conn = true;
        cycle++;
        gps_push_to_nx(false, full);
    }
}

esp_err_t gps_nmea_init(void) {
    s_gps_mtx = xSemaphoreCreateMutex();
    if (!s_gps_mtx) return ESP_ERR_NO_MEM;

    uart_config_t cfg = {
        .baud_rate = GPS_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity    = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_XTAL, /* Immune to 40<->80MHz DFS CPU frequency scaling */
    };
    ESP_ERROR_CHECK(uart_driver_install(GPS_UART_NUM, 1024, 256, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(GPS_UART_NUM, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(GPS_UART_NUM, GPS_UART_TX_PIN, GPS_UART_RX_PIN,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    ESP_LOGI(TAG, "ATGM336H GPS+BeiDou UART1 ready (XTAL clk): RX=GPIO%d TX=GPIO%d (%d baud)",
             GPS_UART_RX_PIN, GPS_UART_TX_PIN, GPS_UART_BAUD);
    xTaskCreate(gps_uart_task, "gps_uart", 4096, NULL, 5, NULL);
    xTaskCreate(gps_nx_push_task, "gps_nx", 4096, NULL, 3, NULL);
    return ESP_OK;
}

void gps_nmea_get_state(gps_state_t *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    int64_t now_ms = esp_timer_get_time() / 1000;
    if (s_gps_mtx && xSemaphoreTake(s_gps_mtx, pdMS_TO_TICKS(50)) == pdTRUE) {
        *out = s_gps;
        xSemaphoreGive(s_gps_mtx);
    }
    /* While ATGM336H is in 4-min duty-cycle standby (or 25s hot-start reacquisition grace),
     * keep serving the last locked 3D fix so the camera map & EXIF stay green and accurate! */
    if (s_cached_valid && (s_duty_sleeping || (!out->has_fix && now_ms < s_reacq_grace_until_ms))) {
        uint32_t live_rx = out->rx_sentences;
        *out = s_cached_gps;
        if (live_rx > out->rx_sentences) out->rx_sentences = live_rx;
        return;
    }
    bool alive = (out->rx_sentences > 0) && ((now_ms - out->last_rx_ms) < 10000);
    if (!alive) out->has_fix = false;
}
