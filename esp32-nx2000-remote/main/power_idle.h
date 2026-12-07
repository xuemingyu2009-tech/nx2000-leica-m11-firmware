#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Manual Light Sleep triggered from NX2000 Wi-Fi page (/tmp/m11_esp_cmd) or Web UI (/api/sleep)
// (30-second automatic idle sleep disabled per user request; turn 8421 dial to wake instantly)
void power_request_sleep(void);
bool power_sleep_requested(void);
bool power_is_sleeping(void);
void power_set_sleeping(bool sleeping);
uint32_t power_get_uptime_sec(void);
uint32_t power_get_sleep_sec(void);

#ifdef __cplusplus
}
#endif
