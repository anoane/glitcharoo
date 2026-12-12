#!/bin/sh
set -eu
: "${PICO_SDK_PATH:?Set PICO_SDK_PATH to Pico SDK 2.3.1 with the pinned TinyUSB submodule}"
: "${PICO_TOOLCHAIN_PATH:?Set PICO_TOOLCHAIN_PATH to the directory containing arm-none-eabi-gcc}"
project_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
build_dir=${1:-"$project_dir/build-local"}
profile=${2:-standalone}
case "$profile" in
  standalone) target=pico_v61 ;;
  connected-legacy) target=pico_v61_connected_legacy_a ;;
  connected-v61) target=pico_v61_connected_a ;;
  connected-v61-dual) target=pico_v61_connected_dual ;;
  connected-v62-dual) target=pico_v61_connected_v62_dual ;;
  connected-v63-dual) target=pico_v61_connected_v63_dual ;;
  weact-fi-dev-dual) target=pico_weact_stm32g474ceu6_fi_dev_dual ;;
  *) echo "Unsupported A profile: $profile" >&2; exit 2 ;;
esac
cmake -S "$project_dir" -B "$build_dir" -DPICO_BOARD=pico2 -DCMAKE_BUILD_TYPE=Release \
  -DPICO_V61_A_PROFILE="$profile"
cmake --build "$build_dir" --target "$target" --parallel 4
python3 "$project_dir/verify_artifacts.py" "$build_dir" --name "$target"
