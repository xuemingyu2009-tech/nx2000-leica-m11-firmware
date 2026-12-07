#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "nvs_flash.h"

#include "wifi_mgr.h"
#include "nx_telnet.h"
#include "web_server.h"
#include "knob_8421.h"
#include "gps_nmea.h"
#include "power_idle.h"

static const char *TAG = "main";

/* Camera-off auto-sleep thresholds: 60s after camera powers off, or 90s on boot if no camera & 0 AP clients */
#define CAM_OFF_SLEEP_AFTER_CONN_MS   60000
#define CAM_OFF_SLEEP_COLD_BOOT_MS    90000

static volatile bool s_sleep_req = false;
static volatile bool s_sleeping  = false;
static int64_t s_sleep_total_us  = 0;

void power_request_sleep(void) {
    s_sleep_req = true;
}

bool power_sleep_requested(void) {
    return s_sleep_req;
}

bool power_is_sleeping(void) {
    return s_sleeping;
}

void power_set_sleeping(bool sleeping) {
    s_sleeping = sleeping;
}

uint32_t power_get_uptime_sec(void) {
    int64_t us = esp_timer_get_time();
    return (us > 0) ? (uint32_t)(us / 1000000LL) : 0u;
}

uint32_t power_get_sleep_sec(void) {
    return (s_sleep_total_us > 0) ? (uint32_t)(s_sleep_total_us / 1000000LL) : 0u;
}

static void enter_manual_light_sleep(void) {
    const int kpins[4] = { KNOB_PIN_1, KNOB_PIN_2, KNOB_PIN_4, KNOB_PIN_8 };
    s_sleep_req = false;

    ESP_LOGW(TAG, "================================================");
    ESP_LOGW(TAG, "  ESP32 ENTERING LIGHT SLEEP (LOW POWER MODE)   ");
    ESP_LOGW(TAG, "  Turn 8421 shutter dial 1 click to wake up!    ");
    ESP_LOGW(TAG, "================================================");

    /* 1. Notify NX2000 over Telnet FIRST so the camera shows the Sleep Prompt immediately */
    power_set_sleeping(true);
    gps_nmea_notify_nx_sleep();
    vTaskDelay(pdMS_TO_TICKS(60));

    /* 2. Shut down Telnet, ATGM336H GPS standby, and Wi-Fi radio */
    nx_telnet_disconnect();
    gps_nmea_sleep();
    wifi_mgr_pause();
    vTaskDelay(pdMS_TO_TICKS(80));

    /* 3. Arm per-pin opposite-level wakeup on all 4 BCD dial GPIOs so ANY 1-click turn wakes instantly */
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    for (int i = 0; i < 4; i++) {
        int lvl = gpio_get_level(kpins[i]);
        gpio_wakeup_enable(kpins[i], lvl ? GPIO_INTR_LOW_LEVEL : GPIO_INTR_HIGH_LEVEL);
    }
    esp_sleep_enable_gpio_wakeup();

    fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(40));

    int64_t sleep_t0 = esp_timer_get_time();
    esp_light_sleep_start();
    int64_t slept_us = esp_timer_get_time() - sleep_t0;
    if (slept_us > 0) s_sleep_total_us += slept_us;

    /* ---- Woken up by 8421 dial click ---- */
    esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
    for (int i = 0; i < 4; i++) {
        gpio_wakeup_disable(kpins[i]);
    }
    s_sleep_req = false;
    power_set_sleeping(false);
    knob_8421_rearm_edge_intr();
    gps_nmea_wake();
    wifi_mgr_resume();

    ESP_LOGI(TAG, "================================================");
    ESP_LOGI(TAG, "  ESP32 WOKE UP! cause=%d knob=%X(%s)",
             (int)cause, (unsigned)knob_8421_get_pos(), knob_8421_get_label(knob_8421_get_pos()));
    ESP_LOGI(TAG, "================================================");
}

static void auto_connect_task(void *arg) {
    (void)arg;
    int tick = 0;
    int reconn_miss = 0;
    bool ever_connected = false;
    int64_t disc_since_ms = esp_timer_get_time() / 1000;

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(500));
        tick++;

        if (power_sleep_requested()) {
            enter_manual_light_sleep();
            tick = 0;
            reconn_miss = 0;
            ever_connected = false;
            disc_since_ms = esp_timer_get_time() / 1000;
            continue;
        }

        if ((tick % 6) != 0) continue; /* every 3 seconds */

        /* Auto-shut down idle SoftAP -> pure STA + WIFI_PS_MAX_MODEM */
        wifi_mgr_power_tick();

        /* Log status every 9 seconds to avoid unnecessary USB-Serial wakeups */
        if ((tick % 18) == 0) {
            char sta_ip[16] = {0};
            char cam_ip[32] = {0};
            wifi_mgr_get_sta_ip(sta_ip, sizeof(sta_ip));
            wifi_mgr_get_cam_ip(cam_ip, sizeof(cam_ip));
            uint8_t kpos = knob_8421_get_pos();
            gps_state_t gst;
            gps_nmea_get_state(&gst);
            ESP_LOGI(TAG, "[STATUS] mode=%s up=%lus(slp=%lus) sta=%s(%s) telnet=%s(%s) knob=%X(%s) gps=%s(%.4f,%.4f,G=%d/%d/%d,BD=%d/%d/%d,rx=%lu)",
                     wifi_mgr_is_ap_active() ? "APSTA" : "STA-PS",
                     (unsigned long)power_get_uptime_sec(), (unsigned long)power_get_sleep_sec(),
                     wifi_mgr_is_sta_connected() ? "OK" : "WAIT",
                     sta_ip[0] ? sta_ip : "-",
                     nx_telnet_is_connected() ? "OK" : "WAIT",
                     cam_ip[0] ? cam_ip : "-",
                     (unsigned)kpos, knob_8421_get_label(kpos),
                     gps_nmea_is_duty_sleeping() ? "DUTY-FIX" : (gst.has_fix ? "FIX" : "SEARCH"),
                     gst.lat_deg, gst.lon_deg,
                     gst.gps_used, gst.gps_sig, gst.gps_vis, gst.bd_used, gst.bd_sig, gst.bd_vis,
                     (unsigned long)gst.rx_sentences);
        }

        if (!wifi_mgr_is_sta_connected()) {
            int64_t now_ms = esp_timer_get_time() / 1000;
            if (wifi_mgr_get_ap_clients() > 0) {
                /* Phone is actively using configuration SoftAP: do not auto-sleep */
                disc_since_ms = now_ms;
            } else {
                if (disc_since_ms == 0) disc_since_ms = now_ms;
                int64_t limit_ms = ever_connected ? CAM_OFF_SLEEP_AFTER_CONN_MS : CAM_OFF_SLEEP_COLD_BOOT_MS;
                if (now_ms - disc_since_ms >= limit_ms) {
                    ESP_LOGW(TAG, "Camera offline for %ds (0 AP clients) -> auto Light Sleep! Turn 8421 dial to wake.",
                             (int)(limit_ms / 1000));
                    enter_manual_light_sleep();
                    tick = 0;
                    reconn_miss = 0;
                    ever_connected = false;
                    disc_since_ms = esp_timer_get_time() / 1000;
                    continue;
                }
            }

            /* Back off active Wi-Fi reconnect scans from 3s -> 12s when camera is off */
            reconn_miss++;
            if (reconn_miss <= 5 || (reconn_miss % 4) == 0) {
                wifi_mgr_reconnect_sta();
            }
        } else {
            ever_connected = true;
            disc_since_ms = 0;
            reconn_miss = 0;
            if (!nx_telnet_is_connected()) {
                char cam_ip[32] = {0};
                wifi_mgr_get_cam_ip(cam_ip, sizeof(cam_ip));
                if (cam_ip[0] != '\0') {
                    ESP_LOGI(TAG, "Auto-connecting Telnet to %s...", cam_ip);
                    if (nx_telnet_connect(cam_ip) == ESP_OK) {
                        knob_8421_notify_event();
                    }
                }
            }
        }
    }
}

void app_main(void) {
    /* Enable Dynamic Frequency Scaling (40..80 MHz) to cut idle CPU power while keeping XTAL UART1 rock-solid */
    esp_pm_config_t pm_cfg = {
        .max_freq_mhz = 80,
        .min_freq_mhz = 40,
        .light_sleep_enable = false,
    };
    esp_err_t pm_err = esp_pm_configure(&pm_cfg);
    ESP_LOGI(TAG, "Power management DFS 40-80MHz: %s", esp_err_to_name(pm_err));

    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    ESP_ERROR_CHECK(nx_telnet_init());
    ESP_ERROR_CHECK(knob_8421_init());
    ESP_ERROR_CHECK(gps_nmea_init());
    ESP_ERROR_CHECK(wifi_mgr_init());
    ESP_ERROR_CHECK(web_server_start());

    char ap_ip[16];
    wifi_mgr_get_ap_ip(ap_ip, sizeof(ap_ip));
    ESP_LOGI(TAG, "==========================================");
    ESP_LOGI(TAG, "NX2000 ESP32-S3 Remote Control Ready!");
    ESP_LOGI(TAG, "Sleep Mode    : Manual (NX2000 Wi-Fi page)");
    ESP_LOGI(TAG, "Wi-Fi AP SSID : %s", WIFI_AP_SSID);
    ESP_LOGI(TAG, "Wi-Fi AP Pass : %s", WIFI_AP_PASS);
    ESP_LOGI(TAG, "Web Control UI: http://%s/", ap_ip);
    ESP_LOGI(TAG, "==========================================");

    xTaskCreate(auto_connect_task, "auto_tel", 4096, NULL, 4, NULL);
}
