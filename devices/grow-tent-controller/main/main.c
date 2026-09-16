#include "esp_err.h"
#include "esp_log.h"
#include "nvs_flash.h"

#include "temperature_sensors.h"
#include "web_server.h"
#include "wifi_station.h"

static const char *TAG = "grow-tent-main";

static esp_err_t start_network_services(const char *ip_address)
{
    (void)ip_address;
    return web_server_start();
}

static void initialize_nonvolatile_storage(void)
{
    esp_err_t result = nvs_flash_init();
    if (result == ESP_ERR_NVS_NO_FREE_PAGES || result == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        result = nvs_flash_init();
    }
    ESP_ERROR_CHECK(result);
}

void app_main(void)
{
    initialize_nonvolatile_storage();
    ESP_ERROR_CHECK(temperature_sensors_start());
    const esp_err_t wifi_result = grow_tent_wifi_start(start_network_services);
    if (wifi_result != ESP_OK) {
        ESP_LOGE(TAG, "Wi-Fi did not start: %s", esp_err_to_name(wifi_result));
    }
}

