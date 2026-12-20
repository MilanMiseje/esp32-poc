#include "volume.h"

#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "settings.h"

#define X9C_CS GPIO_NUM_17
#define X9C_INC GPIO_NUM_16
#define X9C_UP_DOWN GPIO_NUM_4
#define X9C_MAX_POSITION 99U
#define X9C_PULSE_US 5

// Linear transition duration when the target volume or mute state changes.
#define VOLUME_TRANSITION_MS 400U
// Fixed-point scale used to interpolate volume in 0.001% steps.
#define VOLUME_MILLI_PERCENT_MAX 100000U
// Interval between envelope and volume updates.
#define ENVELOPE_UPDATE_MS 10U

#if VOLUME_TRANSITION_MS == 0
#error "Invalid volume transition time"
#endif

static SemaphoreHandle_t volume_mutex;
static const char *TAG = "volume";
static uint8_t target_percent;
static bool muted;
static volume_envelope_t envelope_settings;
static unsigned current_position;

static bool envelope_is_valid(const volume_envelope_t *envelope)
{
    return envelope != NULL && envelope->on_ms > 0 && envelope->off_ms > 0 &&
           envelope->on_ms <= SETTINGS_ENVELOPE_MAX_ON_MS &&
           envelope->off_ms >= SETTINGS_ENVELOPE_MIN_OFF_MS &&
           envelope->off_ms <= SETTINGS_ENVELOPE_MAX_OFF_MS &&
           envelope->attack_ms <= envelope->on_ms &&
           envelope->release_ms <= envelope->on_ms &&
           envelope->attack_ms <= envelope->on_ms - envelope->release_ms;
}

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

static bool envelope_settings_equal(const volume_envelope_t *left,
                                    const volume_envelope_t *right)
{
    return left->on_ms == right->on_ms &&
           left->off_ms == right->off_ms &&
           left->attack_ms == right->attack_ms &&
           left->release_ms == right->release_ms;
}

static unsigned envelope_position(const volume_envelope_t *envelope,
                                  uint32_t milli_percent, uint32_t phase_ms)
{
    const unsigned peak = (milli_percent * X9C_MAX_POSITION +
                           VOLUME_MILLI_PERCENT_MAX / 2U) / VOLUME_MILLI_PERCENT_MAX;
    if (envelope->attack_ms > 0 && phase_ms < envelope->attack_ms) {
        return linear_transition(0, peak, phase_ms, envelope->attack_ms);
    }
    if (phase_ms < envelope->on_ms - envelope->release_ms) {
        return peak;
    }
    if (envelope->release_ms > 0 && phase_ms < envelope->on_ms) {
        const uint32_t elapsed_ms = phase_ms - (envelope->on_ms - envelope->release_ms);
        return linear_transition(peak, 0, elapsed_ms, envelope->release_ms);
    }
    return 0;
}

static void envelope_task(void *arg)
{
    (void)arg;
    const int64_t start_us = esp_timer_get_time();
    int64_t cycle_start_us = start_us;
    int64_t transition_start_us = start_us;
    uint32_t transition_start = 0;
    uint32_t transition_target = transition_start;
    volume_envelope_t active_envelope = {0};
    bool envelope_initialized = false;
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
        bool is_muted;
        ESP_ERROR_CHECK(volume_get_muted(&is_muted));
        const uint32_t target = is_muted ? 0 : (uint32_t)percent * 1000U;
        if (target != transition_target) {
            transition_start = smoothed_volume;
            transition_target = target;
            transition_start_us = now_us;
        }
        volume_envelope_t next_envelope;
        ESP_ERROR_CHECK(volume_get_envelope(&next_envelope));
        if (!envelope_initialized ||
            !envelope_settings_equal(&active_envelope, &next_envelope)) {
            active_envelope = next_envelope;
            cycle_start_us = now_us;
            envelope_initialized = true;
        }
        const uint32_t cycle_ms = active_envelope.on_ms + active_envelope.off_ms;
        const uint32_t phase_ms = (uint32_t)(((now_us - cycle_start_us) / 1000) % cycle_ms);
        const unsigned position = envelope_position(&active_envelope, smoothed_volume, phase_ms);
        ESP_ERROR_CHECK(set_position(position));
        vTaskDelayUntil(&last_wake, update_ticks);
    }
}

esp_err_t volume_init(void)
{
    volume_mutex = xSemaphoreCreateMutex();
    if (volume_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }
    settings_config_t settings;
    esp_err_t err = settings_get(&settings);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to load settings: %s", esp_err_to_name(err));
        return err;
    }
    envelope_settings = (volume_envelope_t) {
        .on_ms = settings.on_ms,
        .off_ms = settings.off_ms,
        .attack_ms = settings.attack_ms,
        .release_ms = settings.release_ms,
    };
    target_percent = (uint8_t)settings.volume_percent;

    const gpio_config_t config = {
        .pin_bit_mask = (1ULL << X9C_CS) | (1ULL << X9C_INC) | (1ULL << X9C_UP_DOWN),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    err = gpio_set_level(X9C_CS, 1);
    if (err == ESP_OK) {
        err = gpio_set_level(X9C_INC, 1);
    }
    if (err == ESP_OK) {
        err = gpio_set_level(X9C_UP_DOWN, 0);
    }
    if (err == ESP_OK) {
        err = gpio_config(&config);
    }
    if (err == ESP_OK) {
        err = gpio_set_level(X9C_CS, 0);
    }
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

esp_err_t volume_set_muted(bool is_muted)
{
    if (volume_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(volume_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    muted = is_muted;
    xSemaphoreGive(volume_mutex);
    return ESP_OK;
}

esp_err_t volume_get_muted(bool *is_muted)
{
    if (is_muted == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (volume_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(volume_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    *is_muted = muted;
    xSemaphoreGive(volume_mutex);
    return ESP_OK;
}

esp_err_t volume_set_envelope(const volume_envelope_t *envelope)
{
    if (!envelope_is_valid(envelope)) {
        return ESP_ERR_INVALID_ARG;
    }
    if (volume_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(volume_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    envelope_settings = *envelope;
    xSemaphoreGive(volume_mutex);
    return ESP_OK;
}

esp_err_t volume_get_envelope(volume_envelope_t *envelope)
{
    if (envelope == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (volume_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(volume_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    *envelope = envelope_settings;
    xSemaphoreGive(volume_mutex);
    return ESP_OK;
}

