#!/bin/sh
set -eu
project_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
for profile in legacy v61 dual v62dual v63dual v64dual v65dual v66dual v67dual v68dual v69dual v70dual v71dual v72dual v73dual v74dual v74measure v75measure; do
  if [ "$profile" = legacy ]; then
    set -- -DPICO_V61_CONNECTED_LEGACY_A=1
  elif [ "$profile" = v61 ]; then
    set -- -DPICO_V61_CONNECTED_V61_A=1
  elif [ "$profile" = dual ]; then
    set -- -DPICO_V61_CONNECTED_V61_A=1 -DPICO_V61_CONNECTED_DUAL_B=1
  elif [ "$profile" = v62dual ]; then
    set -- -DPICO_V61_CONNECTED_V61_A=1 -DPICO_V61_CONNECTED_DUAL_B=1 -DPICO_V62_CONNECTED_A=1
  elif [ "$profile" = v63dual ]; then
    set -- -DPICO_V61_CONNECTED_V61_A=1 -DPICO_V61_CONNECTED_DUAL_B=1 -DPICO_V62_CONNECTED_A=1 -DPICO_V63_CONNECTED_A=1
  elif [ "$profile" = v64dual ]; then
    set -- -DPICO_V61_CONNECTED_V61_A=1 -DPICO_V61_CONNECTED_DUAL_B=1 -DPICO_V62_CONNECTED_A=1 -DPICO_V63_CONNECTED_A=1 -DPICO_V64_CONNECTED_A=1
  elif [ "$profile" = v65dual ]; then
    set -- -DPICO_V61_CONNECTED_V61_A=1 -DPICO_V61_CONNECTED_DUAL_B=1 -DPICO_V62_CONNECTED_A=1 -DPICO_V63_CONNECTED_A=1 -DPICO_V64_CONNECTED_A=1 -DPICO_V65_CONNECTED_A=1
  else
    set -- -DPICO_V61_CONNECTED_V61_A=1 -DPICO_V61_CONNECTED_DUAL_B=1 -DPICO_V62_CONNECTED_A=1 -DPICO_V63_CONNECTED_A=1 -DPICO_V64_CONNECTED_A=1 -DPICO_V65_CONNECTED_A=1 -DPICO_V66_CONNECTED_A=1
    if [ "$profile" = v67dual ]; then set -- "$@" -DPICO_V67_CONNECTED_A=1; fi
    if [ "$profile" = v68dual ]; then set -- "$@" -DPICO_V67_CONNECTED_A=1 -DPICO_V68_CONNECTED_A=1; fi
    if [ "$profile" = v69dual ]; then set -- "$@" -DPICO_V67_CONNECTED_A=1 -DPICO_V68_CONNECTED_A=1 -DPICO_V69_CONNECTED_A=1; fi
    if [ "$profile" = v70dual ]; then set -- "$@" -DPICO_V67_CONNECTED_A=1 -DPICO_V68_CONNECTED_A=1 -DPICO_V69_CONNECTED_A=1 -DPICO_V70_CONNECTED_A=1; fi
    if [ "$profile" = v71dual ]; then set -- "$@" -DPICO_V67_CONNECTED_A=1 -DPICO_V68_CONNECTED_A=1 -DPICO_V69_CONNECTED_A=1 -DPICO_V70_CONNECTED_A=1 -DPICO_V71_CONNECTED_A=1; fi
    if [ "$profile" = v72dual ]; then set -- "$@" -DPICO_V67_CONNECTED_A=1 -DPICO_V68_CONNECTED_A=1 -DPICO_V69_CONNECTED_A=1 -DPICO_V70_CONNECTED_A=1 -DPICO_V71_CONNECTED_A=1 -DPICO_V72_CONNECTED_A=1; fi
    if [ "$profile" = v73dual ]; then set -- "$@" -DPICO_V67_CONNECTED_A=1 -DPICO_V68_CONNECTED_A=1 -DPICO_V69_CONNECTED_A=1 -DPICO_V70_CONNECTED_A=1 -DPICO_V71_CONNECTED_A=1 -DPICO_V72_CONNECTED_A=1 -DPICO_V73_CONNECTED_A=1; fi
    if [ "$profile" = v74dual ]; then set -- "$@" -DPICO_V67_CONNECTED_A=1 -DPICO_V68_CONNECTED_A=1 -DPICO_V69_CONNECTED_A=1 -DPICO_V70_CONNECTED_A=1 -DPICO_V71_CONNECTED_A=1 -DPICO_V72_CONNECTED_A=1 -DPICO_V73_CONNECTED_A=1 -DPICO_V74_CONNECTED_A=1; fi
    if [ "$profile" = v74measure ]; then set -- "$@" -DPICO_V67_CONNECTED_A=1 -DPICO_V68_CONNECTED_A=1 -DPICO_V69_CONNECTED_A=1 -DPICO_V70_CONNECTED_A=1 -DPICO_V71_CONNECTED_A=1 -DPICO_V72_CONNECTED_A=1 -DPICO_V73_CONNECTED_A=1 -DPICO_V74_CONNECTED_A=1 -DPICO_V74_MEASURE=1; fi
    if [ "$profile" = v75measure ]; then set -- "$@" -DPICO_V67_CONNECTED_A=1 -DPICO_V68_CONNECTED_A=1 -DPICO_V69_CONNECTED_A=1 -DPICO_V70_CONNECTED_A=1 -DPICO_V71_CONNECTED_A=1 -DPICO_V72_CONNECTED_A=1 -DPICO_V73_CONNECTED_A=1 -DPICO_V74_CONNECTED_A=1 -DPICO_V74_MEASURE=1 -DPICO_V75_CONNECTED_A=1; fi
  fi
  test_binary=$(mktemp /tmp/demotest-v61-bridge-connected.XXXXXX)
  trap 'rm -f "$test_binary"' EXIT
  ${CC:-cc} -std=c11 -O1 -g -Wall -Wextra -Werror -Wno-misleading-indentation \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    "$@" -I "$project_dir/src" \
    "$project_dir/src/bridge.c" "$project_dir/tests/test_bridge.c" -o "$test_binary"
  # The fixed-storage core has no dynamic allocation; ASan and UBSan remain enabled.
  ASAN_OPTIONS=detect_leaks=0 "$test_binary"
  rm -f "$test_binary"
done
