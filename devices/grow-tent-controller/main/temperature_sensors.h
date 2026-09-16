#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#define GROW_TENT_SENSOR_COUNT 3
#define DS18B20_ROM_STRING_LENGTH 17

typedef struct {
    char rom[DS18B20_ROM_STRING_LENGTH];
    float temperature_c;
    bool valid;
    uint32_t age_seconds;
} temperature_reading_t;

esp_err_t temperature_sensors_start(void);
size_t temperature_sensors_snapshot(temperature_reading_t readings[GROW_TENT_SENSOR_COUNT]);

