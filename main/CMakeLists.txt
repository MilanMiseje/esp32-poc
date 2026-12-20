idf_component_register(SRCS "main.c" "led.c" "button.c" "wifi.c" "http_server.c" "singen.c" "volume.c"
                    INCLUDE_DIRS "."
                    PRIV_REQUIRES esp_common esp_driver_gpio esp_event esp_netif
                                  esp_driver_ledc esp_http_server esp_timer esp_wifi freertos
                                  log mdns nvs_flash
                    EMBED_TXTFILES "index.html")
