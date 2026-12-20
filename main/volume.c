#include "volume.h"

#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define X9C_CS GPIO_NUM_17
#define X9C_INC GPIO_NUM_16
#define X9C_UP_DOWN GPIO_NUM_4
#define X9C_MAX_POSITION 99U
#define X9C_PULSE_US 5

#define VOLUME_INITIAL_PERCENT 0U
#define VOLUME_TRANSITION_MS 400U
#define VOLUME_MILLI_PERCENT_MAX 100000U
#define ENVELOPE_UPDATE_MS 10U
#define ENVELOPE_ON_MS 1000U
#define ENVELOPE_OFF_MS 1000U
#define ENVELOPE_ATTACK_MS 200U
#define ENVELOPE_RELEASE_MS 200U

#if VOLUME_TRANSITION_MS == 0
#error "Invalid volume transition time"
#endif

typedef struct {
    uint32_t on_ms;
    uint32_t off_ms;
    uint32_t attack_ms;
    uint32_t release_ms;
} volume_envelope_t;

static const volume_envelope_t envelope = {
    .on_ms = ENVELOPE_ON_MS,
    .off_ms = ENVELOPE_OFF_MS,
    .attack_ms = ENVELOPE_ATTACK_MS,
    .release_ms = ENVELOPE_RELEASE_MS,
};
static SemaphoreHandle_t volume_mutex;
static uint8_t target_percent = VOLUME_INITIAL_PERCENT;
static unsigned current_position;

static esp_err_t set_position(unsigned position)
{
    if (position == current_position) {
        return ESP_OK;
    }

    esp_err_t err = gpio_set_level(X9C_UP_DOWN, position > current_position);
    if (err != ESP_OK) {
        return err;
    }
    esp_rom_delay_us(X9C_PULSE_US);
    while (current_position != position) {
        err = gpio_set_level(X9C_INC, 0);
        if (err != ESP_OK) {
            return err;
        }
        esp_rom_delay_us(X9C_PULSE_US);
        err = gpio_set_level(X9C_INC, 1);
        if (err != ESP_OK) {
            return err;
        }
        esp_rom_delay_us(X9C_PULSE_US);
        if (position > current_position) {
            current_position++;
        } else {
            current_position--;
        }
    }
    return ESP_OK;
}

static uint32_t linear_transition(uint32_t from, uint32_t to,
                                  uint64_t elapsed, uint64_t duration)
{
    if (elapsed >= duration) {
        return to;
    }
    const int64_t difference = (int64_t)to - from;
    return (uint32_t)((int64_t)from + difference * (int64_t)elapsed / (int64_t)duration);
}

static unsigned envelope_position(uint32_t milli_percent, uint32_t phase_ms)
{
    const unsigned peak = (milli_percent * X9C_MAX_POSITION +
                           VOLUME_MILLI_PERCENT_MAX / 2U) / VOLUME_MILLI_PERCENT_MAX;
    if (phase_ms < envelope.attack_ms) {
        return linear_transition(0, peak, phase_ms, envelope.attack_ms);
    }
    if (phase_ms < envelope.on_ms - envelope.release_ms) {
        return peak;
    }
    if (phase_ms < envelope.on_ms) {
        const uint32_t elapsed_ms = phase_ms - (envelope.on_ms - envelope.release_ms);
        return linear_transition(peak, 0, elapsed_ms, envelope.release_ms);
    }
    return 0;
}

static void envelope_task(void *arg)
{
    (void)arg;
    const int64_t start_us = esp_timer_get_time();
    const int64_t cycle_start_us = start_us;
    int64_t transition_start_us = start_us;
    uint32_t transition_start = VOLUME_INITIAL_PERCENT * 1000U;
    uint32_t transition_target = transition_start;
    const TickType_t update_ticks = pdMS_TO_TICKS(ENVELOPE_UPDATE_MS) > 0
                                        ? pdMS_TO_TICKS(ENVELOPE_UPDATE_MS) : 1;
    TickType_t last_wake = xTaskGetTickCount();

    while (1) {
        const int64_t now_us = esp_timer_get_time();
        const uint32_t smoothed_volume =
            linear_transition(transition_start, transition_target,
                              (uint64_t)(now_us - transition_start_us),
                              (uint64_t)VOLUME_TRANSITION_MS * 1000U);
        uint8_t percent;
        ESP_ERROR_CHECK(volume_get(&percent));
        const uint32_t target = (uint32_t)percent * 1000U;
        if (target != transition_target) {
            transition_start = smoothed_volume;
            transition_target = target;
            transition_start_us = now_us;
        }
        const uint32_t cycle_ms = envelope.on_ms + envelope.off_ms;
        const uint32_t phase_ms = (uint32_t)(((now_us - cycle_start_us) / 1000) % cycle_ms);
        ESP_ERROR_CHECK(set_position(envelope_position(smoothed_volume, phase_ms)));
        vTaskDelayUntil(&last_wake, update_ticks);
    }
}

esp_err_t volume_init(void)
{
    volume_mutex = xSemaphoreCreateMutex();
    if (volume_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }

    const gpio_config_t config = {
        .pin_bit_mask = (1ULL << X9C_CS) | (1ULL << X9C_INC) | (1ULL << X9C_UP_DOWN),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    esp_err_t err = gpio_config(&config);
    if (err == ESP_OK) {
        err = gpio_set_level(X9C_CS, 1);
    }
    if (err == ESP_OK) {
        err = gpio_set_level(X9C_INC, 1);
    }
    if (err == ESP_OK) {
        err = gpio_set_level(X9C_UP_DOWN, 0);
    }
    if (err != ESP_OK) {
        return err;
    }
    err = gpio_set_level(X9C_CS, 0);
    if (err != ESP_OK) {
        return err;
    }
    esp_rom_delay_us(X9C_PULSE_US);

    current_position = X9C_MAX_POSITION;
    err = set_position(0);
    if (err != ESP_OK) {
        return err;
    }
    if (xTaskCreate(envelope_task, "envelope", 3072, NULL, 5, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t volume_set(uint8_t percent)
{
    if (percent > 100) {
        return ESP_ERR_INVALID_ARG;
    }
    if (volume_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(volume_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    target_percent = percent;
    xSemaphoreGive(volume_mutex);
    return ESP_OK;
}

esp_err_t volume_get(uint8_t *percent)
{
    if (percent == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (volume_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(volume_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    *percent = target_percent;
    xSemaphoreGive(volume_mutex);
    return ESP_OK;
}
