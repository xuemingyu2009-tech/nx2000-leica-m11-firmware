#include "wifi_mgr.h"

#include <string.h>
#include <stdio.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <errno.h>
#include <unistd.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_wifi_ap_get_sta_list.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "lwip/ip4_addr.h"

static const char *TAG = "wifi_mgr";
static const char *NVS_NS = "nx_cfg";

static esp_netif_t *s_ap_netif = NULL;
static esp_netif_t *s_sta_netif = NULL;
static bool s_sta_connected = false;
static bool s_ap_active = true;
static int s_ap_clients = 0;
static int64_t s_ap_idle_since_ms = 0;
static char s_sta_ip[16] = "";
static char s_sta_ssid[33] = "";
static char s_cam_ip[32] = "192.168.0.1";
static int s_retry_count = 0;
static volatile bool s_wifi_paused = false;

/* Auto-disable SoftAP 30s after STA connects with 0 AP clients so ESP32 can enter WIFI_PS_MAX_MODEM (~15-20 mA vs ~120 mA) */
#define AP_AUTO_OFF_DELAY_MS 30000

static void apply_low_tx_power(void) {
    esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20);
    esp_err_t err = esp_wifi_set_max_tx_power(WIFI_LOW_TX_POWER_QDBM);
    int8_t actual = 0;
    esp_wifi_get_max_tx_power(&actual);
    ESP_LOGI(TAG, "Wi-Fi max TX power set=%d (%.2f dBm), actual=%d (%.2f dBm), HT20, err=%s",
             WIFI_LOW_TX_POWER_QDBM, WIFI_LOW_TX_POWER_QDBM * 0.25f,
             actual, actual * 0.25f, esp_err_to_name(err));
}

static void load_nvs_config(void) {
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        size_t len = sizeof(s_sta_ssid);
        if (nvs_get_str(h, "sta_ssid", s_sta_ssid, &len) != ESP_OK) {
            s_sta_ssid[0] = '\0';
        }
        len = sizeof(s_cam_ip);
        if (nvs_get_str(h, "cam_ip", s_cam_ip, &len) != ESP_OK) {
            strncpy(s_cam_ip, "192.168.0.1", sizeof(s_cam_ip) - 1);
        }
        nvs_close(h);
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data) {
    if (event_base == WIFI_EVENT) {
        if (event_id == WIFI_EVENT_STA_START) {
            if (!s_wifi_paused && s_sta_ssid[0] != '\0') {
                esp_wifi_connect();
            }
        } else if (event_id == WIFI_EVENT_STA_DISCONNECTED) {
            s_sta_connected = false;
            s_sta_ip[0] = '\0';
            if (!s_wifi_paused && s_sta_ssid[0] != '\0' && s_retry_count < 10) {
                s_retry_count++;
                ESP_LOGI(TAG, "Reconnecting STA (%d/10)...", s_retry_count);
                esp_wifi_connect();
            }
        } else if (event_id == WIFI_EVENT_AP_STACONNECTED) {
            wifi_event_ap_staconnected_t *ev = (wifi_event_ap_staconnected_t *)event_data;
            s_ap_clients++;
            s_ap_idle_since_ms = 0;
            ESP_LOGI(TAG, "AP station connected (%d): " MACSTR, s_ap_clients, MAC2STR(ev->mac));
        } else if (event_id == WIFI_EVENT_AP_STADISCONNECTED) {
            wifi_event_ap_stadisconnected_t *ev = (wifi_event_ap_stadisconnected_t *)event_data;
            if (s_ap_clients > 0) s_ap_clients--;
            if (s_ap_clients == 0 && s_sta_connected) {
                s_ap_idle_since_ms = esp_timer_get_time() / 1000;
            }
            ESP_LOGI(TAG, "AP station disconnected (%d): " MACSTR, s_ap_clients, MAC2STR(ev->mac));
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ev = (ip_event_got_ip_t *)event_data;
        snprintf(s_sta_ip, sizeof(s_sta_ip), IPSTR, IP2STR(&ev->ip_info.ip));
        s_sta_connected = true;
        s_retry_count = 0;
        if (s_ap_active && s_ap_clients == 0) {
            s_ap_idle_since_ms = esp_timer_get_time() / 1000;
        }
        ESP_LOGI(TAG, "STA got IP: %s", s_sta_ip);
    }
}

esp_err_t wifi_mgr_init(void) {
    load_nvs_config();

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    s_ap_netif = esp_netif_create_default_wifi_ap();
    s_sta_netif = esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL, NULL));

    wifi_config_t ap_config = {
        .ap = {
            .ssid = WIFI_AP_SSID,
            .ssid_len = strlen(WIFI_AP_SSID),
            .channel = WIFI_AP_CHANNEL,
            .password = WIFI_AP_PASS,
            .max_connection = WIFI_AP_MAX_CONN,
            .authmode = WIFI_AUTH_WPA2_PSK,
        },
    };

    wifi_config_t sta_config = {0};
    sta_config.sta.listen_interval = 3;
    if (s_sta_ssid[0] != '\0') {
        char sta_pass[65] = {0};
        nvs_handle_t h;
        if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
            size_t len = sizeof(sta_pass);
            nvs_get_str(h, "sta_pass", sta_pass, &len);
            nvs_close(h);
        }
        strncpy((char *)sta_config.sta.ssid, s_sta_ssid, sizeof(sta_config.sta.ssid) - 1);
        strncpy((char *)sta_config.sta.password, sta_pass, sizeof(sta_config.sta.password) - 1);
    }

    s_ap_active = true;
    s_ap_clients = 0;
    s_ap_idle_since_ms = 0;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_config));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta_config));
    ESP_ERROR_CHECK(esp_wifi_start());
    apply_low_tx_power();

    ESP_LOGI(TAG, "Wi-Fi APSTA started (low TX 8.5dBm, AP auto-off 45s after STA link). AP SSID: %s", WIFI_AP_SSID);
    return ESP_OK;
}

esp_err_t wifi_mgr_set_sta(const char *ssid, const char *password) {
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;

    strncpy(s_sta_ssid, ssid ? ssid : "", sizeof(s_sta_ssid) - 1);
    s_sta_ssid[sizeof(s_sta_ssid) - 1] = '\0';

    nvs_set_str(h, "sta_ssid", s_sta_ssid);
    nvs_set_str(h, "sta_pass", password ? password : "");
    nvs_commit(h);
    nvs_close(h);

    s_retry_count = 0;
    s_sta_connected = false;
    s_sta_ip[0] = '\0';
    esp_wifi_disconnect();

    if (s_sta_ssid[0] != '\0') {
        wifi_config_t sta_config = {0};
        sta_config.sta.listen_interval = 3;
        strncpy((char *)sta_config.sta.ssid, s_sta_ssid, sizeof(sta_config.sta.ssid) - 1);
        if (password) {
            strncpy((char *)sta_config.sta.password, password, sizeof(sta_config.sta.password) - 1);
        }
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta_config));
        esp_wifi_connect();
    }
    return ESP_OK;
}

esp_err_t wifi_mgr_get_sta_config(char *ssid, size_t ssid_len) {
    if (ssid && ssid_len > 0) {
        strncpy(ssid, s_sta_ssid, ssid_len - 1);
        ssid[ssid_len - 1] = '\0';
    }
    return ESP_OK;
}

esp_err_t wifi_mgr_set_cam_ip(const char *ip) {
    if (!ip || !ip[0]) return ESP_ERR_INVALID_ARG;
    strncpy(s_cam_ip, ip, sizeof(s_cam_ip) - 1);
    s_cam_ip[sizeof(s_cam_ip) - 1] = '\0';

    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_str(h, "cam_ip", s_cam_ip);
        nvs_commit(h);
        nvs_close(h);
    }
    return ESP_OK;
}

esp_err_t wifi_mgr_get_cam_ip(char *ip, size_t ip_len) {
    if (ip && ip_len > 0) {
        strncpy(ip, s_cam_ip, ip_len - 1);
        ip[ip_len - 1] = '\0';
    }
    return ESP_OK;
}

bool wifi_mgr_is_sta_connected(void) {
    return s_sta_connected;
}

bool wifi_mgr_is_ap_active(void) {
    return s_ap_active;
}

int wifi_mgr_get_ap_clients(void) {
    return s_ap_clients;
}

void wifi_mgr_power_tick(void) {
    if (s_wifi_paused || !s_ap_active) return;
    if (!s_sta_connected || s_ap_clients > 0 || s_ap_idle_since_ms == 0) return;

    int64_t now_ms = esp_timer_get_time() / 1000;
    if (now_ms - s_ap_idle_since_ms >= AP_AUTO_OFF_DELAY_MS) {
        ESP_LOGI(TAG, "Auto-disabling idle SoftAP -> pure STA + WIFI_PS_MAX_MODEM (DTIMx3) + 6.0dBm!");
        if (esp_wifi_set_mode(WIFI_MODE_STA) == ESP_OK) {
            s_ap_active = false;
            esp_wifi_set_ps(WIFI_PS_MAX_MODEM);
            apply_low_tx_power();
        }
    }
}

void wifi_mgr_reconnect_sta(void) {
    if (!s_wifi_paused && !s_sta_connected && s_sta_ssid[0] != '\0') {
        esp_wifi_connect();
    }
}

void wifi_mgr_pause(void) {
    s_wifi_paused = true;
    s_sta_connected = false;
    s_sta_ip[0] = '\0';
    esp_wifi_stop();
}

void wifi_mgr_resume(void) {
    s_wifi_paused = false;
    s_retry_count = 0;
    /* After Light Sleep wake, resume directly in pure low-power STA mode if camera SSID is known */
    if (s_sta_ssid[0] != '\0') {
        s_ap_active = false;
        s_ap_clients = 0;
        esp_wifi_set_mode(WIFI_MODE_STA);
    }
    esp_wifi_start();
    if (!s_ap_active) {
        esp_wifi_set_ps(WIFI_PS_MAX_MODEM);
    }
    apply_low_tx_power();
}

void wifi_mgr_get_sta_ip(char *ip, size_t ip_len) {
    if (ip && ip_len > 0) {
        strncpy(ip, s_sta_ip, ip_len - 1);
        ip[ip_len - 1] = '\0';
    }
}

void wifi_mgr_get_ap_ip(char *ip, size_t ip_len) {
    esp_netif_ip_info_t info;
    if (s_ap_netif && esp_netif_get_ip_info(s_ap_netif, &info) == ESP_OK) {
        snprintf(ip, ip_len, IPSTR, IP2STR(&info.ip));
    } else {
        strncpy(ip, "192.168.4.1", ip_len - 1);
        ip[ip_len - 1] = '\0';
    }
}

int wifi_mgr_get_status_json(char *buf, size_t buf_len) {
    char ap_ip[16];
    wifi_mgr_get_ap_ip(ap_ip, sizeof(ap_ip));

    int pos = snprintf(buf, buf_len,
        "{\"ap_ssid\":\"%s\",\"ap_ip\":\"%s\",\"sta_ssid\":\"%s\",\"sta_connected\":%s,\"sta_ip\":\"%s\",\"cam_ip\":\"%s\",\"ap_clients\":[",
        WIFI_AP_SSID, ap_ip, s_sta_ssid,
        s_sta_connected ? "true" : "false", s_sta_ip, s_cam_ip);

    wifi_sta_list_t sta_list = {0};
    wifi_sta_mac_ip_list_t netif_list = {0};
    if (s_ap_active &&
        esp_wifi_ap_get_sta_list(&sta_list) == ESP_OK &&
        esp_wifi_ap_get_sta_list_with_ip(&sta_list, &netif_list) == ESP_OK) {
        for (int i = 0; i < netif_list.num && pos < (int)buf_len - 64; i++) {
            pos += snprintf(buf + pos, buf_len - pos,
                "%s{\"ip\":\"" IPSTR "\",\"mac\":\"" MACSTR "\"}",
                (i > 0) ? "," : "",
                IP2STR(&netif_list.sta[i].ip),
                MAC2STR(netif_list.sta[i].mac));
        }
    }

    pos += snprintf(buf + pos, buf_len - pos, "]}");
    return pos;
}

static bool probe_tcp_port(uint32_t ip_net_order, uint16_t port, int timeout_ms) {
    int sock = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
    if (sock < 0) return false;

    int flags = fcntl(sock, F_GETFL, 0);
    fcntl(sock, F_SETFL, flags | O_NONBLOCK);

    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(port),
        .sin_addr.s_addr = ip_net_order,
    };

    int res = connect(sock, (struct sockaddr *)&addr, sizeof(addr));
    bool ok = false;
    if (res == 0) {
        ok = true;
    } else if (errno == EINPROGRESS) {
        fd_set wfds;
        FD_ZERO(&wfds);
        FD_SET(sock, &wfds);
        struct timeval tv = {
            .tv_sec = timeout_ms / 1000,
            .tv_usec = (timeout_ms % 1000) * 1000,
        };
        if (select(sock + 1, NULL, &wfds, NULL, &tv) > 0) {
            int err = 0;
            socklen_t len = sizeof(err);
            if (getsockopt(sock, SOL_SOCKET, SO_ERROR, &err, &len) == 0 && err == 0) {
                ok = true;
            }
        }
    }

    close(sock);
    return ok;
}

int wifi_mgr_scan_telnet_hosts(char *buf, size_t buf_len) {
    int pos = snprintf(buf, buf_len, "{\"hosts\":[");
    int found = 0;

    // 1. Probe SoftAP connected clients
    wifi_sta_list_t sta_list = {0};
    wifi_sta_mac_ip_list_t netif_list = {0};
    if (s_ap_active &&
        esp_wifi_ap_get_sta_list(&sta_list) == ESP_OK &&
        esp_wifi_ap_get_sta_list_with_ip(&sta_list, &netif_list) == ESP_OK) {
        for (int i = 0; i < netif_list.num; i++) {
            uint32_t ip = netif_list.sta[i].ip.addr;
            if (ip != 0 && probe_tcp_port(ip, 23, 120)) {
                char ip_str[16];
                snprintf(ip_str, sizeof(ip_str), IPSTR, IP2STR(&netif_list.sta[i].ip));
                pos += snprintf(buf + pos, buf_len - pos, "%s\"%s\"", found++ ? "," : "", ip_str);
            }
        }
    }

    // 2. If STA is connected, scan its /24 subnet for port 23
    if (s_sta_connected && s_sta_netif) {
        esp_netif_ip_info_t info;
        if (esp_netif_get_ip_info(s_sta_netif, &info) == ESP_OK) {
            uint32_t self_host = ntohl(info.ip.addr);
            uint32_t base = self_host & 0xFFFFFF00;
            for (uint32_t h = 1; h <= 254 && pos < (int)buf_len - 32; h++) {
                uint32_t target = base | h;
                if (target == self_host) continue;
                if (probe_tcp_port(htonl(target), 23, 25)) {
                    struct in_addr ina = { .s_addr = htonl(target) };
                    pos += snprintf(buf + pos, buf_len - pos, "%s\"%s\"",
                                    found++ ? "," : "", inet_ntoa(ina));
                }
            }
        }
    }

    pos += snprintf(buf + pos, buf_len - pos, "]}");
    return pos;
}
