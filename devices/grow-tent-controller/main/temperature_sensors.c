#include "temperature_sensors.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#define SENSOR_TASK_STACK_SIZE 4096
#define SENSOR_TASK_PRIORITY 5
#define DS18B20_CONVERSION_MILLISECONDS 750

static const char *TAG = "temperature-sensors";
static portMUX_TYPE bus_lock = portMUX_INITIALIZER_UNLOCKED;
static portMUX_TYPE readings_lock = portMUX_INITIALIZER_UNLOCKED;
static uint64_t sensor_roms[GROW_TENT_SENSOR_COUNT];
static size_t sensor_count;
static temperature_reading_t current_readings[GROW_TENT_SENSOR_COUNT];
static int64_t last_sample_microseconds;

static inline void bus_low(void)
{
    gpio_set_level(CONFIG_GROW_TENT_ONEWIRE_GPIO, 0);
}

static inline void bus_release(void)
{
    gpio_set_level(CONFIG_GROW_TENT_ONEWIRE_GPIO, 1);
}

static bool onewire_reset(void)
{
    bool present;
    bool released;
    portENTER_CRITICAL(&bus_lock);
    bus_low();
    esp_rom_delay_us(480);
    bus_release();
    esp_rom_delay_us(70);
    present = gpio_get_level(CONFIG_GROW_TENT_ONEWIRE_GPIO) == 0;
    esp_rom_delay_us(410);
    // A valid device releases the bus after its presence pulse. Treat a line
    // that remains low as a wiring fault instead of attempting an effectively
    // unbounded ROM search through all-zero responses.
    released = gpio_get_level(CONFIG_GROW_TENT_ONEWIRE_GPIO) != 0;
    portEXIT_CRITICAL(&bus_lock);
    return present && released;
}

static void onewire_write_bit(bool bit)
{
    portENTER_CRITICAL(&bus_lock);
    bus_low();
    esp_rom_delay_us(bit ? 6 : 60);
    bus_release();
    esp_rom_delay_us(bit ? 64 : 10);
    portEXIT_CRITICAL(&bus_lock);
}

static bool onewire_read_bit(void)
{
    bool bit;
    portENTER_CRITICAL(&bus_lock);
    bus_low();
    esp_rom_delay_us(6);
    bus_release();
    esp_rom_delay_us(9);
    bit = gpio_get_level(CONFIG_GROW_TENT_ONEWIRE_GPIO) != 0;
    esp_rom_delay_us(55);
    portEXIT_CRITICAL(&bus_lock);
    return bit;
}

static void onewire_write_byte(uint8_t value)
{
    for (unsigned bit = 0; bit < 8; ++bit) {
        onewire_write_bit((value >> bit) & 1U);
    }
}

static uint8_t onewire_read_byte(void)
{
    uint8_t value = 0;
    for (unsigned bit = 0; bit < 8; ++bit) {
        value |= (uint8_t)onewire_read_bit() << bit;
    }
    return value;
}

static uint8_t dallas_crc8(const uint8_t *data, size_t length)
{
    uint8_t crc = 0;
    while (length-- > 0) {
        uint8_t input = *data++;
        for (unsigned bit = 0; bit < 8; ++bit) {
            const uint8_t mix = (crc ^ input) & 1U;
            crc >>= 1;
            if (mix) {
                crc ^= 0x8c;
            }
            input >>= 1;
        }
    }
    return crc;
}

static bool search_next(uint64_t *rom, unsigned *last_discrepancy, bool *last_device)
{
    if (*last_device || !onewire_reset()) {
        return false;
    }

    onewire_write_byte(0xf0);
    unsigned discrepancy = 0;
    uint64_t next_rom = 0;
    for (unsigned bit_number = 1; bit_number <= 64; ++bit_number) {
        const bool bit = onewire_read_bit();
        const bool complement = onewire_read_bit();
        if (bit && complement) {
            return false;
        }

        bool direction;
        if (bit != complement) {
            direction = bit;
        } else if (bit_number < *last_discrepancy) {
            direction = ((*rom >> (bit_number - 1)) & 1U) != 0;
        } else {
            direction = bit_number == *last_discrepancy;
        }
        if (!bit && !complement && !direction) {
            discrepancy = bit_number;
        }
        if (direction) {
            next_rom |= UINT64_C(1) << (bit_number - 1);
        }
        onewire_write_bit(direction);
    }

    *rom = next_rom;
    *last_discrepancy = discrepancy;
    *last_device = discrepancy == 0;
    return true;
}

static int compare_roms(const void *left, const void *right)
{
    const uint64_t a = *(const uint64_t *)left;
    const uint64_t b = *(const uint64_t *)right;
    return (a > b) - (a < b);
}

static size_t discover_sensors(void)
{
    uint64_t rom = 0;
    unsigned discrepancy = 0;
    bool last_device = false;
    size_t found = 0;
    unsigned attempts = 0;

    // Noise, a weak pull-up, or a partially shorted bus can generate invalid
    // discrepancy trees. Bound the work so sensor wiring cannot starve Wi-Fi
    // and the FreeRTOS idle task.
    while (found < GROW_TENT_SENSOR_COUNT && attempts++ < 16 &&
           search_next(&rom, &discrepancy, &last_device)) {
        uint8_t bytes[8];
        memcpy(bytes, &rom, sizeof(bytes));
        if (bytes[0] == 0x28 && dallas_crc8(bytes, 7) == bytes[7]) {
            sensor_roms[found++] = rom;
        }
        taskYIELD();
    }
    qsort(sensor_roms, found, sizeof(sensor_roms[0]), compare_roms);
    ESP_LOGI(TAG, "Found %u of %u expected DS18B20 sensors", (unsigned)found, GROW_TENT_SENSOR_COUNT);
    return found;
}

static void select_sensor(uint64_t rom)
{
    onewire_write_byte(0x55);
    for (unsigned byte = 0; byte < 8; ++byte) {
        onewire_write_byte((uint8_t)(rom >> (byte * 8)));
    }
}

static bool read_sensor(uint64_t rom, float *temperature)
{
    if (!onewire_reset()) {
        return false;
    }
    select_sensor(rom);
    onewire_write_byte(0xbe);
    uint8_t scratchpad[9];
    for (size_t index = 0; index < sizeof(scratchpad); ++index) {
        scratchpad[index] = onewire_read_byte();
    }
    if (dallas_crc8(scratchpad, 8) != scratchpad[8]) {
        return false;
    }
    const int16_t raw = (int16_t)((uint16_t)scratchpad[1] << 8 | scratchpad[0]);
    *temperature = raw / 16.0f;
    return *temperature >= -55.0f && *temperature <= 125.0f;
}

static void format_rom(char output[DS18B20_ROM_STRING_LENGTH], uint64_t rom)
{
    for (unsigned byte = 0; byte < 8; ++byte) {
        snprintf(output + (byte * 2), 3, "%02" PRIx8, (uint8_t)(rom >> (byte * 8)));
    }
}

static void sample_sensors(void)
{
    const size_t found = discover_sensors();

    if (found > 0 && onewire_reset()) {
        onewire_write_byte(0xcc);
        onewire_write_byte(0x44);
        vTaskDelay(pdMS_TO_TICKS(DS18B20_CONVERSION_MILLISECONDS));
    }

    temperature_reading_t next[GROW_TENT_SENSOR_COUNT] = {0};
    for (size_t index = 0; index < found; ++index) {
        format_rom(next[index].rom, sensor_roms[index]);
        next[index].valid = read_sensor(sensor_roms[index], &next[index].temperature_c);
    }

    portENTER_CRITICAL(&readings_lock);
    memcpy(current_readings, next, sizeof(current_readings));
    sensor_count = found;
    last_sample_microseconds = esp_timer_get_time();
    portEXIT_CRITICAL(&readings_lock);
}

static void sensor_task(void *parameter)
{
    (void)parameter;
    while (true) {
        sample_sensors();
        vTaskDelay(pdMS_TO_TICKS(CONFIG_GROW_TENT_SAMPLE_INTERVAL_SECONDS * 1000));
    }
}

esp_err_t temperature_sensors_start(void)
{
    const gpio_config_t configuration = {
        .pin_bit_mask = UINT64_C(1) << CONFIG_GROW_TENT_ONEWIRE_GPIO,
        .mode = GPIO_MODE_INPUT_OUTPUT_OD,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&configuration), TAG, "Could not configure 1-Wire GPIO");
    bus_release();
    if (xTaskCreate(sensor_task, "temperature-sensors", SENSOR_TASK_STACK_SIZE, NULL,
                    SENSOR_TASK_PRIORITY, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

size_t temperature_sensors_snapshot(temperature_reading_t readings[GROW_TENT_SENSOR_COUNT])
{
    int64_t sampled_at;
    size_t found;
    portENTER_CRITICAL(&readings_lock);
    memcpy(readings, current_readings, sizeof(current_readings));
    sampled_at = last_sample_microseconds;
    found = sensor_count;
    portEXIT_CRITICAL(&readings_lock);

    const uint32_t age = sampled_at == 0 ? 0 : (uint32_t)((esp_timer_get_time() - sampled_at) / 1000000);
    for (size_t index = 0; index < GROW_TENT_SENSOR_COUNT; ++index) {
        readings[index].age_seconds = age;
    }
    return found;
}
