#!/usr/bin/env bash
set -euo pipefail

export KCONFIG_REPORT_VERBOSITY=quiet

if [ "$#" -lt 2 ]; then
  echo "usage: $0 <project-dir> <menuconfig|clean|build|flash|monitor|flash-monitor> [serial-port]" >&2
  exit 2
fi

project_dir=$1
action=$2
serial_port=${3:-/dev/ttyACM0}
idf_python=
idf_py=

prepend_path() {
  if [ -d "$1" ]; then PATH="$1:$PATH"; fi
}

configure_versioned_esp_idf() {
  local idf_directory version_directory tools_path candidate
  for idf_directory in "$HOME"/.espressif/v*/esp-idf "$HOME"/esp/esp-idf; do
    if [ ! -f "$idf_directory/tools/idf.py" ]; then continue; fi
    tools_path=${IDF_TOOLS_PATH:-"$HOME/.espressif/tools"}
    version_directory=$(basename "$(dirname "$idf_directory")")
    # Match the interpreter path used by the ESP-IDF VS Code extension. CMake
    # records this path literally and rejects the equivalent `python3` symlink.
    idf_python="$tools_path/python/$version_directory/venv/bin/python"
    if [ ! -x "$idf_python" ]; then continue; fi
    export IDF_PATH="$idf_directory"
    export IDF_TOOLS_PATH="$tools_path"
    export IDF_PYTHON_ENV_PATH="$tools_path/python/$version_directory/venv"
    export ESP_IDF_VERSION="${version_directory#v}"
    for candidate in "$tools_path"/xtensa-esp-elf/*/xtensa-esp-elf/bin "$tools_path"/cmake/*/bin "$tools_path"/ninja/*; do
      prepend_path "$candidate"
    done
    idf_py="$idf_directory/tools/idf.py"
    export PATH
    return 0
  done
  return 1
}

find_esp_idf() {
  if command -v idf.py >/dev/null 2>&1; then return; fi
  if configure_versioned_esp_idf; then return; fi
  if [ -n "${ESP_IDF_EXPORT_SH:-}" ] && [ -f "$ESP_IDF_EXPORT_SH" ]; then
    # shellcheck disable=SC1090
    . "$ESP_IDF_EXPORT_SH" >/dev/null
    return
  fi
  echo "idf.py was not found. Set ESP_IDF_EXPORT_SH or install ESP-IDF." >&2
  exit 127
}

run_idf() {
  find_esp_idf
  if command -v idf.py >/dev/null 2>&1; then
    idf.py -B build-esp32s3 -D IDF_TARGET=esp32s3 "$@"
  else
    "$idf_python" "$idf_py" -B build-esp32s3 -D IDF_TARGET=esp32s3 "$@"
  fi
}

cd "$project_dir"
case "$action" in
  menuconfig) run_idf menuconfig ;;
  clean) run_idf fullclean ;;
  build) run_idf build ;;
  flash) run_idf -p "$serial_port" flash ;;
  monitor) run_idf -p "$serial_port" monitor ;;
  flash-monitor) run_idf -p "$serial_port" flash monitor ;;
  *) echo "unknown action: $action" >&2; exit 2 ;;
esac
