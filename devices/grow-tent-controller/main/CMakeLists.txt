idf_component_register(
    SRCS
        "main.c"
        "temperature_sensors.c"
        "web_server.c"
        "wifi_station.c"
    INCLUDE_DIRS "."
    REQUIRES
        esp_driver_gpio
        esp_event
        esp_http_server
        esp_netif
        esp_timer
        esp_wifi
        nvs_flash
)
