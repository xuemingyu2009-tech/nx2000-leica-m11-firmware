#include "web_server.h"
#include "wifi_mgr.h"
#include "nx_telnet.h"
#include "knob_8421.h"
#include "gps_nmea.h"
#include "power_idle.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#include "esp_log.h"
#include "esp_http_server.h"
#include "esp_http_client.h"
#include "cJSON.h"

static const char *TAG = "web_srv";

extern const uint8_t index_html_start[] asm("_binary_index_html_start");
extern const uint8_t index_html_end[]   asm("_binary_index_html_end");

static esp_err_t read_req_json(httpd_req_t *req, cJSON **out_json) {
    int total = req->content_len;
    if (total <= 0 || total > 4096) {
        return ESP_ERR_INVALID_SIZE;
    }
    char *buf = malloc(total + 1);
    if (!buf) return ESP_ERR_NO_MEM;

    int received = 0;
    while (received < total) {
        int r = httpd_req_recv(req, buf + received, total - received);
        if (r <= 0) {
            free(buf);
            return ESP_FAIL;
        }
        received += r;
    }
    buf[total] = '\0';

    cJSON *json = cJSON_Parse(buf);
    free(buf);
    if (!json) return ESP_ERR_INVALID_ARG;
    *out_json = json;
    return ESP_OK;
}

static esp_err_t send_json_resp(httpd_req_t *req, const char *json_str, httpd_err_code_t err_code) {
    (void)err_code;
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, json_str);
}

static esp_err_t send_ok_json(httpd_req_t *req, bool ok, const char *msg) {
    cJSON *root = cJSON_CreateObject();
    cJSON_AddBoolToObject(root, "ok", ok);
    if (msg) cJSON_AddStringToObject(root, "msg", msg);
    char *s = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    esp_err_t res = send_json_resp(req, s ? s : "{\"ok\":false}", 0);
    free(s);
    return res;
}

static esp_err_t handle_index(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    size_t len = (size_t)(index_html_end - index_html_start);
    return httpd_resp_send(req, (const char *)index_html_start, len);
}

static esp_err_t handle_status(httpd_req_t *req) {
    char wifi_json[768];
    wifi_mgr_get_status_json(wifi_json, sizeof(wifi_json));

    char tel_ip[32] = "";
    nx_telnet_get_ip(tel_ip, sizeof(tel_ip));

    uint8_t kpos = knob_8421_get_pos();
    const char *klabel = knob_8421_get_label(kpos);

    gps_state_t gst;
    gps_nmea_get_state(&gst);

    char resp[1280];
    snprintf(resp, sizeof(resp),
             "{\"wifi\":%s,\"telnet\":{\"connected\":%s,\"ip\":\"%s\"},"
             "\"power\":{\"uptime_sec\":%lu,\"sleep_sec\":%lu},"
             "\"knob\":{\"pos\":%u,\"label\":\"%s\",\"auto_apply\":%s},"
             "\"gps\":{\"fix\":%s,\"lat\":%.5f,\"lon\":%.5f,\"alt\":%d,\"sats\":%d,\"vis\":%d,"
             "\"gps_used\":%d,\"bd_used\":%d,\"gps_vis\":%d,\"bd_vis\":%d,\"rx\":%lu}}",
             wifi_json,
             nx_telnet_is_connected() ? "true" : "false",
             tel_ip,
             (unsigned long)power_get_uptime_sec(),
             (unsigned long)power_get_sleep_sec(),
             (unsigned)kpos,
             klabel,
             knob_8421_get_auto_apply() ? "true" : "false",
             gst.has_fix ? "true" : "false",
             gst.lat_deg, gst.lon_deg, gst.alt_m, gst.sats, gst.vis_sats,
             gst.gps_used, gst.bd_used, gst.gps_vis, gst.bd_vis,
             (unsigned long)gst.rx_sentences);
    return send_json_resp(req, resp, 0);
}

static esp_err_t handle_sleep(httpd_req_t *req) {
    send_ok_json(req, true, "ESP32 entering Light Sleep (turn 8421 dial to wake)");
    power_request_sleep();
    return ESP_OK;
}

static esp_err_t handle_wifi(httpd_req_t *req) {
    cJSON *json = NULL;
    if (read_req_json(req, &json) != ESP_OK) {
        return send_ok_json(req, false, "Invalid JSON");
    }
    const cJSON *ssid = cJSON_GetObjectItem(json, "ssid");
    const cJSON *pass = cJSON_GetObjectItem(json, "pass");
    const char *ssid_str = cJSON_IsString(ssid) ? ssid->valuestring : "";
    const char *pass_str = cJSON_IsString(pass) ? pass->valuestring : "";

    esp_err_t err = wifi_mgr_set_sta(ssid_str, pass_str);
    cJSON_Delete(json);
    return send_ok_json(req, err == ESP_OK, err == ESP_OK ? "Wi-Fi updating" : "Failed");
}

static esp_err_t handle_scan(httpd_req_t *req) {
    char buf[512];
    wifi_mgr_scan_telnet_hosts(buf, sizeof(buf));
    return send_json_resp(req, buf, 0);
}

static esp_err_t handle_connect(httpd_req_t *req) {
    cJSON *json = NULL;
    if (read_req_json(req, &json) != ESP_OK) {
        return send_ok_json(req, false, "Invalid JSON");
    }
    const cJSON *ip = cJSON_GetObjectItem(json, "ip");
    if (!cJSON_IsString(ip) || !ip->valuestring[0]) {
        cJSON_Delete(json);
        return send_ok_json(req, false, "Missing IP");
    }
    wifi_mgr_set_cam_ip(ip->valuestring);
    esp_err_t err = nx_telnet_connect(ip->valuestring);
    cJSON_Delete(json);
    return send_ok_json(req, err == ESP_OK,
                        err == ESP_OK ? "Connected" : "Telnet connect failed (check IP & autoexec.sh)");
}

static esp_err_t handle_disconnect(httpd_req_t *req) {
    nx_telnet_disconnect();
    return send_ok_json(req, true, "Disconnected");
}

typedef struct {
    const char *name;
    const char *cmd;
} key_map_t;

static const key_map_t KEY_MAP[] = {
    { "s1_push",    "st key push s1" },
    { "s1_release", "st key release s1" },
    { "s2_push",    "st key push s2" },
    { "s2_release", "st key release s2" },
    { "shutter",    "st key push s2;st key release s2;st key release s1" },
    { "shot",       "st key push s1;st key push s2;st key release s2;st key release s1" },
    { "rec",        "st key click rec" },
    { "menu",       "st key click menu" },
    { "fn",         "st key click fn" },
    { "pb",         "st key click pb" },
    { "ev",         "st key click ev" },
    { "del",        "st key click del" },
    { "end",        "st key click end" },
    { "ael",        "st key click ael" },
    { "ok",         "st key click ok" },
    { "up",         "st key click up" },
    { "down",       "st key click down" },
    { "left",       "st key click left" },
    { "right",      "st key click right" },
    { "jog_cw",     "st key jog cw" },
    { "jog_ccw",    "st key jog ccw" },
    { "back",       "st key touch click 40 40" },
};

static esp_err_t handle_key(httpd_req_t *req) {
    cJSON *json = NULL;
    if (read_req_json(req, &json) != ESP_OK) {
        return send_ok_json(req, false, "Invalid JSON");
    }
    const cJSON *key = cJSON_GetObjectItem(json, "key");
    const char *cmd = NULL;
    if (cJSON_IsString(key)) {
        for (size_t i = 0; i < sizeof(KEY_MAP) / sizeof(KEY_MAP[0]); i++) {
            if (strcmp(key->valuestring, KEY_MAP[i].name) == 0) {
                cmd = KEY_MAP[i].cmd;
                break;
            }
        }
    }
    cJSON_Delete(json);
    if (!cmd) return send_ok_json(req, false, "Unknown key");

    char out[256];
    esp_err_t err = nx_telnet_exec(cmd, out, sizeof(out), 1500);
    return send_ok_json(req, err == ESP_OK, err == ESP_OK ? "OK" : "Not connected");
}

static esp_err_t handle_mode(httpd_req_t *req) {
    static const char *MODES[] = {
        "lens", "magic", "wi-fi", "scene", "movie", "smart", "p", "a", "s", "m"
    };
    cJSON *json = NULL;
    if (read_req_json(req, &json) != ESP_OK) {
        return send_ok_json(req, false, "Invalid JSON");
    }
    const cJSON *mode = cJSON_GetObjectItem(json, "mode");
    const char *matched = NULL;
    if (cJSON_IsString(mode)) {
        for (size_t i = 0; i < sizeof(MODES) / sizeof(MODES[0]); i++) {
            if (strcmp(mode->valuestring, MODES[i]) == 0) {
                matched = MODES[i];
                break;
            }
        }
    }
    cJSON_Delete(json);
    if (!matched) return send_ok_json(req, false, "Invalid mode");

    char cmd[64];
    snprintf(cmd, sizeof(cmd), "st key mode %s;sleep 1", matched);
    char out[256];
    esp_err_t err = nx_telnet_exec(cmd, out, sizeof(out), 2000);
    return send_ok_json(req, err == ESP_OK, err == ESP_OK ? "Mode set" : "Failed");
}

static esp_err_t handle_touch(httpd_req_t *req) {
    cJSON *json = NULL;
    if (read_req_json(req, &json) != ESP_OK) {
        return send_ok_json(req, false, "Invalid JSON");
    }
    const cJSON *jx = cJSON_GetObjectItem(json, "x");
    const cJSON *jy = cJSON_GetObjectItem(json, "y");
    if (!cJSON_IsNumber(jx) || !cJSON_IsNumber(jy)) {
        cJSON_Delete(json);
        return send_ok_json(req, false, "Missing x/y");
    }
    int x = jx->valueint;
    int y = jy->valueint;
    cJSON_Delete(json);

    if (x < 0) x = 0;
    if (x > 800) x = 800;
    if (y < 0) y = 0;
    if (y > 480) y = 480;

    char cmd[64];
    snprintf(cmd, sizeof(cmd), "st key touch click %d %d", x, y);
    char out[256];
    esp_err_t err = nx_telnet_exec(cmd, out, sizeof(out), 1500);
    return send_ok_json(req, err == ESP_OK, err == ESP_OK ? "Touched" : "Failed");
}

static esp_err_t handle_params_get(httpd_req_t *req) {
    nx_params_t p = {0};
    esp_err_t err = nx_get_params(&p);
    cJSON *root = cJSON_CreateObject();
    cJSON_AddBoolToObject(root, "ok", err == ESP_OK && p.valid);
    cJSON_AddNumberToObject(root, "fn_val", p.fn_val);
    cJSON_AddNumberToObject(root, "shutter_val", p.shutter_val);
    cJSON_AddNumberToObject(root, "iso_idx", p.iso_idx);
    cJSON_AddNumberToObject(root, "ev_idx", p.ev_idx);
    char *s = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    esp_err_t res = send_json_resp(req, s ? s : "{\"ok\":false}", 0);
    free(s);
    return res;
}

static esp_err_t handle_params_post(httpd_req_t *req) {
    cJSON *json = NULL;
    if (read_req_json(req, &json) != ESP_OK) {
        return send_ok_json(req, false, "Invalid JSON");
    }
    int fn_val = cJSON_GetObjectItem(json, "fn_val") ? cJSON_GetObjectItem(json, "fn_val")->valueint : 41;
    int ss_val = cJSON_GetObjectItem(json, "shutter_val") ? cJSON_GetObjectItem(json, "shutter_val")->valueint : 96;
    int iso_idx = cJSON_GetObjectItem(json, "iso_idx") ? cJSON_GetObjectItem(json, "iso_idx")->valueint : 1;
    int ev_idx = cJSON_GetObjectItem(json, "ev_idx") ? cJSON_GetObjectItem(json, "ev_idx")->valueint : 9;
    cJSON_Delete(json);

    esp_err_t err = nx_set_params(fn_val, ss_val, iso_idx, ev_idx);
    return send_ok_json(req, err == ESP_OK, err == ESP_OK ? "Applied" : "Failed");
}

static esp_err_t proxy_camera_http(httpd_req_t *req, const char *path, const char *content_type) {
    char cam_ip[32] = "";
    nx_telnet_get_ip(cam_ip, sizeof(cam_ip));
    if (!cam_ip[0]) {
        wifi_mgr_get_cam_ip(cam_ip, sizeof(cam_ip));
    }
    if (!cam_ip[0]) {
        httpd_resp_send_404(req);
        return ESP_FAIL;
    }

    char url[192];
    snprintf(url, sizeof(url), "http://%s%s", cam_ip, path);

    esp_http_client_config_t cfg = {
        .url = url,
        .timeout_ms = 5000,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    esp_err_t err = esp_http_client_open(client, 0);
    if (err != ESP_OK) {
        esp_http_client_cleanup(client);
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Camera HTTP unreachable");
        return ESP_FAIL;
    }

    int content_len = esp_http_client_fetch_headers(client);
    int status = esp_http_client_get_status_code(client);
    if (status != 200) {
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        httpd_resp_send_404(req);
        return ESP_FAIL;
    }

    httpd_resp_set_type(req, content_type);
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    (void)content_len;

    char *buf = malloc(4096);
    if (!buf) {
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    int read_len;
    while ((read_len = esp_http_client_read(client, buf, 4096)) > 0) {
        if (httpd_resp_send_chunk(req, buf, read_len) != ESP_OK) {
            break;
        }
    }
    httpd_resp_send_chunk(req, NULL, 0);

    free(buf);
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return ESP_OK;
}

static esp_err_t handle_screenshot(httpd_req_t *req) {
    if (!nx_telnet_is_connected()) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Not connected");
        return ESP_FAIL;
    }
    if (nx_take_screenshot() != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Screenshot command failed");
        return ESP_FAIL;
    }
    return proxy_camera_http(req, "/screenshot.bmp", "image/bmp");
}

static esp_err_t handle_latest_photo(httpd_req_t *req) {
    char path[128] = {0};
    esp_err_t err = nx_get_latest_photo(path, sizeof(path));
    cJSON *root = cJSON_CreateObject();
    cJSON_AddBoolToObject(root, "ok", err == ESP_OK);
    cJSON_AddStringToObject(root, "path", path);
    char *s = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    esp_err_t res = send_json_resp(req, s ? s : "{\"ok\":false}", 0);
    free(s);
    return res;
}

static esp_err_t handle_photo(httpd_req_t *req) {
    char query[160] = {0};
    char path[128] = {0};
    if (httpd_req_get_url_query_str(req, query, sizeof(query)) != ESP_OK ||
        httpd_query_key_value(query, "path", path, sizeof(path)) != ESP_OK ||
        strncmp(path, "/DCIM/", 6) != 0) {
        httpd_resp_send_404(req);
        return ESP_FAIL;
    }
    return proxy_camera_http(req, path, "image/jpeg");
}

static esp_err_t handle_knob(httpd_req_t *req) {
    cJSON *json = NULL;
    if (read_req_json(req, &json) != ESP_OK) {
        return send_ok_json(req, false, "Invalid JSON");
    }
    const cJSON *auto_apply = cJSON_GetObjectItem(json, "auto_apply");
    if (cJSON_IsBool(auto_apply)) {
        knob_8421_set_auto_apply(cJSON_IsTrue(auto_apply));
    }
    const cJSON *apply_now = cJSON_GetObjectItem(json, "apply_now");
    esp_err_t err = ESP_OK;
    bool did_apply = false;
    if (cJSON_IsTrue(apply_now)) {
        did_apply = true;
        err = knob_8421_apply_now();
    }
    cJSON_Delete(json);
    if (did_apply) {
        return send_ok_json(req, err == ESP_OK, err == ESP_OK ? "Knob applied" : "Not connected");
    }
    return send_ok_json(req, true, "OK");
}

static esp_err_t handle_cmd(httpd_req_t *req) {
    cJSON *json = NULL;
    if (read_req_json(req, &json) != ESP_OK) {
        return send_ok_json(req, false, "Invalid JSON");
    }
    const cJSON *cmd = cJSON_GetObjectItem(json, "cmd");
    if (!cJSON_IsString(cmd) || !cmd->valuestring[0]) {
        cJSON_Delete(json);
        return send_ok_json(req, false, "Missing cmd");
    }

    char out[1024] = {0};
    esp_err_t err = nx_telnet_exec(cmd->valuestring, out, sizeof(out), 2500);
    cJSON_Delete(json);

    cJSON *root = cJSON_CreateObject();
    cJSON_AddBoolToObject(root, "ok", err == ESP_OK);
    cJSON_AddStringToObject(root, "out", out);
    char *s = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    esp_err_t res = send_json_resp(req, s ? s : "{\"ok\":false}", 0);
    free(s);
    return res;
}

esp_err_t web_server_start(void) {
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 20;
    config.stack_size = 8192;

    httpd_handle_t server = NULL;
    esp_err_t err = httpd_start(&server, &config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start HTTP server: %s", esp_err_to_name(err));
        return err;
    }

    const httpd_uri_t uris[] = {
        { .uri = "/",                 .method = HTTP_GET,  .handler = handle_index },
        { .uri = "/api/status",       .method = HTTP_GET,  .handler = handle_status },
        { .uri = "/api/wifi",         .method = HTTP_POST, .handler = handle_wifi },
        { .uri = "/api/scan",         .method = HTTP_GET,  .handler = handle_scan },
        { .uri = "/api/connect",      .method = HTTP_POST, .handler = handle_connect },
        { .uri = "/api/disconnect",   .method = HTTP_POST, .handler = handle_disconnect },
        { .uri = "/api/key",          .method = HTTP_POST, .handler = handle_key },
        { .uri = "/api/mode",         .method = HTTP_POST, .handler = handle_mode },
        { .uri = "/api/touch",        .method = HTTP_POST, .handler = handle_touch },
        { .uri = "/api/params",       .method = HTTP_GET,  .handler = handle_params_get },
        { .uri = "/api/params",       .method = HTTP_POST, .handler = handle_params_post },
        { .uri = "/api/screenshot.bmp", .method = HTTP_GET, .handler = handle_screenshot },
        { .uri = "/api/latest_photo", .method = HTTP_GET,  .handler = handle_latest_photo },
        { .uri = "/api/photo",        .method = HTTP_GET,  .handler = handle_photo },
        { .uri = "/api/knob",         .method = HTTP_POST, .handler = handle_knob },
        { .uri = "/api/cmd",          .method = HTTP_POST, .handler = handle_cmd },
        { .uri = "/api/sleep",        .method = HTTP_POST, .handler = handle_sleep },
    };

    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        httpd_register_uri_handler(server, &uris[i]);
    }

    ESP_LOGI(TAG, "Web server started on port %d", config.server_port);
    return ESP_OK;
}
