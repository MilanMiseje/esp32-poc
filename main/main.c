#include "button.h"
#include "http_server.h"
#include "led.h"
#include "settings.h"
#include "singen.h"
#include "volume.h"
#include "wifi.h"

#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#define POLL_INTERVAL_MS 10

void app_main(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(settings_init());
    ESP_ERROR_CHECK(led_init());
    ESP_ERROR_CHECK(button_init());
    ESP_ERROR_CHECK(volume_init());
    ESP_ERROR_CHECK(singen_init());
    ESP_ERROR_CHECK(wifi_start());
    ESP_ERROR_CHECK(http_server_start());
    ESP_ERROR_CHECK(led_set_state(true));

    while (1) {
        if (button_was_pressed()) {
            ESP_ERROR_CHECK(led_toggle());
        }

        vTaskDelay(pdMS_TO_TICKS(POLL_INTERVAL_MS));
    }
}
