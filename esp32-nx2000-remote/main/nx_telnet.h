#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int fn_val;
    int shutter_val;
    int iso_idx;
    int ev_idx;
    bool valid;
} nx_params_t;

esp_err_t nx_telnet_init(void);
esp_err_t nx_telnet_connect(const char *ip);
void nx_telnet_disconnect(void);
bool nx_telnet_is_connected(void);
void nx_telnet_get_ip(char *ip, size_t ip_len);

/**
 * Execute a shell command over Telnet and capture output.
 */
esp_err_t nx_telnet_exec(const char *cmd, char *out, size_t out_len, int timeout_ms);

/**
 * Read current aperture/shutter/ISO/EV via prefman get.
 */
esp_err_t nx_get_params(nx_params_t *params);

/**
 * Set aperture/shutter/ISO/EV via prefman set and toggle smart->m to apply.
 */
esp_err_t nx_set_program_mode(void);
esp_err_t nx_set_shutter(int shutter_val);

esp_err_t nx_set_params(int fn_val, int shutter_val, int iso_idx, int ev_idx);

/**
 * Trigger camera screenshot to /mnt/mmc/screenshot.bmp.
 */
esp_err_t nx_take_screenshot(void);

/**
 * Query latest photo path under /DCIM/100PHOTO/.
 */
esp_err_t nx_get_latest_photo(char *path_out, size_t path_len);

#ifdef __cplusplus
}
#endif
