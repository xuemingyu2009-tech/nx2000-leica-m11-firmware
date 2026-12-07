#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

// DFRobot 8421 BCD Rotary Switch -> ESP32-S3 GPIOs
#define KNOB_PIN_1  1   // Bit 0 (1)
#define KNOB_PIN_2  2   // Bit 1 (2)
#define KNOB_PIN_4  3   // Bit 2 (4)
#define KNOB_PIN_8  4   // Bit 3 (8)

esp_err_t knob_8421_init(void);
void knob_8421_rearm_edge_intr(void);
void knob_8421_notify_event(void);

uint8_t knob_8421_get_pos(void);
const char *knob_8421_get_label(uint8_t pos);

void knob_8421_set_auto_apply(bool enable);
bool knob_8421_get_auto_apply(void);

/**
 * Force-apply the current knob position to the NX2000 over Telnet.
 */
esp_err_t knob_8421_apply_now(void);

#ifdef __cplusplus
}
#endif
