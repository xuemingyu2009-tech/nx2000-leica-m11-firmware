#include "knob_8421.h"
#include "nx_telnet.h"
#include "power_idle.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_log.h"

static const char *TAG = "knob_8421";
static SemaphoreHandle_t s_knob_sem = NULL;

static void IRAM_ATTR knob_gpio_isr(void *arg) {
    (void)arg;
    BaseType_t hpw = pdFALSE;
    if (s_knob_sem) {
        xSemaphoreGiveFromISR(s_knob_sem, &hpw);
        if (hpw == pdTRUE) portYIELD_FROM_ISR();
    }
}

typedef struct {
    const char *label;
    bool is_auto;
    int shutter_val; // NX2000 prefman SHUTTER_VALUE (0x10)
} knob_shutter_entry_t;

// Physical positions 0–F. Position 0 selects Program mode.
static const knob_shutter_entry_t KNOB_TABLE[16] = {
    [0x0] = { "A (P)",    true,    0 },
    [0x1] = { "B (Bulb)", false, -96 },
    [0x2] = { "2 s",      false, -16 },
    [0x3] = { "1 s",      false,   0 },
    [0x4] = { "1/2 s",    false,  16 },
    [0x5] = { "1/4 s",    false,  32 },
    [0x6] = { "1/8 s",    false,  48 },
    [0x7] = { "1/15 s",   false,  64 },
    [0x8] = { "1/30 s",   false,  80 },
    [0x9] = { "1/60 s",   false,  96 },
    [0xA] = { "1/125 s",  false, 112 },
    [0xB] = { "1/250 s",  false, 128 },
    [0xC] = { "1/500 s",  false, 144 },
    [0xD] = { "1/1000 s", false, 160 },
    [0xE] = { "1/2000 s", false, 176 },
    [0xF] = { "1/4000 s", false, 192 },
};

static volatile uint8_t s_cur_pos = 0;
static volatile bool s_auto_apply = true;
static uint8_t read_raw_bcd(void) {
    uint8_t b1 = gpio_get_level(KNOB_PIN_1) ? 1 : 0;
    uint8_t b2 = gpio_get_level(KNOB_PIN_2) ? 1 : 0;
    uint8_t b4 = gpio_get_level(KNOB_PIN_4) ? 1 : 0;
    uint8_t b8 = gpio_get_level(KNOB_PIN_8) ? 1 : 0;
    return (uint8_t)((b8 << 3) | (b4 << 2) | (b2 << 1) | b1);
}

static esp_err_t apply_pos_to_camera(uint8_t pos) {
    const knob_shutter_entry_t *entry = &KNOB_TABLE[pos & 0x0F];
    esp_err_t result = entry->is_auto ? nx_set_program_mode() : nx_set_shutter(entry->shutter_val);
    if (result == ESP_OK) {
        ESP_LOGI(TAG, "Knob %X (%s): %s confirmed", pos, entry->label,
                 entry->is_auto ? "P mode" : "shutter");
    } else {
        ESP_LOGW(TAG, "Knob %X (%s): %s", pos, entry->label, esp_err_to_name(result));
    }
    return result;
}

static void knob_task(void *arg) {
    (void)arg;
    uint8_t settled_pos = read_raw_bcd();
    uint8_t applied_pos = UINT8_MAX;
    bool attempted = false;
    TickType_t last_change_tick = xTaskGetTickCount();

    s_cur_pos = settled_pos;
    ESP_LOGI(TAG, "Initial 8421 knob pos (ISR-driven): %X (%s)", s_cur_pos, KNOB_TABLE[s_cur_pos].label);

    while (1) {
        if (power_is_sleeping()) {
            xSemaphoreTake(s_knob_sem, pdMS_TO_TICKS(500));
            continue;
        }

        if (!nx_telnet_is_connected()) {
            applied_pos = UINT8_MAX;
            attempted = false;
        }

        bool pending_apply = (s_auto_apply && !attempted && nx_telnet_is_connected() && settled_pos != applied_pos);
        TickType_t wait_ticks = pending_apply ? pdMS_TO_TICKS(60) : pdMS_TO_TICKS(2000);

        /* Sleep with 0 CPU wakeups until dial edge interrupt (or 60ms settle timer when apply pending) */
        if (xSemaphoreTake(s_knob_sem, wait_ticks) == pdTRUE) {
            /* Debounce mechanical contacts until stable for 2 x 30ms = 60ms */
            uint8_t prev = read_raw_bcd();
            int stable = 0;
            for (int iter = 0; iter < 15 && stable < 2; iter++) {
                vTaskDelay(pdMS_TO_TICKS(30));
                uint8_t cur = read_raw_bcd();
                if (cur == prev) stable++;
                else { prev = cur; stable = 0; }
            }
            if (prev != settled_pos) {
                settled_pos = prev;
                s_cur_pos = settled_pos;
                last_change_tick = xTaskGetTickCount();
                attempted = false;
                ESP_LOGI(TAG, "Knob changed -> %X (%s)", settled_pos, KNOB_TABLE[settled_pos].label);
            }
        }

        if (power_is_sleeping()) continue;
        if (s_auto_apply && !attempted && nx_telnet_is_connected() && settled_pos != applied_pos &&
            (xTaskGetTickCount() - last_change_tick) >= pdMS_TO_TICKS(150)) {
            attempted = true;
            if (apply_pos_to_camera(settled_pos) == ESP_OK) applied_pos = settled_pos;
        }
    }
}

void knob_8421_rearm_edge_intr(void) {
    const int kpins[4] = { KNOB_PIN_1, KNOB_PIN_2, KNOB_PIN_4, KNOB_PIN_8 };
    for (int i = 0; i < 4; i++) {
        gpio_set_intr_type(kpins[i], GPIO_INTR_ANYEDGE);
        gpio_intr_enable(kpins[i]);
    }
    if (s_knob_sem) xSemaphoreGive(s_knob_sem);
}

void knob_8421_notify_event(void) {
    if (s_knob_sem) xSemaphoreGive(s_knob_sem);
}

esp_err_t knob_8421_init(void) {
    s_knob_sem = xSemaphoreCreateBinary();
    if (!s_knob_sem) return ESP_ERR_NO_MEM;

    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << KNOB_PIN_1) | (1ULL << KNOB_PIN_2) |
                        (1ULL << KNOB_PIN_4) | (1ULL << KNOB_PIN_8),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .intr_type = GPIO_INTR_ANYEDGE,
    };
    esp_err_t err = gpio_config(&io_conf);
    if (err != ESP_OK) return err;

    esp_err_t isr_err = gpio_install_isr_service(0);
    if (isr_err != ESP_OK && isr_err != ESP_ERR_INVALID_STATE) return isr_err;

    /* Preserve pull-downs during ESP32-S3 Light Sleep so BCD dial pins never float/false-wake */
    const int kpins[4] = { KNOB_PIN_1, KNOB_PIN_2, KNOB_PIN_4, KNOB_PIN_8 };
    for (int i = 0; i < 4; i++) {
        gpio_sleep_set_direction(kpins[i], GPIO_MODE_INPUT);
        gpio_sleep_set_pull_mode(kpins[i], GPIO_PULLDOWN_ONLY);
        gpio_isr_handler_add(kpins[i], knob_gpio_isr, NULL);
    }

    BaseType_t ok = xTaskCreate(knob_task, "knob_8421", 8192, NULL, 5, NULL);
    return ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}

uint8_t knob_8421_get_pos(void) {
    return s_cur_pos & 0x0F;
}

const char *knob_8421_get_label(uint8_t pos) {
    return KNOB_TABLE[pos & 0x0F].label;
}

void knob_8421_set_auto_apply(bool enable) {
    s_auto_apply = enable;
}

bool knob_8421_get_auto_apply(void) {
    return s_auto_apply;
}

esp_err_t knob_8421_apply_now(void) {
    return apply_pos_to_camera(s_cur_pos);
}
