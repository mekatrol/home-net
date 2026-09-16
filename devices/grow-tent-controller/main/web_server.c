#include "web_server.h"

#include <stdio.h>

#include "esp_check.h"
#include "esp_http_server.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "temperature_sensors.h"

static esp_err_t send_json(httpd_req_t *request, const char *body)
{
    httpd_resp_set_type(request, "application/json");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    httpd_resp_set_hdr(request, "Access-Control-Allow-Origin", "*");
    return httpd_resp_sendstr(request, body);
}

static esp_err_t serve_root(httpd_req_t *request)
{
    return send_json(request,
        "{\"name\":\"grow-tent-controller\",\"api_version\":1,"
        "\"status_url\":\"/api/v1/status\",\"temperatures_url\":\"/api/v1/temperatures\"}");
}

static size_t append_readings(char *response, size_t capacity, bool include_metadata)
{
    temperature_reading_t readings[GROW_TENT_SENSOR_COUNT];
    const size_t found = temperature_sensors_snapshot(readings);
    size_t used = 0;
    if (include_metadata) {
        used += snprintf(response + used, capacity - used,
            "{\"device\":\"grow-tent-controller\",\"status\":\"%s\",\"uptime_seconds\":%llu,"
            "\"expected_sensor_count\":%u,\"detected_sensor_count\":%u,\"sensors\":[",
            found == GROW_TENT_SENSOR_COUNT ? "ok" : "degraded",
            (unsigned long long)(esp_timer_get_time() / 1000000), GROW_TENT_SENSOR_COUNT, (unsigned)found);
    } else {
        used += snprintf(response + used, capacity - used, "{\"sensors\":[");
    }
    for (size_t index = 0; index < GROW_TENT_SENSOR_COUNT; ++index) {
        used += snprintf(response + used, capacity - used,
            "%s{\"index\":%u,\"rom\":%s%s%s,\"temperature_c\":",
            index == 0 ? "" : ",", (unsigned)(index + 1),
            readings[index].rom[0] ? "\"" : "null", readings[index].rom,
            readings[index].rom[0] ? "\"" : "");
        if (readings[index].valid) {
            used += snprintf(response + used, capacity - used, "%.4g", (double)readings[index].temperature_c);
        } else {
            used += snprintf(response + used, capacity - used, "null");
        }
        used += snprintf(response + used, capacity - used,
            ",\"available\":%s,\"age_seconds\":%u}", readings[index].valid ? "true" : "false",
            (unsigned)readings[index].age_seconds);
    }
    snprintf(response + used, capacity - used, "]}");
    return strlen(response);
}

static esp_err_t serve_status(httpd_req_t *request)
{
    char response[1024];
    append_readings(response, sizeof(response), true);
    return send_json(request, response);
}

static esp_err_t serve_temperatures(httpd_req_t *request)
{
    char response[768];
    append_readings(response, sizeof(response), false);
    return send_json(request, response);
}

esp_err_t web_server_start(void)
{
    httpd_config_t configuration = HTTPD_DEFAULT_CONFIG();
    configuration.core_id = 0;
    httpd_handle_t server = NULL;
    ESP_RETURN_ON_ERROR(httpd_start(&server, &configuration), "web-server", "Could not start HTTP server");
    const httpd_uri_t routes[] = {
        {.uri = "/", .method = HTTP_GET, .handler = serve_root},
        {.uri = "/api/v1/status", .method = HTTP_GET, .handler = serve_status},
        {.uri = "/api/v1/temperatures", .method = HTTP_GET, .handler = serve_temperatures},
    };
    for (size_t index = 0; index < sizeof(routes) / sizeof(routes[0]); ++index) {
        ESP_RETURN_ON_ERROR(httpd_register_uri_handler(server, &routes[index]), "web-server", "Could not register route");
    }
    return ESP_OK;
}

