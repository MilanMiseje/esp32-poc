#pragma once

#include <stdint.h>

#include "esp_err.h"

#define SETTINGS_ENVELOPE_MAX_ON_MS 5000U
#define SETTINGS_ENVELOPE_MIN_OFF_MS 1000U
#define SETTINGS_ENVELOPE_MAX_OFF_MS 60000U

typedef struct {
    uint32_t frequency_hz;
    uint32_t led_brightness_percent;
    uint32_t volume_percent;
    uint32_t on_ms;
    uint32_t off_ms;
    uint32_t attack_ms;
    uint32_t release_ms;
} settings_config_t;

esp_err_t settings_init(void);
esp_err_t settings_get(settings_config_t *settings);
esp_err_t settings_save(const settings_config_t *settings);
