#include "singen.h"

#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "settings.h"

#define AD9850_RESET GPIO_NUM_32
#define AD9850_DATA GPIO_NUM_33
#define AD9850_FQ_UD GPIO_NUM_25
#define AD9850_W_CLK GPIO_NUM_26

#define AD9850_REFERENCE_CLOCK_HZ 125000000ULL
#define AD9850_PULSE_US 2

static SemaphoreHandle_t ad9850_mutex;
static uint32_t current_frequency_hz;

static esp_err_t pulse(gpio_num_t pin)
{
    esp_err_t err = gpio_set_level(pin, 1);
    if (err != ESP_OK) {
        return err;
    }
    esp_rom_delay_us(AD9850_PULSE_US);
    err = gpio_set_level(pin, 0);
    esp_rom_delay_us(AD9850_PULSE_US);
    return err;
}

static esp_err_t write_frequency(uint32_t frequency_hz)
{
    const uint64_t scaled = (uint64_t)frequency_hz << 32;
    const uint32_t tuning_word =
        (uint32_t)((scaled + AD9850_REFERENCE_CLOCK_HZ / 2) / AD9850_REFERENCE_CLOCK_HZ);

    for (unsigned bit = 0; bit < 40; bit++) {
        const uint32_t value = bit < 32 ? (tuning_word >> bit) & 1U : 0U;
        esp_err_t err = gpio_set_level(AD9850_DATA, value);
        if (err != ESP_OK) {
            return err;
        }
        esp_rom_delay_us(AD9850_PULSE_US);
        err = pulse(AD9850_W_CLK);
        if (err != ESP_OK) {
            return err;
        }
    }
    return pulse(AD9850_FQ_UD);
}

esp_err_t singen_init(void)
{
    ad9850_mutex = xSemaphoreCreateMutex();
    if (ad9850_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }

    const gpio_config_t config = {
        .pin_bit_mask = (1ULL << AD9850_RESET) | (1ULL << AD9850_DATA) |
                        (1ULL << AD9850_FQ_UD) | (1ULL << AD9850_W_CLK),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&config);
    if (err != ESP_OK) {
        return err;
    }

    const gpio_num_t pins[] = {AD9850_RESET, AD9850_DATA, AD9850_FQ_UD, AD9850_W_CLK};
    for (unsigned i = 0; i < sizeof(pins) / sizeof(pins[0]); i++) {
        err = gpio_set_level(pins[i], 0);
        if (err != ESP_OK) {
            return err;
        }
    }

    err = pulse(AD9850_RESET);
    if (err == ESP_OK) {
        err = pulse(AD9850_W_CLK);
    }
    if (err == ESP_OK) {
        err = pulse(AD9850_FQ_UD);
    }
    if (err == ESP_OK) {
        settings_config_t settings;
        err = settings_get(&settings);
        if (err == ESP_OK) {
            err = singen_set_frequency(settings.frequency_hz);
        }
    }
    return err;
}

esp_err_t singen_set_frequency(uint32_t frequency_hz)
{
    if (frequency_hz < SINGEN_MIN_FREQUENCY_HZ ||
        frequency_hz > SINGEN_MAX_FREQUENCY_HZ) {
        return ESP_ERR_INVALID_ARG;
    }
    if (ad9850_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(ad9850_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    esp_err_t err = write_frequency(frequency_hz);
    if (err == ESP_OK) {
        current_frequency_hz = frequency_hz;
    }
    xSemaphoreGive(ad9850_mutex);
    return err;
}

esp_err_t singen_get_frequency(uint32_t *frequency_hz)
{
    if (frequency_hz == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (ad9850_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(ad9850_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    *frequency_hz = current_frequency_hz;
    xSemaphoreGive(ad9850_mutex);
    return ESP_OK;
}

