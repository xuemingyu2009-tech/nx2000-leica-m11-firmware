#include "nx_telnet.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <errno.h>
#include <unistd.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"

static const char *TAG = "nx_telnet";

#define TELNET_PORT 23
#define TELNET_RECV_SIZE 512
#define IAC   255
#define DONT  254
#define DO    253
#define WONT  252
#define WILL  251
#define SB    250
#define SE    240

static SemaphoreHandle_t s_lock = NULL;
static int s_sock = -1;
static char s_cam_ip[32] = "";

esp_err_t nx_telnet_init(void) {
    if (!s_lock) {
        s_lock = xSemaphoreCreateMutex();
    }
    return s_lock ? ESP_OK : ESP_ERR_NO_MEM;
}

static void close_socket_locked(void) {
    if (s_sock >= 0) {
        close(s_sock);
        s_sock = -1;
    }
}

static int recv_clean(int sock, char *out, size_t max_len, int timeout_ms) {
    fd_set rfds;
    FD_ZERO(&rfds);
    FD_SET(sock, &rfds);
    struct timeval tv = {
        .tv_sec = timeout_ms / 1000,
        .tv_usec = (timeout_ms % 1000) * 1000,
    };
    int sel = select(sock + 1, &rfds, NULL, NULL, &tv);
    if (sel <= 0) {
        return sel == 0 ? 0 : -1;
    }

    uint8_t raw[TELNET_RECV_SIZE];
    int r = recv(sock, raw, sizeof(raw), 0);
    if (r <= 0) {
        return -1;
    }

    size_t out_i = 0;
    for (int i = 0; i < r; i++) {
        if (raw[i] == IAC && i + 1 < r) {
            uint8_t cmd = raw[i + 1];
            if (cmd == IAC) {
                if (out && out_i < max_len - 1) out[out_i++] = (char)IAC;
                i += 1;
            } else if ((cmd == DO || cmd == DONT || cmd == WILL || cmd == WONT) && i + 2 < r) {
                uint8_t opt = raw[i + 2];
                if (cmd == DO) {
                    uint8_t reply[3] = { IAC, WONT, opt };
                    send(sock, reply, 3, 0);
                } else if (cmd == WILL) {
                    uint8_t reply[3] = { IAC, DONT, opt };
                    send(sock, reply, 3, 0);
                }
                i += 2;
            } else if (cmd == SB) {
                while (i < r && raw[i] != SE) i++;
            } else {
                i += 1;
            }
        } else {
            if (out && out_i < max_len - 1) {
                out[out_i++] = (char)raw[i];
            }
        }
    }
    if (out && max_len > 0) {
        out[out_i] = '\0';
    }
    return (int)out_i;
}

static void drain_socket_locked(int sock) {
    char tmp[TELNET_RECV_SIZE + 1];
    for (int i = 0; i < 8; i++) {
        int n = recv_clean(sock, tmp, sizeof(tmp), 20);
        if (n <= 0) break;
    }
}

esp_err_t nx_telnet_connect(const char *ip) {
    if (!ip || !ip[0]) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(s_lock, portMAX_DELAY);

    close_socket_locked();
    strncpy(s_cam_ip, ip, sizeof(s_cam_ip) - 1);
    s_cam_ip[sizeof(s_cam_ip) - 1] = '\0';

    int sock = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
    if (sock < 0) {
        xSemaphoreGive(s_lock);
        return ESP_FAIL;
    }

    int flags = fcntl(sock, F_GETFL, 0);
    fcntl(sock, F_SETFL, flags | O_NONBLOCK);

    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(TELNET_PORT),
    };
    if (inet_aton(ip, &addr.sin_addr) == 0) {
        close(sock);
        xSemaphoreGive(s_lock);
        return ESP_ERR_INVALID_ARG;
    }

    int res = connect(sock, (struct sockaddr *)&addr, sizeof(addr));
    if (res < 0) {
        if (errno != EINPROGRESS) {
            close(sock);
            xSemaphoreGive(s_lock);
            return ESP_FAIL;
        }
        fd_set wfds;
        FD_ZERO(&wfds);
        FD_SET(sock, &wfds);
        struct timeval tv = { .tv_sec = 2, .tv_usec = 0 };
        if (select(sock + 1, NULL, &wfds, NULL, &tv) <= 0) {
            close(sock);
            xSemaphoreGive(s_lock);
            return ESP_ERR_TIMEOUT;
        }
        int err = 0;
        socklen_t len = sizeof(err);
        getsockopt(sock, SOL_SOCKET, SO_ERROR, &err, &len);
        if (err != 0) {
            close(sock);
            xSemaphoreGive(s_lock);
            return ESP_FAIL;
        }
    }

    fcntl(sock, F_SETFL, flags); // back to blocking for send
    s_sock = sock;

    // Drain initial banner / prompt
    char banner[TELNET_RECV_SIZE + 1];
    recv_clean(s_sock, banner, sizeof(banner), 300);
    drain_socket_locked(s_sock);

    ESP_LOGI(TAG, "Connected to NX2000 Telnet at %s:%d", s_cam_ip, TELNET_PORT);
    xSemaphoreGive(s_lock);
    return ESP_OK;
}

void nx_telnet_disconnect(void) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    close_socket_locked();
    xSemaphoreGive(s_lock);
}

bool nx_telnet_is_connected(void) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool ok = (s_sock >= 0);
    xSemaphoreGive(s_lock);
    return ok;
}

void nx_telnet_get_ip(char *ip, size_t ip_len) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (ip && ip_len > 0) {
        strncpy(ip, s_cam_ip, ip_len - 1);
        ip[ip_len - 1] = '\0';
    }
    xSemaphoreGive(s_lock);
}

esp_err_t nx_telnet_exec(const char *cmd, char *out, size_t out_len, int timeout_ms) {
    if (!cmd) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(s_lock, portMAX_DELAY);

    if (s_sock < 0) {
        xSemaphoreGive(s_lock);
        return ESP_ERR_INVALID_STATE;
    }

    drain_socket_locked(s_sock);

    size_t cmd_len = strlen(cmd);
    if (send(s_sock, cmd, cmd_len, 0) < 0 || send(s_sock, "\n", 1, 0) < 0) {
        close_socket_locked();
        xSemaphoreGive(s_lock);
        return ESP_FAIL;
    }

    if (out && out_len > 0) out[0] = '\0';
    size_t total = 0;
    int elapsed = 0;
    const int step_ms = 50;
    const int idle_ms = strstr(cmd, "sleep 1") ? 1500 : 250;

    while (elapsed < timeout_ms) {
        char chunk[TELNET_RECV_SIZE + 1];
        int n = recv_clean(s_sock, chunk, sizeof(chunk), step_ms);
        if (n < 0) {
            close_socket_locked();
            xSemaphoreGive(s_lock);
            return ESP_FAIL;
        }
        if (n > 0) {
            if (out && out_len > 1 && total < out_len - 1) {
                size_t copy_n = (size_t)n;
                if (total + copy_n >= out_len) copy_n = out_len - 1 - total;
                memcpy(out + total, chunk, copy_n);
                total += copy_n;
                out[total] = '\0';
            }
            // Check for shell prompt
            if (out && (strstr(out, "nx2000:/#") != NULL || strstr(out, ":/# ") != NULL)) {
                break;
            }
            elapsed = 0; // reset idle wait while data is flowing
        } else {
            elapsed += step_ms;
            if (total > 0 && elapsed >= idle_ms) {
                // Got output and 250ms idle
                break;
            }
        }
    }

    xSemaphoreGive(s_lock);
    return ESP_OK;
}

esp_err_t nx_get_params(nx_params_t *params) {
    if (!params) return ESP_ERR_INVALID_ARG;
    memset(params, 0, sizeof(*params));

    char buf[512] = {0};
    const char *cmd =
        "prefman get 1 8 l;prefman get 1 16 l;prefman get 1 100 l;prefman get 1 24 l";
    esp_err_t err = nx_telnet_exec(cmd, buf, sizeof(buf), 1500);
    if (err != ESP_OK) return err;

    // Parse 4 integers from lines containing numbers (prefman prints e.g. "41" or "value = 41")
    int vals[4] = {0};
    int count = 0;
    char *p = buf;
    while (*p && count < 4) {
        if ((*p == '-' && p[1] >= '0' && p[1] <= '9') || (*p >= '0' && *p <= '9')) {
            // Skip echo of the command line itself if present
            char *line_start = p;
            while (line_start > buf && line_start[-1] != '\n') line_start--;
            if (strstr(line_start, "prefman get") == NULL) {
                vals[count++] = (int)strtol(p, &p, 10);
                continue;
            } else {
                while (*p && *p != '\n') p++;
                continue;
            }
        }
        p++;
    }

    if (count >= 4) {
        params->fn_val = vals[0];
        params->shutter_val = vals[1];
        params->iso_idx = vals[2];
        params->ev_idx = vals[3];
        params->valid = true;
    }
    return ESP_OK;
}

esp_err_t nx_set_program_mode(void) {
    char out[768] = {0};
    const char *cmd =
        "st key mode p; sleep 1; "
        "offset=$(prefman info 1 | awk '/[[:space:]]APPPREF_MODE_SELECT_EXPERT[[:space:]]*$/ {print $1; exit}'); "
        "echo NX_MODE; [ -n \"$offset\" ] && prefman get 1 \"$offset\" l";
    esp_err_t result = nx_telnet_exec(cmd, out, sizeof(out), 3000);
    if (result != ESP_OK) return result;

    const char *line = strstr(out, "\nNX_MODE");
    const char *value = line ? strstr(line, "value = ") : NULL;
    if (!value) return ESP_ERR_INVALID_RESPONSE;
    char *end;
    long mode = strtol(value + 8, &end, 10);
    if (end == value + 8 || (mode != 0 && mode != 6)) {
        ESP_LOGW(TAG, "P mode not confirmed (Expert mode readback %ld)", mode);
        return ESP_ERR_INVALID_STATE;
    }
    return ESP_OK;
}

esp_err_t nx_set_shutter(int shutter_val) {
    char cmd[480];
    char out[1280] = {0};
    int is_bulb = (shutter_val == -96);
    if (is_bulb) {
        /* NX2000 hardware only holds Bulb (-96) in M mode; write after S transition. */
        snprintf(cmd, sizeof(cmd),
                 "st key mode s; sleep 1; prefman set 1 16 l %d; "
                 "st key mode m; echo NX_SHUTTER; prefman get 1 16 l; sleep 1; "
                 "mode_offset=$(prefman info 1 | awk '/[[:space:]]APPPREF_MODE_SELECT_EXPERT[[:space:]]*$/ {print $1; exit}'); "
                 "echo NX_MODE:$mode_offset; [ -n \"$mode_offset\" ] && prefman get 1 \"$mode_offset\" l",
                 shutter_val);
    } else {
        /* Keep camera in S (Shutter Priority) mode for all normal shutter speeds (2s .. 1/4000)!
         * Transition p -> s forces di-camera-app to reload prefman 0x10 into DRIMe4 while landing cleanly in S mode. */
        snprintf(cmd, sizeof(cmd),
                 "prefman set 1 16 l %d; st key mode p; sleep 1; "
                 "st key mode s; echo NX_SHUTTER; prefman get 1 16 l; sleep 1; "
                 "mode_offset=$(prefman info 1 | awk '/[[:space:]]APPPREF_MODE_SELECT_EXPERT[[:space:]]*$/ {print $1; exit}'); "
                 "echo NX_MODE:$mode_offset; [ -n \"$mode_offset\" ] && prefman get 1 \"$mode_offset\" l",
                 shutter_val);
    }
    esp_err_t result = nx_telnet_exec(cmd, out, sizeof(out), 4500);
    if (result != ESP_OK) return result;

    const char *shutter_line = strstr(out, "\nNX_SHUTTER");
    const char *mode_line = strstr(out, "\nNX_MODE");
    if (!shutter_line || !mode_line) return ESP_ERR_INVALID_RESPONSE;
    const char *shutter_value = strstr(shutter_line, "value = ");
    const char *mode_value = strstr(mode_line, "value = ");
    if (!mode_value) ESP_LOGW(TAG, "Expert mode field unavailable");
    if (!shutter_value || shutter_value >= mode_line || !mode_value) return ESP_ERR_INVALID_RESPONSE;

    char *end;
    long actual = strtol(shutter_value + 8, &end, 10);
    if (end == shutter_value + 8 || actual != shutter_val) return ESP_ERR_INVALID_RESPONSE;
    long mode = strtol(mode_value + 8, &end, 10);
    if (is_bulb) {
        if (end == mode_value + 8 || (mode != 3 && mode != 9)) {
            ESP_LOGW(TAG, "M mode (Bulb) not confirmed (Expert mode readback %ld)", mode);
            return ESP_ERR_INVALID_STATE;
        }
    } else {
        if (end == mode_value + 8 || (mode != 2 && mode != 8)) {
            ESP_LOGW(TAG, "S mode not confirmed (Expert mode readback %ld)", mode);
            return ESP_ERR_INVALID_STATE;
        }
    }
    return ESP_OK;
}

esp_err_t nx_set_params(int fn_val, int shutter_val, int iso_idx, int ev_idx) {
    char cmd[320];
    snprintf(cmd, sizeof(cmd),
        "prefman set 1 8 l %d;prefman set 1 16 l %d;prefman set 1 100 l %d;prefman set 1 24 l %d;st key mode smart;sleep 1;st key mode m",
        fn_val, shutter_val, iso_idx, ev_idx);
    char out[256];
    return nx_telnet_exec(cmd, out, sizeof(out), 2500);
}

esp_err_t nx_take_screenshot(void) {
    char out[256];
    return nx_telnet_exec("screenshot bmp /mnt/mmc/screenshot.bmp", out, sizeof(out), 2500);
}

esp_err_t nx_get_latest_photo(char *path_out, size_t path_len) {
    if (!path_out || path_len == 0) return ESP_ERR_INVALID_ARG;
    path_out[0] = '\0';

    char out[512] = {0};
    const char *cmd = "FILENAME=$(ls -t /mnt/mmc/DCIM/100PHOTO | head -1); echo \"FILENAME=/DCIM/100PHOTO/$FILENAME\"";
    esp_err_t err = nx_telnet_exec(cmd, out, sizeof(out), 2000);
    if (err != ESP_OK) return err;

    char *tag = strstr(out, "FILENAME=/DCIM/");
    if (!tag) return ESP_ERR_NOT_FOUND;
    tag += strlen("FILENAME=");
    char *end = tag;
    while (*end && *end != '\r' && *end != '\n' && *end != ' ') end++;
    size_t len = (size_t)(end - tag);
    if (len >= path_len) len = path_len - 1;
    memcpy(path_out, tag, len);
    path_out[len] = '\0';
    return ESP_OK;
}
