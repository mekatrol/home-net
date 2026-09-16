# Grow Tent Controller

ESP-IDF firmware for a Freenove ESP32-S3 development board with 16 MB flash.
It reads three waterproof DS18B20 probes on one shared 1-Wire bus and publishes
their temperatures through a small HTTP/JSON API for Home Assistant.

This first version monitors the three seedling-tray water temperatures. It does
not yet switch mains-powered heat mats or grow lights. Those should be added
later through correctly rated, isolated relay hardware with safe failure modes.

## Wiring

The default 1-Wire data pin is **GPIO 4**. Connect all three probes in parallel:

| DS18B20 lead | ESP32-S3 connection |
|---|---|
| VDD (usually red) | 3.3 V |
| GND (usually black) | GND |
| DATA (usually yellow/white) | GPIO 4 |

Fit one **4.7 kohm resistor** between DATA and 3.3 V at the controller. Use
normal three-wire powered mode; parasite-power mode is not supported. Verify
the lead colours for your probes because waterproof-cable colour conventions
are not universal. All three probes can share the same GPIO.

GPIO 4 can be changed in `menuconfig` under **Grow tent controller**. The
firmware discovers DS18B20 ROM addresses, sorts them, and includes each address
in API responses. Use those ROM addresses when assigning physical probes to
trays; array index alone should not be treated as a permanent physical label.

## Configure and build

Install ESP-IDF, then from this directory run:

```sh
idf.py set-target esp32s3
idf.py menuconfig
idf.py build
idf.py -p /dev/ttyACM0 flash monitor
```

In `menuconfig`, set the Wi-Fi SSID and password under **Grow tent controller**.
The generated `sdkconfig` is ignored so credentials are not committed. The
checked-in defaults select the ESP32-S3 target's 16 MB flash size and native
USB Serial/JTAG console. The helper used by the other device projects is also
available:

```sh
scripts/esp-idf-task.sh . build
scripts/esp-idf-task.sh . flash-monitor /dev/ttyACM0
```

If `idf.py` is not available directly in the current shell, use the helper for
configuration as well:

```sh
scripts/esp-idf-task.sh . menuconfig
```

## HTTP API

After DHCP assigns an address, the serial monitor prints the status URL.

- `GET /` describes the service and links its endpoints.
- `GET /api/v1/status` returns device health, uptime, sensor counts, and readings.
- `GET /api/v1/temperatures` returns just the readings collection.

Example response:

```json
{
  "device": "grow-tent-controller",
  "status": "ok",
  "uptime_seconds": 123,
  "expected_sensor_count": 3,
  "detected_sensor_count": 3,
  "sensors": [
    {"index": 1, "rom": "28aabbccddeeff01", "temperature_c": 23.56, "available": true, "age_seconds": 4},
    {"index": 2, "rom": "28aabbccddeeff02", "temperature_c": 23.69, "available": true, "age_seconds": 4},
    {"index": 3, "rom": "28aabbccddeeff03", "temperature_c": 24.06, "available": true, "age_seconds": 4}
  ]
}
```

Missing probes and failed CRC reads produce `null` temperatures with
`"available": false`; the status is `degraded` unless all three probes are
detected.

## Home Assistant REST sensors

Reserve the controller's DHCP address, then add REST sensors similar to these
to Home Assistant's `configuration.yaml` (replace the host and ROM addresses):

```yaml
rest:
  - resource: http://192.168.1.50/api/v1/temperatures
    scan_interval: 15
    sensor:
      - name: Grow Tent Tray 1 Water Temperature
        unique_id: grow_tent_tray_1_water_temperature
        device_class: temperature
        state_class: measurement
        unit_of_measurement: "°C"
        value_template: >-
          {{ value_json.sensors
             | selectattr('rom', 'eq', '28aabbccddeeff01')
             | map(attribute='temperature_c') | first | default(none) }}
      - name: Grow Tent Tray 2 Water Temperature
        unique_id: grow_tent_tray_2_water_temperature
        device_class: temperature
        state_class: measurement
        unit_of_measurement: "°C"
        value_template: >-
          {{ value_json.sensors
             | selectattr('rom', 'eq', '28aabbccddeeff02')
             | map(attribute='temperature_c') | first | default(none) }}
      - name: Grow Tent Tray 3 Water Temperature
        unique_id: grow_tent_tray_3_water_temperature
        device_class: temperature
        state_class: measurement
        unit_of_measurement: "°C"
        value_template: >-
          {{ value_json.sensors
             | selectattr('rom', 'eq', '28aabbccddeeff03')
             | map(attribute='temperature_c') | first | default(none) }}
```

Read `/api/v1/temperatures` once after wiring the probes to obtain the real ROM
addresses, then substitute them in the templates. Restart Home Assistant after
changing YAML configuration.
