#pragma once

#include "esp_err.h"

typedef esp_err_t (*network_ready_callback_t)(const char *ip_address);

esp_err_t grow_tent_wifi_start(network_ready_callback_t network_ready_callback);

