#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define WIFI_AP_SSID           "NX2000-Remote"
#define WIFI_AP_PASS           "nx2000remote"
#define WIFI_AP_CHANNEL        1
#define WIFI_AP_MAX_CONN       4
#define WIFI_LOW_TX_POWER_QDBM 24  /* 24 * 0.25 dBm = 6.0 dBm (~4 mW vs 100 mW default, -14 dB less GPS RFI) */

esp_err_t wifi_mgr_init(void);

esp_err_t wifi_mgr_set_sta(const char *ssid, const char *password);
esp_err_t wifi_mgr_get_sta_config(char *ssid, size_t ssid_len);

esp_err_t wifi_mgr_set_cam_ip(const char *ip);
esp_err_t wifi_mgr_get_cam_ip(char *ip, size_t ip_len);

bool wifi_mgr_is_sta_connected(void);
bool wifi_mgr_is_ap_active(void);
int  wifi_mgr_get_ap_clients(void);
void wifi_mgr_power_tick(void);
void wifi_mgr_reconnect_sta(void);
void wifi_mgr_pause(void);
void wifi_mgr_resume(void);
void wifi_mgr_get_sta_ip(char *ip, size_t ip_len);
void wifi_mgr_get_ap_ip(char *ip, size_t ip_len);

/**
 * Write JSON status of Wi-Fi (AP/STA IPs, connected stations) into buf.
 */
int wifi_mgr_get_status_json(char *buf, size_t buf_len);

/**
 * Scan SoftAP clients and/or STA /24 subnet for open TCP port 23 (Telnet).
 * Writes JSON array of discovered IPs into buf, e.g. {"hosts":["192.168.4.2"]}.
 */
int wifi_mgr_scan_telnet_hosts(char *buf, size_t buf_len);

#ifdef __cplusplus
}
#endif
