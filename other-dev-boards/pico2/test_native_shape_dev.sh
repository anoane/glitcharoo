#!/bin/sh
set -eu
project_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
test_binary=$(mktemp /tmp/weact-fi-shape-dev-bridge.XXXXXX)
trap 'rm -f "$test_binary"' EXIT
${CC:-cc} -std=c11 -O1 -g -Wall -Wextra -Werror \
  -Wno-misleading-indentation -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -DPICO_V61_CONNECTED_V61_A=1 -DPICO_V61_CONNECTED_DUAL_B=1 \
  -DPICO_V62_CONNECTED_A=1 -DPICO_V63_CONNECTED_A=1 \
  -DPICO_V64_CONNECTED_A=1 -DPICO_V65_CONNECTED_A=1 \
  -DPICO_V66_CONNECTED_A=1 -DPICO_V67_CONNECTED_A=1 \
  -DPICO_V68_CONNECTED_A=1 -DPICO_V69_CONNECTED_A=1 \
  -DPICO_V70_CONNECTED_A=1 -DPICO_V71_CONNECTED_A=1 \
  -DPICO_V72_CONNECTED_A=1 -DPICO_V73_CONNECTED_A=1 \
  -DPICO_V74_CONNECTED_A=1 -DPICO_V74_MEASURE=1 \
  -DPICO_V75_CONNECTED_A=1 -DPICO_V76_CONNECTED_A=1 \
  -DPICO_V77_CONNECTED_A=1 -DPICO_V78_CONNECTED_A=1 \
  -DPICO_WEACT_FI_DEV_CONNECTED_A=1 \
  -DPICO_WEACT_FI_SHAPE_DEV_CONNECTED_A=1 \
  -I "$project_dir/src" "$project_dir/src/bridge.c" \
  "$project_dir/tests/test_bridge.c" -o "$test_binary"
ASAN_OPTIONS=detect_leaks=0 "$test_binary"
