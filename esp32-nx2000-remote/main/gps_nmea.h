#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

// ATGM336H GPS + BeiDou dual-mode module: module TX -> ESP32 GPIO 12 (RX), module RX -> ESP32 GPIO 11 (TX)
#define GPS_UART_NUM      UART_NUM_1
#define GPS_UART_RX_PIN   12
#define GPS_UART_TX_PIN   11
#define GPS_UART_BAUD     9600

typedef struct {
    bool     has_fix;       // Valid GPS/BeiDou fix
    int      sats;          // Total satellites used in fix ($GNGGA)
    int      vis_sats;      // Total visible satellites ($GPGSV + $BDGSV)
    int      gps_used;      // GPS satellites used in fix ($GPGSA)
    int      bd_used;       // BeiDou satellites used in fix ($BDGSA)
    int      gps_sig;       // GPS satellites with real SNR > 0 ($GPGSV)
    int      bd_sig;        // BeiDou satellites with real SNR > 0 ($BDGSV)
    int      gps_vis;       // GPS satellites above horizon in almanac ($GPGSV)
    int      bd_vis;        // BeiDou satellites above horizon in almanac ($BDGSV)
    double   lat_deg;       // Signed decimal degrees (+N / -S)
    double   lon_deg;       // Signed decimal degrees (+E / -W)
    int      alt_m;         // Altitude in meters
    char     utc_time[12];  // "HH:MM:SS"
    char     utc_date[12];  // "YYYY-MM-DD"
    uint32_t rx_sentences;  // Total NMEA sentences received
    int64_t  last_rx_ms;    // esp_timer_get_time()/1000 of last valid NMEA line
} gps_state_t;

esp_err_t gps_nmea_init(void);
void      gps_nmea_get_state(gps_state_t *out);
bool      gps_nmea_is_duty_sleeping(void);
void      gps_nmea_notify_nx_sleep(void);
void      gps_nmea_trigger_search(void);
void      gps_nmea_sleep(void);
void      gps_nmea_wake(void);

#ifdef __cplusplus
}
#endif
