#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

typedef struct {
    uint32_t on_ms;
    uint32_t off_ms;
    uint32_t attack_ms;
    uint32_t release_ms;
} volume_envelope_t;

esp_err_t volume_init(void);
esp_err_t volume_set(uint8_t percent);
esp_err_t volume_get(uint8_t *percent);
esp_err_t volume_set_muted(bool muted);
esp_err_t volume_get_muted(bool *muted);
esp_err_t volume_set_envelope(const volume_envelope_t *envelope);
esp_err_t volume_get_envelope(volume_envelope_t *envelope);
