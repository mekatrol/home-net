#!/usr/bin/env bash
set -euo pipefail

if [ "$#" -lt 2 ]; then
  echo "usage: $0 <project-dir> <set-target|menuconfig|clean|build|flash|monitor|flash-monitor> [target-or-serial-port]" >&2
  exit 2
fi

project_dir=$1
action=$2
serial_port=${3:-/dev/ttyACM0}
idf_py=
idf_python=python3

stable_serial_port() {
  local candidate
  local resolved_port

  if [ ! -e "$serial_port" ]; then
    return
  fi

  resolved_port=$(readlink -f "$serial_port")
  for candidate in /dev/serial/by-id/*; do
    if [ -e "$candidate" ] && [ "$(readlink -f "$candidate")" = "$resolved_port" ]; then
      serial_port=$candidate
      return
    fi
  done
}

prepend_path() {
  if [ -d "$1" ]; then
    PATH="$1:$PATH"
  fi
}

configure_versioned_esp_idf() {
  local idf_dir
  local version
  local version_dir
  local tools_path
  local python_bin
  local candidate

  for idf_dir in "$HOME"/.espressif/v*/esp-idf "$HOME"/esp/esp-idf; do
    if [ ! -f "$idf_dir/tools/idf.py" ]; then
      continue
    fi

    tools_path=${IDF_TOOLS_PATH:-"$HOME/.espressif/tools"}
    version_dir=$(basename "$(dirname "$idf_dir")")
    version=${version_dir#v}
    # Use the same interpreter path spelling as the ESP-IDF extension. CMake
    # records this path literally, so alternating between the python and
    # python3 symlink names can make an otherwise valid environment look stale.
    python_bin="$tools_path/python/$version_dir/venv/bin/python"

    if [ ! -x "$python_bin" ]; then
      continue
    fi

    export IDF_PATH="$idf_dir"
    export IDF_TOOLS_PATH="$tools_path"
    export IDF_PYTHON_ENV_PATH="$tools_path/python/$version_dir/venv"
    export ESP_IDF_VERSION="$version"

    for candidate in \
      "$tools_path"/xtensa-esp-elf/*/xtensa-esp-elf/bin \
      "$tools_path"/riscv32-esp-elf/*/riscv32-esp-elf/bin \
      "$tools_path"/cmake/*/bin \
      "$tools_path"/ninja/* \
      "$tools_path"/esp-clang/*/esp-clang/bin
    do
      prepend_path "$candidate"
    done

    idf_py="$idf_dir/tools/idf.py"
    idf_python="$python_bin"
    export PATH
    return 0
  done

  return 1
}

source_esp_idf() {
  if [ -n "$idf_py" ] && [ -x "$idf_python" ]; then
    return
  fi

  if command -v idf.py >/dev/null 2>&1; then
    return
  fi

  if [ -n "${ESP_IDF_EXPORT_SH:-}" ] && [ -f "$ESP_IDF_EXPORT_SH" ]; then
    # shellcheck disable=SC1090
    if . "$ESP_IDF_EXPORT_SH" >/dev/null; then
      return
    fi
  fi

  if [ -n "${IDF_PATH:-}" ] && [ -f "$IDF_PATH/export.sh" ]; then
    # shellcheck disable=SC1091
    if . "$IDF_PATH/export.sh" >/dev/null; then
      return
    fi
  fi

  unset IDF_PATH
  unset IDF_PYTHON_ENV_PATH

  configure_versioned_esp_idf
}

run_idf() {
  source_esp_idf

  local config_target=${IDF_TARGET:-}
  local defaults_files=sdkconfig.defaults
  local defaults_args
  if [ -z "$config_target" ] && [ -f sdkconfig ]; then
    config_target=$(sed -n 's/^CONFIG_IDF_TARGET="\([^"]*\)"/\1/p' sdkconfig | head -n 1)
  fi
  if [ -z "$config_target" ] && [ -f sdkconfig.defaults ]; then
    config_target=$(sed -n 's/^CONFIG_IDF_TARGET="\([^"]*\)"/\1/p' sdkconfig.defaults | head -n 1)
  fi
  if [ -n "$config_target" ] && [ -f "sdkconfig.defaults.$config_target" ]; then
    defaults_files="$defaults_files;sdkconfig.defaults.$config_target"
  fi
  if [ -f sdkconfig.local.defaults ]; then
    defaults_files="$defaults_files;sdkconfig.local.defaults"
  fi
  defaults_args=(-D "SDKCONFIG_DEFAULTS=$defaults_files")

  if command -v idf.py >/dev/null 2>&1; then
    idf.py -B build "${defaults_args[@]}" "$@"
    return
  fi

  if [ -n "$idf_py" ] && [ -x "$idf_python" ]; then
    "$idf_python" "$idf_py" -B build "${defaults_args[@]}" "$@"
    return
  fi

  if [ -z "$idf_py" ]; then
    echo "idf.py was not found." >&2
    echo "Set IDF_PATH, set ESP_IDF_EXPORT_SH, or run from an ESP-IDF terminal." >&2
    exit 127
  fi
}

diagnose_serial_port() {
  echo >&2
  echo "Flash failed while connecting to $serial_port." >&2

  if [ ! -e "$serial_port" ]; then
    echo "The serial port does not exist right now." >&2
    echo "Unplug/replug the board, then check the port with: ls -l /dev/ttyACM* /dev/ttyUSB*" >&2
    return
  fi

  ls -l "$serial_port" >&2 || true

  if [ ! -r "$serial_port" ] || [ ! -w "$serial_port" ]; then
    echo "The current user may not have read/write permission for this serial port." >&2
    echo "On Linux, add your user to the serial group, then log out and back in:" >&2
    echo "  sudo usermod -aG dialout \$USER" >&2
  fi

  if command -v lsof >/dev/null 2>&1; then
    lsof "$serial_port" >&2 || true
  fi

  echo "If the port exists and permissions are correct, put the ESP32 in bootloader mode:" >&2
  echo "hold BOOT/0, tap RESET, release BOOT/0, then run the flash task again." >&2
}

cd "$project_dir"

case "$action" in
  flash|monitor|flash-monitor)
    # ttyACM numbers can change when an ESP32 native USB device resets. Keep
    # the persistent udev identity so monitor follows it after re-enumeration.
    stable_serial_port
    ;;
esac

case "$action" in
  set-target)
    target=${3:-}
    if [ -z "$target" ]; then
      echo "set-target requires an ESP-IDF chip target (for example, esp32c6)." >&2
      exit 2
    fi
    if [ -f sdkconfig ]; then
      local_defaults_tmp=sdkconfig.local.defaults.tmp
      awk '/^CONFIG_MQTT_SWITCH_/ { print }' sdkconfig > "$local_defaults_tmp"
      broker_uri=$(sed -n 's/^CONFIG_MQTT_SWITCH_BROKER_URI="\(.*\)"$/\1/p' "$local_defaults_tmp")
      case "$broker_uri" in
        ""|mqtt://*|mqtts://*|ws://*|wss://*)
          ;;
        *)
          # Older configurations accepted a bare broker hostname. Preserve
          # those settings using the unencrypted MQTT scheme expected now.
          sed -i "s|^CONFIG_MQTT_SWITCH_BROKER_URI=.*$|CONFIG_MQTT_SWITCH_BROKER_URI=\"mqtt://$broker_uri\"|" "$local_defaults_tmp"
          ;;
      esac
      mv "$local_defaults_tmp" sdkconfig.local.defaults
      echo "Saved MQTT switch settings to sdkconfig.local.defaults"
    fi
    IDF_TARGET="$target" run_idf set-target "$target"
    ;;
  menuconfig)
    run_idf menuconfig
    ;;
  clean)
    run_idf fullclean
    ;;
  build)
    run_idf build
    ;;
  flash)
    if ! run_idf -p "$serial_port" flash
    then
      diagnose_serial_port
      exit 1
    fi
    ;;
  monitor)
    # Flash already hard-resets into the application. Resetting again when the
    # monitor opens can make native USB ESP32 targets sample download mode.
    run_idf -p "$serial_port" monitor --no-reset
    ;;
  flash-monitor)
    "$0" "$project_dir" flash "$serial_port"
    "$0" "$project_dir" monitor "$serial_port"
    ;;
  *)
    echo "unknown action: $action" >&2
    exit 2
    ;;
esac
