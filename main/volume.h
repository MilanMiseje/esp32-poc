#pragma once

#include <stdint.h>

#include "esp_err.h"

esp_err_t volume_init(void);
esp_err_t volume_set(uint8_t percent);
esp_err_t volume_get(uint8_t *percent);
