#include "http_server.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_err.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "led.h"
#include "settings.h"
#include "singen.h"
#include "volume.h"

static const char *TAG = "http_server";
static httpd_handle_t server;
extern const char index_html_start[] asm("_binary_index_html_start");
extern const char settings_html_start[] asm("_binary_settings_html_start");
extern const char http_errors_js_start[] asm("_binary_http_errors_js_start");
extern const char index_js_start[] asm("_binary_index_js_start");
extern const char settings_js_start[] asm("_binary_settings_js_start");
extern const char styles_css_start[] asm("_binary_styles_css_start");

static esp_err_t index_handler(httpd_req_t *request)
{
    esp_err_t err = httpd_resp_set_type(request, "text/html; charset=utf-8");
    if (err != ESP_OK) {
        return err;
    }
    return httpd_resp_send(request, index_html_start, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t settings_page_handler(httpd_req_t *request)
{
    esp_err_t err = httpd_resp_set_type(request, "text/html; charset=utf-8");
    if (err != ESP_OK) {
        return err;
    }
    return httpd_resp_send(request, settings_html_start, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t send_asset(httpd_req_t *request, const char *content, const char *type)
{
    esp_err_t err = httpd_resp_set_type(request, type);
    if (err != ESP_OK) {
        return err;
    }
    return httpd_resp_send(request, content, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t http_errors_handler(httpd_req_t *request)
{
    return send_asset(request, http_errors_js_start, "application/javascript; charset=utf-8");
}

static esp_err_t index_js_handler(httpd_req_t *request)
{
    return send_asset(request, index_js_start, "application/javascript; charset=utf-8");
}

static esp_err_t settings_js_handler(httpd_req_t *request)
{
    return send_asset(request, settings_js_start, "application/javascript; charset=utf-8");
}

static esp_err_t styles_css_handler(httpd_req_t *request)
{
    return send_asset(request, styles_css_start, "text/css; charset=utf-8");
}

static esp_err_t set_led_from_request(httpd_req_t *request, bool is_on)
{
    esp_err_t err = led_set_state(is_on);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set LED state: %s", esp_err_to_name(err));
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                                   "Failed to set LED state");
    }

    err = httpd_resp_set_status(request, "204 No Content");
    if (err != ESP_OK) {
        return err;
    }
    return httpd_resp_send(request, NULL, 0);
}

static esp_err_t led_on_handler(httpd_req_t *request)
{
    return set_led_from_request(request, true);
}

static esp_err_t led_off_handler(httpd_req_t *request)
{
    return set_led_from_request(request, false);
}

static esp_err_t brightness_get_handler(httpd_req_t *request)
{
    uint8_t percent;
    esp_err_t err = led_get_brightness(&percent);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get LED brightness: %s", esp_err_to_name(err));
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                                   "Failed to get LED brightness");
    }

    char response[4];
    const int response_length = snprintf(response, sizeof(response), "%u",
                                         (unsigned)percent);
    if (response_length < 0 || (size_t)response_length >= sizeof(response)) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                                   "Failed to format LED brightness");
    }

    err = httpd_resp_set_type(request, "text/plain");
    if (err != ESP_OK) {
        return err;
    }
    return httpd_resp_send(request, response, response_length);
}

static esp_err_t frequency_get_handler(httpd_req_t *request)
{
    uint32_t frequency_hz;
    esp_err_t err = singen_get_frequency(&frequency_hz);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get frequency: %s", esp_err_to_name(err));
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                                   "Failed to get frequency");
    }

    char response[11];
    const int response_length = snprintf(response, sizeof(response), "%lu",
                                         (unsigned long)frequency_hz);
    if (response_length < 0 || (size_t)response_length >= sizeof(response)) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                                   "Failed to format frequency");
    }
    err = httpd_resp_set_type(request, "text/plain");
    if (err != ESP_OK) {
        return err;
    }
    return httpd_resp_send(request, response, response_length);
}

static esp_err_t volume_get_handler(httpd_req_t *request)
{
    uint8_t percent;
    esp_err_t err = volume_get(&percent);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get volume: %s", esp_err_to_name(err));
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                                   "Failed to get volume");
    }
    char response[4];
    const int length = snprintf(response, sizeof(response), "%u", (unsigned)percent);
    if (length < 0 || (size_t)length >= sizeof(response)) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                                   "Failed to format volume");
    }
    err = httpd_resp_set_type(request, "text/plain");
    return err == ESP_OK ? httpd_resp_send(request, response, length) : err;
}

static esp_err_t volume_state_handler(httpd_req_t *request)
{
    uint8_t percent;
    bool muted;
    esp_err_t err = volume_get(&percent);
    if (err == ESP_OK) {
        err = volume_get_muted(&muted);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get volume state: %s", esp_err_to_name(err));
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                                   "Failed to get volume state");
    }
    char response[40];
    const int length = snprintf(response, sizeof(response),
                                "{\"volume\":%u,\"muted\":%s}",
                                (unsigned)percent, muted ? "true" : "false");
    if (length < 0 || (size_t)length >= sizeof(response)) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                                   "Failed to format volume state");
    }
    err = httpd_resp_set_type(request, "application/json");
    return err == ESP_OK ? httpd_resp_send(request, response, length) : err;
}

static esp_err_t envelope_get_handler(httpd_req_t *request)
{
    volume_envelope_t envelope;
    esp_err_t err = volume_get_envelope(&envelope);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get envelope: %s", esp_err_to_name(err));
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                                   "Failed to get envelope");
    }
    char response[96];
    const int length = snprintf(response, sizeof(response),
                                "{\"on_ms\":%lu,\"off_ms\":%lu,"
                                "\"attack_ms\":%lu,\"release_ms\":%lu}",
                                (unsigned long)envelope.on_ms, (unsigned long)envelope.off_ms,
                                (unsigned long)envelope.attack_ms, (unsigned long)envelope.release_ms);
    if (length < 0 || (size_t)length >= sizeof(response)) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                                   "Failed to format envelope");
    }
    err = httpd_resp_set_type(request, "application/json");
    return err == ESP_OK ? httpd_resp_send(request, response, length) : err;
}

static esp_err_t read_form_value(const char *body, const char *key, uint32_t max_value,
                                 uint32_t *value)
{
    char text[8];
    const esp_err_t err = httpd_query_key_value(body, key, text, sizeof(text));
    if (err != ESP_OK || text[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }
    uint32_t result = 0;
    for (size_t i = 0; text[i] != '\0'; i++) {
        if (text[i] < '0' || text[i] > '9') {
            return ESP_ERR_INVALID_ARG;
        }
        result = result * 10U + (uint32_t)(text[i] - '0');
        if (result > max_value) {
            return ESP_ERR_INVALID_ARG;
        }
    }
    *value = result;
    return ESP_OK;
}

static esp_err_t settings_post_handler(httpd_req_t *request)
{
    char body[192];
    if (request->content_len == 0 || request->content_len >= sizeof(body)) {
        return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Invalid settings");
    }
    size_t received = 0;
    while (received < request->content_len) {
        const int result = httpd_req_recv(request, body + received,
                                          request->content_len - received);
        if (result <= 0) {
            if (result == HTTPD_SOCK_ERR_TIMEOUT) {
                httpd_resp_send_408(request);
            }
            return ESP_FAIL;
        }
        received += (size_t)result;
    }
    body[received] = '\0';

    volume_envelope_t envelope;
    uint32_t frequency_hz, volume_percent, led_brightness_percent, save;
    if (read_form_value(body, "on_ms", SETTINGS_ENVELOPE_MAX_ON_MS, &envelope.on_ms) != ESP_OK ||
        read_form_value(body, "off_ms", SETTINGS_ENVELOPE_MAX_OFF_MS, &envelope.off_ms) != ESP_OK ||
        read_form_value(body, "attack_ms", SETTINGS_ENVELOPE_MAX_ON_MS, &envelope.attack_ms) != ESP_OK ||
        read_form_value(body, "release_ms", SETTINGS_ENVELOPE_MAX_ON_MS, &envelope.release_ms) != ESP_OK ||
        read_form_value(body, "frequency_hz", SINGEN_MAX_FREQUENCY_HZ, &frequency_hz) != ESP_OK ||
        read_form_value(body, "volume_percent", 100U, &volume_percent) != ESP_OK ||
        read_form_value(body, "led_brightness_percent", 100U, &led_brightness_percent) != ESP_OK ||
        read_form_value(body, "save", 1U, &save) != ESP_OK ||
        frequency_hz < SINGEN_MIN_FREQUENCY_HZ ||
        envelope.on_ms == 0 || envelope.off_ms < SETTINGS_ENVELOPE_MIN_OFF_MS ||
        envelope.attack_ms > envelope.on_ms ||
        envelope.release_ms > envelope.on_ms - envelope.attack_ms) {
        return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Invalid settings");
    }

    esp_err_t err = volume_set_envelope(&envelope);
    if (err == ESP_OK) {
        err = singen_set_frequency(frequency_hz);
    }
    if (err == ESP_OK) {
        err = volume_set((uint8_t)volume_percent);
    }
    if (err == ESP_OK) {
        err = led_set_brightness((uint8_t)led_brightness_percent);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to apply settings: %s", esp_err_to_name(err));
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                                   "Failed to apply settings");
    }
    if (save != 0) {
        const settings_config_t settings = {
            .frequency_hz = frequency_hz,
            .led_brightness_percent = led_brightness_percent,
            .volume_percent = volume_percent,
            .on_ms = envelope.on_ms,
            .off_ms = envelope.off_ms,
            .attack_ms = envelope.attack_ms,
            .release_ms = envelope.release_ms,
        };
        err = settings_save(&settings);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to save settings: %s", esp_err_to_name(err));
            return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR,
                                       "Settings applied but could not be saved");
        }
    }
    return httpd_resp_send(request, save ? "Saved" : "Applied", HTTPD_RESP_USE_STRLEN);
}

static esp_err_t websocket_send_text(httpd_req_t *request, uint8_t *payload,
                                     size_t length)
{
    httpd_ws_frame_t frame = {
        .type = HTTPD_WS_TYPE_TEXT,
        .payload = payload,
        .len = length,
    };
    return httpd_ws_send_frame(request, &frame);
}

static esp_err_t websocket_handle_control(httpd_req_t *request, const httpd_ws_frame_t *frame)
{
    httpd_ws_frame_t control = *frame;
    uint8_t payload[125];
    if (control.len > sizeof(payload)) {
        return ESP_ERR_INVALID_SIZE;
    }

    control.payload = payload;
    esp_err_t err;
    if (control.len != 0) {
        err = httpd_ws_recv_frame(request, &control, sizeof(payload));
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to read WebSocket control frame: %s", esp_err_to_name(err));
            return err;
        }
    }

    if (control.type == HTTPD_WS_TYPE_PONG) {
        return ESP_OK;
    }

    const bool closing = control.type == HTTPD_WS_TYPE_CLOSE;
    control.type = closing ? HTTPD_WS_TYPE_CLOSE : HTTPD_WS_TYPE_PONG;
    err = httpd_ws_send_frame(request, &control);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to send WebSocket control frame: %s", esp_err_to_name(err));
        return err;
    }
    /* A non-OK handler result releases the closed session in esp_http_server. */
    return closing ? ESP_FAIL : ESP_OK;
}

static esp_err_t websocket_handler(httpd_req_t *request)
{
    httpd_ws_frame_t frame = {0};
    esp_err_t err = httpd_ws_recv_frame(request, &frame, 0);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read WebSocket frame length: %s", esp_err_to_name(err));
        return err;
    }

    if (frame.type == HTTPD_WS_TYPE_CLOSE || frame.type == HTTPD_WS_TYPE_PING ||
        frame.type == HTTPD_WS_TYPE_PONG) {
        return websocket_handle_control(request, &frame);
    }

    if (frame.len > 16) {
        return ESP_ERR_INVALID_SIZE;
    }

    uint8_t payload[17] = {0};
    frame.payload = payload;
    err = httpd_ws_recv_frame(request, &frame, sizeof(payload) - 1);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read WebSocket payload: %s", esp_err_to_name(err));
        return err;
    }

    const bool is_volume = frame.type == HTTPD_WS_TYPE_TEXT && frame.len >= 2 &&
                           memcmp(payload, "V:", 2) == 0;
    if (frame.type == HTTPD_WS_TYPE_TEXT && frame.len == 3 &&
        memcmp(payload, "M:", 2) == 0 && (payload[2] == '0' || payload[2] == '1')) {
        err = volume_set_muted(payload[2] == '1');
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to set mute state: %s", esp_err_to_name(err));
            static uint8_t error[] = "M:ERR:mute";
            return websocket_send_text(request, error, sizeof(error) - 1);
        }
        uint8_t response[] = {'M', ':', 'O', 'K', ':', payload[2]};
        return websocket_send_text(request, response, sizeof(response));
    }
    const size_t start = is_volume ? 2 : 0;
    if (frame.type != HTTPD_WS_TYPE_TEXT || frame.len <= start || frame.len - start > 3) {
        if (is_volume) {
            static uint8_t error[] = "V:ERR:range";
            return websocket_send_text(request, error, sizeof(error) - 1);
        }
        static uint8_t error[] = "ERR:range";
        return websocket_send_text(request, error, sizeof(error) - 1);
    }

    unsigned percent = 0;
    for (size_t i = start; i < frame.len; i++) {
        if (payload[i] < '0' || payload[i] > '9') {
            if (is_volume) {
                static uint8_t error[] = "V:ERR:range";
                return websocket_send_text(request, error, sizeof(error) - 1);
            }
            static uint8_t error[] = "ERR:range";
            return websocket_send_text(request, error, sizeof(error) - 1);
        }
        percent = percent * 10U + (unsigned)(payload[i] - '0');
    }
    if (percent > 100) {
        if (is_volume) {
            static uint8_t error[] = "V:ERR:range";
            return websocket_send_text(request, error, sizeof(error) - 1);
        }
        static uint8_t error[] = "ERR:range";
        return websocket_send_text(request, error, sizeof(error) - 1);
    }

    err = is_volume ? volume_set((uint8_t)percent) : led_set_brightness((uint8_t)percent);
    if (err != ESP_OK) {
        if (is_volume) {
            ESP_LOGE(TAG, "Failed to set volume: %s", esp_err_to_name(err));
            static uint8_t error[] = "V:ERR:volume";
            return websocket_send_text(request, error, sizeof(error) - 1);
        }
        ESP_LOGE(TAG, "Failed to set LED brightness: %s", esp_err_to_name(err));
        static uint8_t error[] = "ERR:led";
        return websocket_send_text(request, error, sizeof(error) - 1);
    }

    uint8_t response[9];
    const int response_length = snprintf((char *)response, sizeof(response),
                                         is_volume ? "V:OK:%u" : "OK:%u", percent);
    if (response_length < 0 || (size_t)response_length >= sizeof(response)) {
        return ESP_FAIL;
    }
    return websocket_send_text(request, response, (size_t)response_length);
}

static esp_err_t frequency_websocket_handler(httpd_req_t *request)
{
    httpd_ws_frame_t frame = {0};
    esp_err_t err = httpd_ws_recv_frame(request, &frame, 0);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read frequency WebSocket frame length: %s",
                 esp_err_to_name(err));
        return err;
    }
    if (frame.type == HTTPD_WS_TYPE_CLOSE || frame.type == HTTPD_WS_TYPE_PING ||
        frame.type == HTTPD_WS_TYPE_PONG) {
        return websocket_handle_control(request, &frame);
    }
    if (frame.len > 16) {
        ESP_LOGW(TAG, "Frequency WebSocket frame is too large");
        return ESP_ERR_INVALID_SIZE;
    }

    uint8_t payload[17] = {0};
    frame.payload = payload;
    err = httpd_ws_recv_frame(request, &frame, sizeof(payload) - 1);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read frequency WebSocket payload: %s",
                 esp_err_to_name(err));
        return err;
    }

    uint32_t frequency_hz = 0;
    if (frame.type != HTTPD_WS_TYPE_TEXT || frame.len != 5) {
        static uint8_t error[] = "ERR:range";
        return websocket_send_text(request, error, sizeof(error) - 1);
    }
    for (size_t i = 0; i < frame.len; i++) {
        if (payload[i] < '0' || payload[i] > '9') {
            static uint8_t error[] = "ERR:range";
            return websocket_send_text(request, error, sizeof(error) - 1);
        }
        frequency_hz = frequency_hz * 10U + (uint32_t)(payload[i] - '0');
    }
    if (frequency_hz < SINGEN_MIN_FREQUENCY_HZ ||
        frequency_hz > SINGEN_MAX_FREQUENCY_HZ) {
        static uint8_t error[] = "ERR:range";
        return websocket_send_text(request, error, sizeof(error) - 1);
    }

    err = singen_set_frequency(frequency_hz);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set frequency: %s", esp_err_to_name(err));
        static uint8_t error[] = "ERR:dds";
        return websocket_send_text(request, error, sizeof(error) - 1);
    }

    uint8_t response[9];
    const int response_length = snprintf((char *)response, sizeof(response),
                                         "OK:%lu", (unsigned long)frequency_hz);
    if (response_length < 0 || (size_t)response_length >= sizeof(response)) {
        return ESP_FAIL;
    }
    return websocket_send_text(request, response, (size_t)response_length);
}

static const httpd_uri_t handlers[] = {
    {
        .uri = "/http-errors.js",
        .method = HTTP_GET,
        .handler = http_errors_handler,
    },
    {
        .uri = "/index.js",
        .method = HTTP_GET,
        .handler = index_js_handler,
    },
    {
        .uri = "/settings.js",
        .method = HTTP_GET,
        .handler = settings_js_handler,
    },
    {
        .uri = "/styles.css",
        .method = HTTP_GET,
        .handler = styles_css_handler,
    },
    {
        .uri = "/settings",
        .method = HTTP_GET,
        .handler = settings_page_handler,
    },
    {
        .uri = "/",
        .method = HTTP_GET,
        .handler = index_handler,
    },
    {
        .uri = "/led/on",
        .method = HTTP_POST,
        .handler = led_on_handler,
    },
    {
        .uri = "/led/off",
        .method = HTTP_POST,
        .handler = led_off_handler,
    },
    {
        .uri = "/led/brightness",
        .method = HTTP_GET,
        .handler = brightness_get_handler,
    },
    {
        .uri = "/ws",
        .method = HTTP_GET,
        .handler = websocket_handler,
        .is_websocket = true,
        .handle_ws_control_frames = true,
    },
    {
        .uri = "/dds/frequency",
        .method = HTTP_GET,
        .handler = frequency_get_handler,
    },
    {
        .uri = "/dds/volume",
        .method = HTTP_GET,
        .handler = volume_get_handler,
    },
    {
        .uri = "/dds/state",
        .method = HTTP_GET,
        .handler = volume_state_handler,
    },
    {
        .uri = "/dds/envelope",
        .method = HTTP_GET,
        .handler = envelope_get_handler,
    },
    {
        .uri = "/dds/settings",
        .method = HTTP_POST,
        .handler = settings_post_handler,
    },
    {
        .uri = "/ws/frequency",
        .method = HTTP_GET,
        .handler = frequency_websocket_handler,
        .is_websocket = true,
        .handle_ws_control_frames = true,
    },
};

esp_err_t http_server_start(void)
{
    if (server != NULL) {
        return ESP_OK;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = sizeof(handlers) / sizeof(handlers[0]);
    esp_err_t err = httpd_start(&server, &config);
    if (err != ESP_OK) {
        return err;
    }

    for (size_t i = 0; i < sizeof(handlers) / sizeof(handlers[0]); i++) {
        err = httpd_register_uri_handler(server, &handlers[i]);
        if (err != ESP_OK) {
            const esp_err_t stop_err = httpd_stop(server);
            server = NULL;
            if (stop_err != ESP_OK) {
                ESP_LOGE(TAG, "Failed to stop HTTP server after route registration error: %s",
                         esp_err_to_name(stop_err));
            }
            return err;
        }
    }

    ESP_LOGI(TAG, "HTTP server started");
    return ESP_OK;
}
