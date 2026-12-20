cmake_path(GET CMAKE_CURRENT_LIST_DIR PARENT_PATH WEB_DIR)
cmake_path(APPEND WEB_DIR "web")
foreach(web_file index.html settings.html http_errors.js index.js settings.js styles.css)
    cmake_path(APPEND WEB_DIR "${web_file}" OUTPUT_VARIABLE web_path)
    list(APPEND WEB_FILES "${web_path}")
endforeach()

idf_component_register(SRCS "main.c" "led.c" "button.c" "wifi.c" "http_server.c" "singen.c" "settings.c" "volume.c"
                    INCLUDE_DIRS "."
                    PRIV_REQUIRES esp_common esp_driver_gpio esp_event esp_netif
                                  esp_driver_ledc esp_http_server esp_timer esp_wifi freertos
                                  espressif__cjson log mdns nvs_flash
                    EMBED_TXTFILES ${WEB_FILES})
