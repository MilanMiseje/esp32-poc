#include "settings.h"

#include <stdbool.h>
#include <stddef.h>

#include "cJSON.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"

#define SETTINGS_JSON_MAX_LENGTH 256U
#define SETTINGS_LEGACY_MAX_DURATION_MS 60000U
#define SETTINGS_DEFAULT_FREQUENCY_HZ 16000U
#define SETTINGS_DEFAULT_LED_BRIGHTNESS_PERCENT 100U
#define SETTINGS_DEFAULT_VOLUME_PERCENT 0U
#define SETTINGS_DEFAULT_ON_MS 1000U
#define SETTINGS_DEFAULT_OFF_MS 1000U
#define SETTINGS_DEFAULT_ATTACK_MS 200U
#define SETTINGS_DEFAULT_RELEASE_MS 200U

static const char *TAG = "settings";
static SemaphoreHandle_t settings_mutex;
static settings_config_t current_settings;

static settings_config_t default_settings(void)
{
    return (settings_config_t) {
        .frequency_hz = SETTINGS_DEFAULT_FREQUENCY_HZ,
        .led_brightness_percent = SETTINGS_DEFAULT_LED_BRIGHTNESS_PERCENT,
        .volume_percent = SETTINGS_DEFAULT_VOLUME_PERCENT,
        .on_ms = SETTINGS_DEFAULT_ON_MS,
        .off_ms = SETTINGS_DEFAULT_OFF_MS,
        .attack_ms = SETTINGS_DEFAULT_ATTACK_MS,
        .release_ms = SETTINGS_DEFAULT_RELEASE_MS,
    };
}

static bool settings_are_valid(const settings_config_t *settings)
{
    return settings != NULL &&
           settings->frequency_hz >= 16000U && settings->frequency_hz <= 20000U &&
           settings->led_brightness_percent <= 100U &&
           settings->volume_percent <= 100U &&
           settings->on_ms > 0 &&
           settings->on_ms <= SETTINGS_ENVELOPE_MAX_ON_MS &&
           settings->off_ms >= SETTINGS_ENVELOPE_MIN_OFF_MS &&
           settings->off_ms <= SETTINGS_ENVELOPE_MAX_OFF_MS &&
           settings->attack_ms <= settings->on_ms &&
           settings->release_ms <= settings->on_ms &&
           settings->attack_ms <= settings->on_ms - settings->release_ms;
}

static bool normalize_timing_limits(settings_config_t *settings)
{
    bool changed = false;
    if (settings->on_ms > SETTINGS_ENVELOPE_MAX_ON_MS) {
        settings->on_ms = SETTINGS_ENVELOPE_MAX_ON_MS;
        changed = true;
    }
    if (settings->off_ms < SETTINGS_ENVELOPE_MIN_OFF_MS) {
        settings->off_ms = SETTINGS_ENVELOPE_MIN_OFF_MS;
        changed = true;
    }
    if (settings->attack_ms > settings->on_ms) {
        settings->attack_ms = settings->on_ms;
        changed = true;
    }
    const uint32_t max_release_ms = settings->on_ms - settings->attack_ms;
    if (settings->release_ms > max_release_ms) {
        settings->release_ms = max_release_ms;
        changed = true;
    }
    return changed;
}

static bool json_get_uint(cJSON *root, const char *name, uint32_t min_value,
                          uint32_t max_value, uint32_t *value)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(root, name);
    if (!cJSON_IsNumber(item) || item->valuedouble < min_value ||
        item->valuedouble > max_value) {
        return false;
    }

    const uint32_t parsed = (uint32_t)item->valuedouble;
    if ((double)parsed != item->valuedouble) {
        return false;
    }
    *value = parsed;
    return true;
}

static esp_err_t read_json(const char *name_space, const char *key, char *json,
                           size_t json_capacity)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(name_space, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        return err;
    }

    size_t json_length = 0;
    err = nvs_get_str(handle, key, NULL, &json_length);
    if (err == ESP_OK && (json_length == 0 || json_length > json_capacity)) {
        err = ESP_ERR_INVALID_SIZE;
    }
    if (err == ESP_OK) {
        err = nvs_get_str(handle, key, json, &json_length);
    }
    nvs_close(handle);
    return err;
}

static esp_err_t parse_settings_json(const char *json, settings_config_t *settings,
                                     bool envelope_only, bool *has_frequency,
                                     bool *settings_adjusted)
{
    cJSON *root = cJSON_Parse(json);
    if (root == NULL) {
        ESP_LOGE(TAG, "Saved settings JSON is invalid");
        return ESP_FAIL;
    }

    bool valid = json_get_uint(root, "on_ms", 1U,
                               SETTINGS_LEGACY_MAX_DURATION_MS, &settings->on_ms) &&
                 json_get_uint(root, "off_ms", 1U,
                               SETTINGS_LEGACY_MAX_DURATION_MS, &settings->off_ms) &&
                 json_get_uint(root, "attack_ms", 0U,
                               SETTINGS_LEGACY_MAX_DURATION_MS, &settings->attack_ms) &&
                 json_get_uint(root, "release_ms", 0U,
                               SETTINGS_LEGACY_MAX_DURATION_MS, &settings->release_ms);
    if (!envelope_only) {
        valid = valid &&
                json_get_uint(root, "volume_percent", 0U, 100U,
                              &settings->volume_percent);
        if (cJSON_GetObjectItemCaseSensitive(root, "muted") != NULL) {
            *settings_adjusted = true;
        }

        const cJSON *frequency =
            cJSON_GetObjectItemCaseSensitive(root, "frequency_hz");
        *has_frequency = frequency != NULL;
        if (frequency != NULL) {
            valid = valid &&
                    json_get_uint(root, "frequency_hz", 16000U, 20000U,
                                  &settings->frequency_hz);
        }

        const cJSON *led_brightness =
            cJSON_GetObjectItemCaseSensitive(root, "led_brightness_percent");
        if (led_brightness != NULL) {
            valid = valid &&
                    json_get_uint(root, "led_brightness_percent", 0U, 100U,
                                  &settings->led_brightness_percent);
        }
    } else {
        *has_frequency = false;
    }

    cJSON_Delete(root);
    if (valid) {
        const bool adjusted = normalize_timing_limits(settings);
        *settings_adjusted |= adjusted;
        if (adjusted) {
            ESP_LOGW(TAG, "Stored envelope times adjusted to safe limits");
        }
    }
    if (!valid || !settings_are_valid(settings)) {
        ESP_LOGE(TAG, "Saved settings are invalid");
        return ESP_FAIL;
    }
    return ESP_OK;
}

static esp_err_t read_legacy_frequency(settings_config_t *settings)
{
    char json[64];
    esp_err_t err = read_json("singen", "frequency", json, sizeof(json));
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return ESP_OK;
    }
    if (err != ESP_OK) {
        return err;
    }

    cJSON *root = cJSON_Parse(json);
    if (root == NULL) {
        ESP_LOGE(TAG, "Saved legacy frequency JSON is invalid");
        return ESP_FAIL;
    }
    const bool valid = json_get_uint(root, "frequency_hz", 16000U, 20000U,
                                     &settings->frequency_hz);
    cJSON_Delete(root);
    if (!valid) {
        ESP_LOGE(TAG, "Saved legacy frequency is invalid");
        return ESP_FAIL;
    }
    return ESP_OK;
}

static esp_err_t write_settings(const settings_config_t *settings)
{
    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        return ESP_ERR_NO_MEM;
    }
    const bool added =
        cJSON_AddNumberToObject(root, "frequency_hz", settings->frequency_hz) != NULL &&
        cJSON_AddNumberToObject(root, "led_brightness_percent",
                                settings->led_brightness_percent) != NULL &&
        cJSON_AddNumberToObject(root, "volume_percent", settings->volume_percent) != NULL &&
        cJSON_AddNumberToObject(root, "on_ms", settings->on_ms) != NULL &&
        cJSON_AddNumberToObject(root, "off_ms", settings->off_ms) != NULL &&
        cJSON_AddNumberToObject(root, "attack_ms", settings->attack_ms) != NULL &&
        cJSON_AddNumberToObject(root, "release_ms", settings->release_ms) != NULL;
    if (!added) {
        cJSON_Delete(root);
        return ESP_ERR_NO_MEM;
    }

    char *json = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (json == NULL) {
        return ESP_ERR_NO_MEM;
    }

    nvs_handle_t handle;
    esp_err_t err = nvs_open("settings", NVS_READWRITE, &handle);
    if (err == ESP_OK) {
        err = nvs_set_str(handle, "config", json);
        if (err == ESP_OK) {
            err = nvs_commit(handle);
        }
        nvs_close(handle);
    }
    cJSON_free(json);
    return err;
}

esp_err_t settings_init(void)
{
    if (settings_mutex != NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    settings_mutex = xSemaphoreCreateMutex();
    if (settings_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }

    settings_config_t loaded = default_settings();
    char json[SETTINGS_JSON_MAX_LENGTH];
    bool has_frequency = false;
    bool primary_settings_found = false;
    bool settings_adjusted = false;
    esp_err_t err = read_json("settings", "config", json, sizeof(json));
    if (err == ESP_OK) {
        primary_settings_found = true;
        err = parse_settings_json(json, &loaded, false, &has_frequency,
                                  &settings_adjusted);
        if (err != ESP_OK) {
            return err;
        }
    } else if (err != ESP_ERR_NVS_NOT_FOUND) {
        return err;
    }

    if (!primary_settings_found) {
        err = read_json("singen", "settings", json, sizeof(json));
        if (err == ESP_OK) {
            err = parse_settings_json(json, &loaded, false, &has_frequency,
                                      &settings_adjusted);
            if (err != ESP_OK) {
                return err;
            }
        } else if (err != ESP_ERR_NVS_NOT_FOUND) {
            return err;
        } else {
            err = read_json("singen", "envelope", json, sizeof(json));
            if (err == ESP_OK) {
                err = parse_settings_json(json, &loaded, true, &has_frequency,
                                          &settings_adjusted);
                if (err != ESP_OK) {
                    return err;
                }
            } else if (err != ESP_ERR_NVS_NOT_FOUND) {
                return err;
            }
        }
    }

    if (!has_frequency) {
        err = read_legacy_frequency(&loaded);
        if (err != ESP_OK) {
            return err;
        }
    }
    if (!primary_settings_found || settings_adjusted) {
        err = write_settings(&loaded);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to initialize settings: %s", esp_err_to_name(err));
            return err;
        }
    }

    current_settings = loaded;
    return ESP_OK;
}

esp_err_t settings_get(settings_config_t *settings)
{
    if (settings == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (settings_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(settings_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    *settings = current_settings;
    xSemaphoreGive(settings_mutex);
    return ESP_OK;
}

esp_err_t settings_save(const settings_config_t *settings)
{
    if (!settings_are_valid(settings)) {
        return ESP_ERR_INVALID_ARG;
    }
    if (settings_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(settings_mutex, portMAX_DELAY) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    const esp_err_t err = write_settings(settings);
    if (err == ESP_OK) {
        current_settings = *settings;
    } else {
        ESP_LOGE(TAG, "Failed to save settings: %s", esp_err_to_name(err));
    }
    xSemaphoreGive(settings_mutex);
    return err;
}
