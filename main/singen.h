#pragma once

#include <stdint.h>

#include "esp_err.h"

#define SINGEN_MIN_FREQUENCY_HZ 16000U
#define SINGEN_MAX_FREQUENCY_HZ 20000U

esp_err_t singen_init(void);
esp_err_t singen_set_frequency(uint32_t frequency_hz);
esp_err_t singen_get_frequency(uint32_t *frequency_hz);
